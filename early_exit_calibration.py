#!/usr/bin/env python3
"""Evaluate convergence thresholds offline from per-token JSONL traces.

Each row contains greedy_per_depth and rel_delta. The latter records
relative changes between recurrent states. delta_available_from_depth
identifies the first depth at which a recorded change can guide stopping.

loops_mean and saved_frac are simulated loop counts. match is greedy
agreement with the full-depth read-out on the recorded prefix. Adaptive
generation requires separate validation with the chosen policy's own KV.
"""
import argparse
import json
import math
import random
import sys

EPS = 1e-6


def halt_depth(rel_delta, tau, first_depth=1):
    """First depth with an observed change below the threshold."""
    for depth, d in enumerate(rel_delta, start=first_depth):
        if d < tau:
            return depth
    return len(rel_delta) + first_depth


def evaluate(tokens, tau):
    n = len(tokens)
    if n == 0:
        return {"tau": tau, "loops_mean": 0.0, "match": 1.0, "saved_frac": 0.0}
    loops_used = 0
    full_loops = 0
    matches = 0
    for t in tokens:
        rel = t["rel_delta"]
        gpd = t["greedy_per_depth"]
        R_full = len(gpd)
        d = halt_depth(rel, tau, t.get("delta_available_from_depth", 1))
        d = min(d, R_full)
        loops_used += d
        full_loops += R_full
        # greedy_per_depth[d-1] e il token dopo d giri
        if gpd[d - 1] == gpd[-1]:
            matches += 1
    return {
        "tau": round(tau, 4),
        "loops_mean": round(loops_used / n, 4),
        "match": round(matches / n, 4),
        "saved_frac": round(1.0 - loops_used / full_loops, 4),
    }


def calibrate(tokens, taus=None):
    if taus is None:
        taus = [0.005, 0.01, 0.02, 0.04, 0.08, 0.16]
    return [evaluate(tokens, tau) for tau in taus]


def pareto_table(rows):
    out = ["tau     loops_mean  match   saved_frac",
           "----    ----------  -----   ----------"]
    for r in rows:
        out.append(f"{r['tau']:<6}  {r['loops_mean']:<10}  "
                   f"{r['match']:<6}  {r['saved_frac']}")
    return "\n".join(out)


# ----------------------------- self-test ----------------------------------- #
def _synth(n=2000, R=4, seed=0):
    """Token sintetici: rel_delta decade geometricamente con 'difficolta'.
    Token facili convergono presto e il greedy si stabilizza presto; token
    difficili richiedono piu giri. Serve a verificare il trade-off, non a
    stimare numeri reali."""
    rng = random.Random(seed)
    toks = []
    for i in range(n):
        diff = rng.random()                      # 0 facile .. 1 difficile
        base = 0.5 * (0.3 + 0.7 * diff)          # scarto iniziale
        decay = 0.25 + 0.5 * (1 - diff)          # facili decadono piu in fretta
        rel = [base * (decay ** r) for r in range(R - 1)]
        # profondita "oracolo" oltre cui il greedy non cambia piu
        oracle = 1 + int(round(diff * (R - 1)))
        oracle = max(1, min(R, oracle))
        final_tok = rng.randint(0, 50000)
        gpd = [(rng.randint(0, 50000) if d < oracle - 1 else final_tok)
               for d in range(R)]
        toks.append({"token_idx": i, "rel_delta": rel, "greedy_per_depth": gpd})
    return toks


def selftest():
    toks = _synth()
    rows = calibrate(toks)
    print("[selftest] threshold evaluation on 2,000 synthetic tokens (R=4):\n")
    print(pareto_table(rows))
    # invarianti attese
    taus = [r["tau"] for r in rows]
    assert taus == sorted(taus), "tau non ordinati"
    loops = [r["loops_mean"] for r in rows]
    saved = [r["saved_frac"] for r in rows]
    matches = [r["match"] for r in rows]
    # tau piu grande => si ferma prima => meno giri e piu risparmio
    assert loops == sorted(loops, reverse=True), "loops non monotoni decrescenti in tau"
    assert saved == sorted(saved), "saved non monotono crescente in tau"
    # con tau piccolo la qualita non deve degradare rispetto a tau grande
    assert matches[0] >= matches[-1] - 1e-9, "match non peggiora con tau aggressivo"
    # il tau piu conservativo e il punto di massima prudenza: deve preservare la
    # qualita (nessun taglio prematuro). saved[0]==0 e il comportamento CORRETTO.
    assert matches[0] >= 0.99, "il tau conservativo deve preservare la qualita"
    # ma da qualche parte nella griglia un risparmio reale deve esistere: altrimenti
    # l'early-exit non offre alcun punto operativo utile.
    assert max(saved) > 0.0, "nessun tau nella griglia produce un risparmio di giri"
    # esiste un punto operativo 'utile': risparmio tangibile con qualita >= 0.80?
    useful = [(s, m, t) for s, m, t in zip(saved, matches, taus) if s >= 0.10 and m >= 0.80]
    assert useful, "nessun punto operativo con risparmio>=10% e qualita>=0.80"
    print("\n[selftest] OK. Synthetic fixture invariants verified.")
    print(f"[selftest] example threshold (saved>=0.10, match>=0.80): "
          f"tau={useful[0][2]} -> savings {useful[0][0]:.1%}, agreement {useful[0][1]:.1%}")
    return 0


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("trace", nargs="?", help="per-token trace JSONL")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--allow-separate-kv", action="store_true",
                    help="allow exploratory comparisons across different KV histories")
    args = ap.parse_args(argv)
    if args.selftest or not args.trace:
        return selftest()
    with open(args.trace, "r", encoding="utf-8") as f:
        toks = [json.loads(line) for line in f if line.strip()]
    separate_kv = any(t.get("greedy_history") == "separate_fixed_depth_replay" for t in toks)
    if separate_kv:
        if not args.allow_separate_kv:
            ap.error("different KV histories require --allow-separate-kv for exploratory analysis")
        print("Exploratory comparison across different KV histories: match measures fixed-depth agreement.")
    rows = calibrate(toks)
    print(pareto_table(rows))
    if separate_kv:
        return 0
    print("\nSelect the greatest loop savings at your target agreement, then "
          "validate on held-out generation with policy-specific KV.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
