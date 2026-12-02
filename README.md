# Measuring recurrent depth in local Dory inference

A CPU benchmark and trace harness for NVIDIA's Dory 4B Q5_K_M. Use it to compare fixed-depth generation, inspect what changes from one recurrent loop to the next, and evaluate offline stopping thresholds on the same token prefix. The initial hypothesis about weight reuse in cache came from the creator of AgentAgora. They used their own multi-agent collaboration project, AgentAgora, to investigate it with Claude and Codex.

## What we observed

- The verified GGUF contains 1,282,170,880 bytes of recurrent tensor payload. That exceeds the illustrative last-level cache capacities in the [technical report](REPORT.md). The comparison bounds full-block residency. Actual cache hit rates and DRAM traffic require hardware counters.
- In a same-pass replay of 105 positions across three prompts, two fixed loops and the adaptive threshold 0.08 both agreed with four-loop greedy predictions at 102 positions. The threshold selected two loops at every position.
- In a separate four-question generation pilot, fixed depths two and four produced identical text for all four questions. Fixed depth one began with the same correct numbers on three questions but sometimes continued with extra text. Every depth initially gave the wrong remainder on the fourth question. The pilot supports publishing a measurement tool for this workload.

## Build on Windows

The local build used Visual Studio 2019 x64, CMake and the Dory-enabled llama.cpp fork. Extract the upstream ZIP into `dory-trace/llama.cpp-dory` and save the checkpoint as `dory-trace/dory-q5_k_m.gguf`. [Pinned runtime source ZIP](https://github.com/brianchmielNV/llama.cpp/archive/98a74c97ea09ac72f6ceda1559808fc0a2f447ce.zip) · [Official GGUF](https://huggingface.co/nvidia/NVIDIA-Nemotron-Labs-Dory1.0-4B-GGUF/blob/main/NVIDIA-Nemotron-Labs-Dory1.0-4B-Q5_K_M.gguf)

Run these commands from the repository root in PowerShell. Git is used here solely to apply the included patch. Any compatible unified-diff patch utility can apply that patch instead.

```powershell
git apply --check --directory=dory-trace/llama.cpp-dory dory-trace/same-pass.patch
git apply --directory=dory-trace/llama.cpp-dory dory-trace/same-pass.patch
$source = (Resolve-Path dory-trace/llama.cpp-dory).Path
cmake -S dory-trace -B dory-trace/build -G "Visual Studio 16 2019" -A x64 "-DLLAMA_SOURCE=$source" -DGGML_CUDA=OFF -DGGML_VULKAN=OFF -DGGML_METAL=OFF
cmake --build dory-trace/build --config Release --target dory-trace --parallel 1 -- /nodeReuse:false
Get-FileHash dory-trace/dory-q5_k_m.gguf -Algorithm SHA256
```

Expected SHA-256 `96080be49ffd67b916018b7bdef8c484762576fb52780e10ab98ac4978a660e0`.

## Reproduce the workflow

```powershell
& .\dory-trace\build\Release\dory-trace.exe .\dory-trace\dory-q5_k_m.gguf 4 'The capital of Italy is Rome.' --same-pass | Set-Content -Encoding ascii dory-trace/example.jsonl
python -B early_exit_calibration.py dory-trace/example.jsonl
python -B early_exit_calibration.py dory-trace/trace_all.jsonl
python -B dory-trace/benchmark_generation.py --max-tokens 48 --repetitions 2 dory-trace/benchmark-local.jsonl
python -B summarize_benchmark.py dory-trace/benchmark-local.jsonl
```

The replay reports relative hidden-state changes, greedy read-outs at depths one through four, instrumented loop timings and process RSS. All four loops execute in this mode. The fixed-depth generator runs with callbacks disabled, resets KV for each answer and reports end-to-end decode latency. The package includes the original benchmark JSONL, the calibration traces, the patch and the [research decision record](DECISIONS.md).

For distribution, see [third-party attribution](THIRD_PARTY.md).
