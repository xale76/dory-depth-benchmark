# Recurrent depth in Dory 4B on CPU

## Cache-capacity hypothesis

The question was whether the second traversal of a shared recurrent block could benefit from weights remaining in last-level cache. The verified model file is 3,673,288,864 bytes. Its metadata identifies 16 input layers, 40 recurrent layers and 16 output layers. The sum of the quantized tensor payloads for recurrent blocks 16 through 55 is 1,282,170,880 bytes. Full-block residency requires at least that much cache capacity if the block is to remain resident in this representation. Relative to an illustrative 32 MB LLC, the payload is about 40 times larger. Partial reuse, realized bandwidth and DRAM reads were outside the measurements.

## Same-prefix replay

Dory runs at batch 1 using the final-loop KV layout. At each position, the harness applies the output stack and projection to states from one, two, three and four loops. All read-outs share the four-loop history. The final branch commits the KV for the next position. The threshold policy first has a relative change after completing loop two.

| Policy | Mean loops | Greedy agreement with four loops |
|---|---:|---:|
| Fixed 1 | 1.00 | 100/105 |
| Fixed 2 | 2.00 | 102/105 |
| Fixed 3 | 3.00 | 102/105 |
| Fixed 4 | 4.00 | 105/105 |
| Threshold 0.01 | 3.36 | 103/105 |
| Threshold 0.02 | 2.43 | 102/105 |
| Threshold 0.08 | 2.00 | 102/105 |

These are token agreement counts across three prompts. The threshold loop counts are simulated. Generation accuracy and adaptive timing require an execution path that stops at the selected depth and commits its own KV. [Trace](dory-trace/trace_all.jsonl)

## Fixed-depth generation pilot

The held-out pilot used four short-answer questions, two repeats per question and depth, greedy completion, four CPU threads, KV reset between answers and a limit of 48 new tokens. It stopped at the first answer line break, end of generation or the token limit. Timings include prompt decode and generation. The benchmark ran under concurrent machine load, so the latencies describe this particular run. Two repetitions make the per-question p95 equal to the maximum observed.

| Depth | Exact numeric first-line matches | Retrospective first-number matches |
|---|---:|---:|
| 1 | 1/4 | 3/4 |
| 2 | 2/4 | 3/4 |
| 4 | 2/4 | 3/4 |

Both repetitions produced identical text within each question and depth. Under the original strict check, extra text on the first line fails. The retrospective check reads the first signed integer, so `137 minutes` counts as a leading answer of 137. On the remainder question, every policy opens with 7. The two deeper responses subsequently calculate 3 in their explanation. The retrospective check still scores that question as a miss because the response contains conflicting answers. Depths two and four returned identical text on all four questions. [Benchmark JSONL](dory-trace/benchmark-fixed.jsonl)

| Question | Fixed 1 median | Fixed 2 median | Fixed 4 median |
|---|---:|---:|---:|
| Multiplication | 8.25 s | 13.05 s | 23.40 s |
| Median | 64.60 s | 30.60 s | 41.82 s |
| Remainder | 36.52 s | 66.41 s | 132.27 s |
| Unit conversion | 31.31 s | 61.76 s | 59.92 s |

Generation length varied by policy and question. For example, the one-loop median question ran to the token limit while the other two policies completed a short answer line. The measurements combine recurrent depth, answer length and background machine load. [Latency figure](figures/03-generation-latency.png)

The tested workloads did not establish a correctness gain from four loops over two. The release candidate is therefore the profiler and benchmark. Wider evaluations can test when added depth changes answer correctness and whether an actual adaptive runtime can reach that accuracy at lower cost.
