# Research decision record

| Stage | Observation | Decision |
|---|---|---|
| Initial hypothesis | The creator of AgentAgora proposed that the second traversal might be cheaper if shared weights were still in cache. | Estimate capacity first and measure loop-level behavior. |
| Capacity calculation | The official GGUF contains about 1.28 GB of recurrent tensor payload. | Treat full-block residency on the illustrative CPU caches as implausible and keep DRAM traffic an open measurement. |
| First trace | Fixed-depth replays carry different KV histories. | Add same-pass read-outs that compare candidate depths using a common prefix. |
| Aggregate replay | Threshold 0.08 selected two loops at each of 105 positions, matching the fixed two-loop baseline on the agreement metric. | Compare full text generated with each policy's own KV. |
| Held-out pilot | Fixed depths two and four produced the same answers on four questions. Strict formatting and leading-answer scores differed. | Package the tooling as a benchmark. Leave claims about adaptive speed and broader quality open. |

AgentAgora coordinated the investigation with Claude and Codex. The original project notes and decision graph are included in Italian under `archive/` for provenance. The English report reflects the final interpretation of this pilot.
