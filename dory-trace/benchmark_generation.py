"""Compare fixed-depth Dory generation on held-out short-answer prompts."""

import argparse
import json
import math
from pathlib import Path
import re
import statistics
import subprocess


CASES = (
    ("multiplication", "What is 17 times 8?", "136"),
    ("ordering", "What is the median of 11, 3, 7, 15, and 2?", "7"),
    ("remainder", "What is the remainder when 123 is divided by 8?", "3"),
    ("units", "How many minutes are in 2 hours and 17 minutes?", "137"),
)


def score(text, expected):
    lines = text.strip().splitlines()
    if not lines:
        return False
    answer = re.fullmatch(r"[+-]?\d+\.?", lines[0].strip())
    return answer is not None and int(answer[0].rstrip(".")) == int(expected)


def run_depth(args, depth, cases):
    prompts = "".join(f"{question} Answer:\n" for _, question, _ in cases)
    command = [str(args.runner.resolve()), "--generate-fixed", str(args.model.resolve()),
               str(args.threads), str(depth), str(args.max_tokens), str(args.repetitions)]
    result = subprocess.run(command, input=prompts.encode("utf-8"), capture_output=True)
    if result.returncode:
        raise RuntimeError(result.stderr.decode("utf-8", errors="replace")[-4000:])
    samples = [[] for _ in cases]
    for line in result.stdout.decode("utf-8", errors="replace").splitlines():
        sample = json.loads(line)
        if sample["depth"] != depth or sample["total_loops"] != depth * sample["decode_calls"]:
            raise RuntimeError("invalid loop accounting")
        samples[sample["prompt_index"]].append(sample)
    for (name, question, expected), repetitions in zip(cases, samples):
        if [row["repetition"] for row in repetitions] != list(range(args.repetitions)):
            raise RuntimeError(f"incomplete repetitions for {name} and depth {depth}")
        durations = sorted(row["elapsed_ms"] for row in repetitions)
        for row in repetitions:
            row["correct"] = score(row["text"], expected)
        yield {
            "schema": "dory.generation-benchmark.v1",
            "prompt_id": name,
            "prompt": question,
            "expected_answer": expected,
            "policy": f"fixed-{depth}",
            "kv_mode": "last_loop",
            "threads": args.threads,
            "max_new_tokens": args.max_tokens,
            "n_repetitions": len(repetitions),
            "num_correct": sum(row["correct"] for row in repetitions),
            "median_ms": statistics.median(durations),
            "p95_ms": durations[math.ceil(0.95 * len(durations)) - 1],
            "repetitions": repetitions,
        }


def main():
    base = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", type=Path, default=base / "build/Release/dory-trace.exe")
    parser.add_argument("--model", type=Path, default=base / "dory-q5_k_m.gguf")
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--max-tokens", type=int, default=12)
    parser.add_argument("--repetitions", type=int, default=5)
    parser.add_argument("--smoke", action="store_true", help="use two short questions")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not (1 <= args.threads <= 512 and 1 <= args.max_tokens <= 128 and 1 <= args.repetitions <= 1000):
        parser.error("invalid threads, token budget or repetition count")
    cases = (("multiplication", "17 times 8 =", "136"),
             ("seconds", "Seconds in three minutes?", "180")) if args.smoke else CASES
    rows = []
    for depth in (1, 2, 4):
        rows.extend(run_depth(args, depth, cases))
        print(f"Completed fixed-{depth}", flush=True)
    args.output.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8")


if __name__ == "__main__":
    main()
