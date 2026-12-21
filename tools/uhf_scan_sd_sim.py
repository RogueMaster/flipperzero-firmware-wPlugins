#!/usr/bin/env python3
"""Estimate scan pauses for tag mixes using measured or hypothetical SD latency."""

import argparse
import json
import math
import random

TABLE_CAPACITY = 128
FLUSH_HIGH_WATER = 80
UART_RING_BYTES = 1024
FRAME_BYTES = 64  # Conservative 32-byte EPC inventory frame.
UART_DRAIN_BYTES = 512
UART_DRAIN_INTERVAL_S = 0.01
RECORD_BYTES = 42  # Conservative maximum EPC record; actual short EPCs use less.
LOG_LIMIT = 8 * 1024 * 1024
MERGE_GROUP = 4

MIXES = {
    "roll": (250, 5000),
    "box": (200, 800),
    "products": (100, 20000),
    "house": (2, 40),
    "dense_unique": (400, 1000000),
}


def simulate(name, duration_s, small_ms, merge_ms, factor, seed, latency_kind="p99"):
    rate, population = MIXES[name]
    rng = random.Random(seed)
    table = {}
    committed = {}
    oracle = {}
    t = 0.0
    pauses = 0.0
    reads = 0
    runs = 0
    log_bytes = 0
    full = False
    ring = 0
    ring_max = 0
    ring_overflow = False
    next_drain = UART_DRAIN_INTERVAL_S
    while t < duration_s:
        tag = reads % population if name == "roll" else rng.randrange(population)
        while next_drain <= t:
            ring = max(0, ring - UART_DRAIN_BYTES)
            next_drain += UART_DRAIN_INTERVAL_S
        ring += FRAME_BYTES
        ring_max = max(ring_max, ring)
        if ring > UART_RING_BYTES:
            ring_overflow = True
            break
        oracle[tag] = oracle.get(tag, 0) + 1
        table[tag] = table.get(tag, 0) + 1
        reads += 1
        t += 1.0 / rate
        assert len(table) <= TABLE_CAPACITY
        if len(table) < FLUSH_HIGH_WATER:
            continue
        run_bytes = 16 + len(table) * RECORD_BYTES
        if log_bytes + run_bytes > LOG_LIMIT:
            full = True
            break
        # The scanner turns RF off before flushing, so no UART backlog grows here.
        pause = 2.0 * small_ms * factor / 1000.0  # data and manifest syncs
        t += pause
        pauses += pause
        log_bytes += run_bytes
        runs += 1
        for epc, count in table.items():
            committed[epc] = committed.get(epc, 0) + count
        table.clear()
        ring = 0
        next_drain = t + UART_DRAIN_INTERVAL_S
    uncommitted_reads = sum(table.values()) if full or ring_overflow else 0
    accounting_ok = all(
        committed.get(epc, 0) + table.get(epc, 0) == count
        for epc, count in oracle.items()
    )
    if not full and not ring_overflow and table:
        log_bytes += 16 + len(table) * RECORD_BYTES
        runs += 1
        for epc, count in table.items():
            committed[epc] = committed.get(epc, 0) + count
        table.clear()
        accounting_ok = accounting_ok and committed == oracle
    passes = math.ceil(math.log(runs, MERGE_GROUP)) if runs > 1 else 0
    merge_ops = math.ceil(log_bytes / (128 * 1024))
    merge_s = passes * merge_ops * merge_ms * factor / 1000.0
    return {
        "mix": name,
        "latency_kind": latency_kind,
        "slowdown": factor,
        "reads": reads,
        "unique_tags": len(oracle),
        "runs": runs,
        "log_bytes": log_bytes,
        "full": full,
        "uart_ring_peak_bytes": ring_max,
        "uart_ring_overflow": ring_overflow,
        "uncommitted_reads_at_stop": uncommitted_reads,
        "append_count_oracle_ok": accounting_ok,
        "rf_paused_s": round(pauses, 2),
        "missed_read_opportunities_estimate": round(pauses * rate),
        "organize_s_estimate": round(merge_s, 2),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", help="JSON result from uhf_scan_sd_bench.py")
    parser.add_argument("--duration-s", type=int, default=900)
    parser.add_argument("--slowdown", type=float, action="append", default=[])
    parser.add_argument("--latency", choices=("p50", "p99", "max", "all"), default="p99")
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()
    if args.duration_s < 1 or any(value <= 0 for value in args.slowdown):
        parser.error("duration and slowdown must be positive")
    if args.bench:
        with open(args.bench, encoding="utf-8") as file:
            benchmark = json.load(file)
        if benchmark["hx_status"] != 0:
            parser.error("benchmark did not complete")
        basis = "device benchmark after 32 MiB cache hammer"
    else:
        benchmark = None
        basis = "hypothetical 20 ms small-sync and 200 ms merge group"
    factors = args.slowdown or [1.0, 5.0, 20.0]
    latency_kinds = ("p50", "p99", "max") if args.latency == "all" else (args.latency,)
    results = [
        simulate(
            name,
            args.duration_s,
            benchmark["small_4k_append_sync"][kind + ("_ms" if kind == "max" else "_ms_upper_bound")]
            if benchmark else 20,
            benchmark["merge_128k_read_write_sync"][kind + ("_ms" if kind == "max" else "_ms_upper_bound")]
            if benchmark else 200,
            factor,
            args.seed,
            kind,
        )
        for kind in latency_kinds
        for factor in factors
        for name in MIXES
    ]
    if not all(row["append_count_oracle_ok"] for row in results):
        raise AssertionError("append-event count oracle mismatch")
    print(json.dumps({"basis": basis, "duration_s": args.duration_s, "results": results}, indent=2))


if __name__ == "__main__":
    main()
