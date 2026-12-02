"""Print the recorded exact-match scores and per-question latency."""

import argparse
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jsonl", type=Path)
    args = parser.parse_args()
    with args.jsonl.open(encoding="utf-8") as file:
        rows = [json.loads(line) for line in file if line.strip()]
    if not rows:
        parser.error("benchmark file is empty")
    for row in rows:
        print(f'{row["policy"]:<8} {row["prompt_id"]:<15} '
              f'exact={row["num_correct"]}/{row["n_repetitions"]}  '
              f'median={row["median_ms"] / 1000:6.2f}s  '
              f'p95={row["p95_ms"] / 1000:6.2f}s')


if __name__ == "__main__":
    main()
