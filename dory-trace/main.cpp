#include "llama.h"
#include "ggml-backend.h"
#include "gguf.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

using Clock = std::chrono::steady_clock;
constexpr int max_depth = 4;

void dory_trace_enable_readouts(bool enabled);

double ms(Clock::duration duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
}

uint64_t rss_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return counters.WorkingSetSize;
    }
#elif defined(__APPLE__)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
        return info.resident_size;
    }
#elif defined(__linux__)
    uint64_t total = 0, resident = 0;
    const long page = sysconf(_SC_PAGESIZE);
    if (page > 0 && std::ifstream("/proc/self/statm") >> total >> resident) {
        return resident * page;
    }
#endif
    return 0;
}

struct Sample {
    std::vector<double> loop_ms;
    std::vector<double> rel_delta;
    llama_token greedy;
    double decode_ms;
    uint64_t rss;
    std::vector<llama_token> intermediate_greedy;
};

struct Layout {
    int input;
    int recurrent;
    int output;
    uint64_t recurrent_bytes = 0;
};

struct Observer {
    Observer(const Layout & layout, int depth, size_t width, bool same_pass) :
        input_end(layout.input - 1), stride(layout.recurrent), markers(depth + 1),
        intermediate(same_pass ? depth - 1 : 0) {
        for (auto & marker : markers) {
            marker.state.resize(width);
        }
    }

    struct Marker {
        Clock::time_point at{};
        Clock::duration overhead{};
        std::vector<float> state;
    };
    int input_end;
    int stride;
    std::vector<Marker> markers;
    std::vector<llama_token> intermediate;
    size_t readouts = 0;
    size_t next = 0;
    bool invalid = false;

    static bool observe(ggml_tensor * tensor, bool ask, void * data) {
        auto & self = *static_cast<Observer *>(data);
        int layer = -1;
        const char * name = ggml_get_name(tensor);
        int depth = 0;
        if (std::sscanf(name, "dory_trace_greedy-%d", &depth) == 1) {
            if (!ask) {
                if (depth != int(self.readouts + 1) || self.readouts >= self.intermediate.size() ||
                        self.next != self.markers.size() || tensor->type != GGML_TYPE_I32 ||
                        ggml_nbytes(tensor) != sizeof(llama_token)) {
                    self.invalid = true;
                } else {
                    ggml_backend_tensor_get(tensor, &self.intermediate[self.readouts++], 0,
                                            sizeof(llama_token));
                }
            }
            return true;
        }
        const bool observed = std::sscanf(name, "l_out-%d", &layer) == 1 &&
                              layer >= self.input_end && (layer - self.input_end) % self.stride == 0 &&
                              size_t((layer - self.input_end) / self.stride) < self.markers.size();
        if (ask) {
            return observed;
        }
        if (!observed || self.next != size_t((layer - self.input_end) / self.stride)) {
            self.invalid = true;
            return true;
        }
        auto & marker = self.markers[self.next++];
        marker.at = Clock::now();
        const size_t bytes = marker.state.size() * sizeof(float);
        if (tensor->type != GGML_TYPE_F32 || !ggml_is_contiguous(tensor) ||
            ggml_nbytes(tensor) != bytes) {
            self.invalid = true;
            return true;
        }
        ggml_backend_tensor_get(tensor, marker.state.data(), 0, bytes);
        marker.overhead = Clock::now() - marker.at;
        return true;
    }
};

double relative_delta(const std::vector<float> & prev, const std::vector<float> & next) {
    double squared_delta = 0;
    double squared_norm = 0;
    for (size_t i = 0; i < prev.size(); ++i) {
        const double value = prev[i];
        const double diff = double(next[i]) - value;
        squared_delta += diff * diff;
        squared_norm += value * value;
    }
    const double result = std::sqrt(squared_delta) / std::max(std::sqrt(squared_norm), 1e-6);
    if (!std::isfinite(result)) {
        throw std::runtime_error("non-finite recurrent state");
    }
    return result;
}

Layout read_layout(const char * path) {
    const gguf_init_params params{true, nullptr};
    auto file = std::unique_ptr<gguf_context, decltype(&gguf_free)>(
        gguf_init_from_file(path, params), gguf_free);
    if (!file) {
        throw std::runtime_error("could not read GGUF metadata");
    }
    const auto count = [&](const char * name) {
        const auto key = gguf_find_key(file.get(), name);
        if (key < 0 || gguf_get_kv_type(file.get(), key) != GGUF_TYPE_UINT32) {
            throw std::runtime_error(std::string("missing or invalid GGUF key: ") + name);
        }
        const auto value = gguf_get_val_u32(file.get(), key);
        if (!value || value > 512) {
            throw std::runtime_error(std::string("invalid layer count: ") + name);
        }
        return int(value);
    };
    Layout layout{count("dory.input_layer_count"), count("dory.recurrent_layer_count"),
                  count("dory.output_layer_count")};
    std::vector<uint64_t> bytes(layout.recurrent);
    for (int64_t i = 0; i < gguf_get_n_tensors(file.get()); ++i) {
        int block = -1;
        if (std::sscanf(gguf_get_tensor_name(file.get(), i), "blk.%d", &block) == 1 &&
            block >= layout.input && block < layout.input + layout.recurrent) {
            bytes[block - layout.input] += gguf_get_tensor_size(file.get(), i);
        }
    }
    if (std::find(bytes.begin(), bytes.end(), 0) != bytes.end()) {
        throw std::runtime_error("GGUF metadata is missing a recurrent block");
    }
    layout.recurrent_bytes = std::accumulate(bytes.begin(), bytes.end(), uint64_t{0});
    return layout;
}

std::vector<Sample> replay(const char * path, const Layout & layout, int depth, int threads,
                           const std::string & prompt, std::vector<llama_token> & tokens,
                           bool same_pass) {
    llama_model_kv_override overrides[3]{};
    std::strcpy(overrides[0].key, "dory.num_loops");
    overrides[0].tag = LLAMA_KV_OVERRIDE_TYPE_INT;
    overrides[0].val_i64 = depth;
    std::strcpy(overrides[1].key, "dory.recurrent_kv_cache_mode");
    overrides[1].tag = LLAMA_KV_OVERRIDE_TYPE_STR;
    std::strcpy(overrides[1].val_str, "last_loop");
    auto model_params = llama_model_default_params();
    model_params.kv_overrides = overrides;
    model_params.n_gpu_layers = 0;
    auto model = std::unique_ptr<llama_model, decltype(&llama_model_free)>(
        llama_model_load_from_file(path, model_params), llama_model_free);
    if (!model || llama_model_n_layer(model.get()) != layout.input + layout.recurrent * depth + layout.output) {
        throw std::runtime_error("model does not expose the requested Dory loop count");
    }
    const auto * vocab = llama_model_get_vocab(model.get());
    if (tokens.empty()) {
        const int required = llama_tokenize(vocab, prompt.data(), int(prompt.size()),
                                            nullptr, 0, true, false);
        if (required >= 0 || required < -4096) {
            throw std::runtime_error("expected 1-4096 input tokens");
        }
        tokens.resize(-required);
        const int count = llama_tokenize(vocab, prompt.data(), int(prompt.size()),
                                         tokens.data(), int(tokens.size()), true, false);
        if (count != int(tokens.size())) {
            throw std::runtime_error("tokenization failed");
        }
    }

    Observer observer(layout, depth, llama_model_n_embd(model.get()), same_pass);
    auto context_params = llama_context_default_params();
    context_params.n_ctx = std::max<size_t>(512, tokens.size() + 1);
    context_params.n_batch = context_params.n_ubatch = 1;
    context_params.n_threads = context_params.n_threads_batch = threads;
    context_params.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;
    context_params.offload_kqv = false;
    context_params.op_offload = false;
    context_params.cb_eval = Observer::observe;
    context_params.cb_eval_user_data = &observer;
    auto context = std::unique_ptr<llama_context, decltype(&llama_free)>(
        llama_init_from_model(model.get(), context_params), llama_free);
    if (!context) {
        throw std::runtime_error("context initialization failed");
    }

    std::vector<Sample> samples;
    samples.reserve(tokens.size());
    for (auto token : tokens) {
        observer.next = 0;
        observer.readouts = 0;
        observer.invalid = false;
        const auto start = Clock::now();
        if (llama_decode(context.get(), llama_batch_get_one(&token, 1)) != 0) {
            throw std::runtime_error("batch-1 decode failed");
        }
        const float * logits = llama_get_logits_ith(context.get(), -1);
        if (!logits || observer.invalid || observer.next != observer.markers.size() ||
                observer.readouts != observer.intermediate.size()) {
            throw std::runtime_error("unexpected Dory decode output: logits=" + std::to_string(logits != nullptr) +
                                     ", markers=" + std::to_string(observer.next) +
                                     ", read-outs=" + std::to_string(observer.readouts) +
                                     ", invalid=" + std::to_string(observer.invalid));
        }
        const auto * best = std::max_element(logits, logits + llama_vocab_n_tokens(vocab));
        Sample sample{{}, {}, llama_token(best - logits), ms(Clock::now() - start), rss_bytes(),
                      observer.intermediate};
        for (int i = 1; i <= depth; ++i) {
            const auto & prev = observer.markers[i - 1];
            const auto & next = observer.markers[i];
            sample.loop_ms.push_back(ms(next.at - prev.at - prev.overhead));
            if (i > 1) {
                sample.rel_delta.push_back(relative_delta(prev.state, next.state));
            }
        }
        samples.push_back(std::move(sample));
    }
    return samples;
}

template<typename T>
void write_array(std::ostream & output, const std::vector<T> & values) {
    output << '[';
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) {
            output << ',';
        }
        output << values[i];
    }
    output << ']';
}

void write_json_string(const std::string & value) {
    std::cout << '"';
    for (unsigned char ch : value) {
        if (ch == '"' || ch == '\\') {
            std::cout << '\\' << ch;
        } else if (ch < 32) {
            const char * hex = "0123456789abcdef";
            std::cout << "\\u00" << hex[ch >> 4] << hex[ch & 15];
        } else {
            std::cout << ch;
        }
    }
    std::cout << '"';
}

int positive_int(const char * value, int maximum) {
    size_t consumed = 0;
    const int parsed = std::stoi(value, &consumed);
    if (consumed != std::strlen(value) || parsed < 1 || parsed > maximum) {
        throw std::runtime_error("invalid positive integer argument");
    }
    return parsed;
}

void generate_fixed(const char * path, int threads, int depth, int max_tokens, int repetitions) {
    llama_model_kv_override overrides[3]{};
    std::strcpy(overrides[0].key, "dory.num_loops");
    overrides[0].tag = LLAMA_KV_OVERRIDE_TYPE_INT;
    overrides[0].val_i64 = depth;
    std::strcpy(overrides[1].key, "dory.recurrent_kv_cache_mode");
    overrides[1].tag = LLAMA_KV_OVERRIDE_TYPE_STR;
    std::strcpy(overrides[1].val_str, "last_loop");
    auto params = llama_model_default_params();
    params.n_gpu_layers = 0;
    params.kv_overrides = overrides;
    const auto layout = read_layout(path);
    auto model = std::unique_ptr<llama_model, decltype(&llama_model_free)>(
        llama_model_load_from_file(path, params), llama_model_free);
    if (!model || llama_model_n_layer(model.get()) != layout.input + layout.recurrent * depth + layout.output) {
        throw std::runtime_error("model does not expose the requested Dory loop count");
    }
    const auto * vocab = llama_model_get_vocab(model.get());
    auto cp = llama_context_default_params();
    cp.n_ctx = 512;
    cp.n_batch = cp.n_ubatch = 1;
    cp.n_threads = cp.n_threads_batch = threads;
    cp.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;
    cp.offload_kqv = cp.op_offload = false;
    cp.cb_eval = nullptr;
    auto context = std::unique_ptr<llama_context, decltype(&llama_free)>(
        llama_init_from_model(model.get(), cp), llama_free);
    if (!context) {
        throw std::runtime_error("context initialization failed");
    }
    auto memory = llama_get_memory(context.get());
    size_t prompt_index = 0;
    for (std::string prompt; std::getline(std::cin, prompt); ++prompt_index) {
        if (prompt.size() > 65536 || prompt.empty()) {
            throw std::runtime_error("prompt must contain between 1 and 65536 bytes");
        }
        std::vector<llama_token> prompt_tokens(int(cp.n_ctx) - max_tokens);
        const int count = llama_tokenize(vocab, prompt.data(), int(prompt.size()),
                                         prompt_tokens.data(), int(prompt_tokens.size()), true, false);
        if (count < 1) {
            throw std::runtime_error("input exceeds the token budget or tokenization failed");
        }
        for (int rep = prompt_index == 0 ? -1 : 0; rep < repetitions; ++rep) {
            llama_memory_clear(memory, false);
            int calls = 0;
            const auto start = Clock::now();
            const auto decode = [&](llama_token token) {
                if (llama_decode(context.get(), llama_batch_get_one(&token, 1)) != 0) {
                    throw std::runtime_error("generation decode failed");
                }
                ++calls;
            };
            for (int i = 0; i < count; ++i) {
                decode(prompt_tokens[i]);
            }
            std::string answer;
            std::vector<llama_token> generated;
            const char * stop = "limit";
            for (int i = 0; i < max_tokens; ++i) {
                const float * logits = llama_get_logits_ith(context.get(), -1);
                if (!logits) {
                    throw std::runtime_error("missing logits during generation");
                }
                const llama_token token = std::max_element(logits, logits + llama_vocab_n_tokens(vocab)) - logits;
                if (llama_vocab_is_eog(vocab, token)) {
                    stop = "eog";
                    break;
                }
                generated.push_back(token);
                std::string piece(128, '\0');
                int size = llama_token_to_piece(vocab, token, piece.data(), int(piece.size()), 0, false);
                if (size < 0) {
                    piece.resize(-size);
                    size = llama_token_to_piece(vocab, token, piece.data(), int(piece.size()), 0, false);
                }
                if (size < 0) {
                    throw std::runtime_error("could not render a generated token");
                }
                answer.append(piece.data(), size);
                const auto first_content = answer.find_first_not_of(" \t\r\n");
                if (first_content != std::string::npos && answer.find('\n', first_content) != std::string::npos) {
                    stop = "newline";
                    break;
                }
                if (i + 1 < max_tokens) {
                    decode(token);
                }
            }
            const double elapsed = ms(Clock::now() - start);
            if (rep < 0) {
                continue;
            }
            std::cout << std::setprecision(10)
                      << "{\"prompt_index\":" << prompt_index << ",\"repetition\":" << rep
                      << ",\"depth\":" << depth << ",\"prompt_tokens\":" << count
                      << ",\"decode_calls\":" << calls << ",\"total_loops\":" << calls * depth
                      << ",\"elapsed_ms\":" << elapsed << ",\"stop\":";
            write_json_string(stop);
            std::cout << ",\"generated_token_ids\":";
            write_array(std::cout, generated);
            std::cout << ",\"text\":";
            write_json_string(answer);
            std::cout << "}\n" << std::flush;
        }
    }
    if (!prompt_index) {
        throw std::runtime_error("expected at least one prompt on stdin");
    }
}

int main(int argc, char ** argv) {
    if (argc == 7 && std::strcmp(argv[1], "--generate-fixed") == 0) {
        try {
            const int threads = positive_int(argv[3], 512);
            const int depth = positive_int(argv[4], max_depth);
            const int max_tokens = positive_int(argv[5], 128);
            const int repetitions = positive_int(argv[6], 1000);
            llama_backend_init();
            generate_fixed(argv[2], threads, depth, max_tokens, repetitions);
            llama_backend_free();
            return 0;
        } catch (const std::exception & error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    const bool same_pass = argc == 5 && std::strcmp(argv[4], "--same-pass") == 0;
    if (argc != 4 && !same_pass) {
        std::cerr << "usage: dory-trace MODEL.gguf THREADS \"fixed input text\" [--same-pass]\n";
        std::cerr << "       dory-trace --generate-fixed MODEL.gguf THREADS DEPTH MAX_TOKENS REPS < prompts.txt\n";
        return 2;
    }
    try {
        size_t parsed = 0;
        const int threads = std::stoi(argv[2], &parsed);
        if (threads < 1 || parsed != std::strlen(argv[2]) || std::strlen(argv[3]) > 65536) {
            throw std::runtime_error("invalid thread count or oversized input");
        }
        const auto layout = read_layout(argv[1]);
        llama_backend_init();
        std::vector<llama_token> tokens;
        std::vector<std::vector<Sample>> runs;
        const int first_depth = same_pass ? max_depth : 1;
        dory_trace_enable_readouts(same_pass);
        for (int depth = first_depth; depth <= max_depth; ++depth) {
            std::cerr << "Dory depth " << depth << "\n";
            runs.push_back(replay(argv[1], layout, depth, threads, argv[3], tokens, same_pass));
        }
        llama_backend_free();
        std::vector<double> prompt_decode_ms;
        for (const auto & run : runs) {
            prompt_decode_ms.push_back(std::accumulate(
                run.begin(), run.end(), 0.0,
                [](double total, const Sample & sample) { return total + sample.decode_ms; }));
        }
        std::cout << std::setprecision(10);
        for (size_t i = 0; i < tokens.size(); ++i) {
            std::cout << "{\"schema\":\""
                      << (same_pass ? "dory.same-pass.v1" : "dory.fixed-depth.v1")
                      << "\",\"token_idx\":" << i
                      << ",\"token_id\":" << tokens[i] << ",\"kv_mode\":\"last_loop\""
                      << ",\"threads\":" << threads
                      << ",\"recurrent_weight_bytes\":" << layout.recurrent_bytes
                      << ",\"greedy_history\":\""
                      << (same_pass ? "same_pass" : "separate_fixed_depth_replay") << "\""
                      << ",\"delta_available_from_depth\":2,\"greedy_per_depth\":";
            auto predictions = runs.back()[i].intermediate_greedy;
            for (const auto & run : runs) {
                predictions.push_back(run[i].greedy);
            }
            write_array(std::cout, predictions);
            std::cout << ",\"rel_delta\":";
            write_array(std::cout, runs.back()[i].rel_delta);
            std::cout << ",\"fixed_depth\":[";
            for (size_t d = 0; d < runs.size(); ++d) {
                if (d) {
                    std::cout << ',';
                }
                const auto & sample = runs[d][i];
                std::cout << "{\"depth\":" << first_depth + d << ",\"decode_ms\":" << sample.decode_ms
                          << ",\"prompt_decode_ms\":" << prompt_decode_ms[d]
                          << ",\"rss_bytes\":";
                if (sample.rss) {
                    std::cout << sample.rss;
                } else {
                    std::cout << "null";
                }
                std::cout << ",\"loop_ms\":";
                write_array(std::cout, sample.loop_ms);
                std::cout << '}';
            }
            std::cout << "]}\n";
        }
        return std::cout ? 0 : 1;
    } catch (const std::exception & error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
