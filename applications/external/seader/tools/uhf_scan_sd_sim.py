#!/usr/bin/env python3
"""Estimate scan pauses and Stop time for tag mixes from measured or assumed SD latency.

Models the store as built: a flush at 64 tags, a compaction when 12 runs exist, and a scan
that ends once the compacted run passes the tag limit."""

import argparse
import json
import random

TABLE_CAPACITY = 128
FLUSH_HIGH_WATER = 64
UART_RING_BYTES = 1024
FRAME_BYTES = 64  # Conservative 32-byte EPC inventory frame.
UART_DRAIN_BYTES = 512
UART_DRAIN_INTERVAL_S = 0.01
RUN_HEADER_BYTES = 16
RECORD_BYTES = 22  # 10 bytes of counts and CRC plus a 96-bit EPC.
MERGE_FANIN = 12  # Runs that trigger a compaction during the scan.
BASE_LIMIT = 384 * 1024  # The scan ends once the compacted run is this large.
MERGE_CHUNK = 128 * 1024  # What one benchmark merge operation reads and writes.
# The merge works in 256-byte pages, so it is slower than the benchmark's large blocks.
# Measured on the device: a 389,680-byte log of 17,000 tags organized in 9.0 s and a
# 191,680-byte log of 8,000 tags in 4.5 s, on a card whose benchmark merge took 1096 ms.
# About 0.7 of that time is the merge and 0.3 the verifying read.
MEASURED_ORGANIZE_S_PER_BYTE = 9.0 / 389680
MEASURED_BENCH_MERGE_MS = 1096
MERGE_SHARE = 0.7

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
    longest_pause = 0.0
    reads = 0
    runs = 0
    log_bytes = 0
    base_bytes = 0
    compactions = 0
    full = False
    ring = 0
    ring_max = 0
    ring_overflow = False
    next_drain = UART_DRAIN_INTERVAL_S

    card = factor * merge_ms / MEASURED_BENCH_MERGE_MS

    def merge_seconds(source_bytes):
        return source_bytes * MEASURED_ORGANIZE_S_PER_BYTE * MERGE_SHARE * card

    def verify_seconds(run_bytes):
        return run_bytes * MEASURED_ORGANIZE_S_PER_BYTE * (1 - MERGE_SHARE) * card

    def flush():
        nonlocal log_bytes, runs
        log_bytes += RUN_HEADER_BYTES + len(table) * RECORD_BYTES
        runs += 1
        for epc, count in table.items():
            committed[epc] = committed.get(epc, 0) + count
        table.clear()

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
        # The scanner stops the inventory before it writes, so no UART backlog grows here.
        pause = 2.0 * small_ms * factor / 1000.0  # data and manifest syncs
        flush()
        if runs >= MERGE_FANIN:
            # Compaction: every run becomes one sorted run of the distinct tags so far.
            pause += merge_seconds(log_bytes)
            base_bytes = RUN_HEADER_BYTES + len(committed) * RECORD_BYTES
            log_bytes = base_bytes
            runs = 1
            compactions += 1
            full = base_bytes > BASE_LIMIT
        t += pause
        pauses += pause
        longest_pause = max(longest_pause, pause)
        ring = 0
        next_drain = t + UART_DRAIN_INTERVAL_S
        if full:
            break
    accounting_ok = all(
        committed.get(epc, 0) + table.get(epc, 0) == count
        for epc, count in oracle.items()
    )
    if not ring_overflow and table:
        flush()
        accounting_ok = accounting_ok and committed == oracle
    # Stop does one merge of what is left, then one read of the result to verify and index it.
    final_bytes = RUN_HEADER_BYTES + len(committed) * RECORD_BYTES
    organize_s = (merge_seconds(log_bytes) if runs > 1 else 0.0) + verify_seconds(
        final_bytes
    )
    return {
        "mix": name,
        "latency_kind": latency_kind,
        "slowdown": factor,
        "reads": reads,
        "unique_tags": len(oracle),
        "runs_at_stop": runs,
        "compactions": compactions,
        "log_bytes": log_bytes,
        "tag_limit_reached": full,
        "scan_s": round(t, 1),
        "uart_ring_peak_bytes": ring_max,
        "uart_ring_overflow": ring_overflow,
        "append_count_oracle_ok": accounting_ok,
        "rf_paused_s": round(pauses, 2),
        "longest_pause_s": round(longest_pause, 2),
        "missed_read_opportunities_estimate": round(pauses * rate),
        "organize_s_estimate": round(organize_s, 2),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", help="JSON result from uhf_scan_sd_bench.py")
    parser.add_argument("--duration-s", type=int, default=900)
    parser.add_argument("--slowdown", type=float, action="append", default=[])
    parser.add_argument(
        "--latency", choices=("p50", "p99", "max", "all"), default="p99"
    )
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
        basis = "hypothetical 20 ms small sync and 1096 ms merge of 128 KiB"
    factors = args.slowdown or [1.0, 5.0, 20.0]
    latency_kinds = ("p50", "p99", "max") if args.latency == "all" else (args.latency,)
    results = [
        simulate(
            name,
            args.duration_s,
            (
                benchmark["small_4k_append_sync"][
                    kind + ("_ms" if kind == "max" else "_ms_upper_bound")
                ]
                if benchmark
                else 20
            ),
            (
                benchmark["merge_128k_read_write_sync"][
                    kind + ("_ms" if kind == "max" else "_ms_upper_bound")
                ]
                if benchmark
                else MEASURED_BENCH_MERGE_MS
            ),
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
    print(
        json.dumps(
            {"basis": basis, "duration_s": args.duration_s, "results": results},
            indent=2,
        )
    )


if __name__ == "__main__":
    main()
