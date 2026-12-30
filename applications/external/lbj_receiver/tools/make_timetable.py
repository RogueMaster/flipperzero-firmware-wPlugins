#!/usr/bin/env python3
"""Build timetable.bin, the table the app looks up where a train comes from and goes to.

    python3 tools/make_timetable.py output_gtfs.zip files/timetable.bin
        [--extra tools/extra_trains.csv] [--about web/timetable.json]

Input is a release of https://github.com/wensimehrp/chinese-railway-gtfs (CC BY
4.0). The extra file has the columns code,origin,destination and adds trains the
dataset does not have; what the dataset has wins. --about writes the date, number
of trains, size and MD5 of the table for the companion page.

    0   "LBJT"
    4   version (1), bytes per station name, bytes per train, 0
    8   date of the data as a number, 20261229, uint32 LE
    12  number of stations, number of trains, uint16 LE each
    16  station names in GB2312, zero padded
    ..  trains, sorted by class and number: class letter, 0, then uint16 LE each:
        number, origin, destination (places in the list of stations)
"""

import argparse
import csv
import hashlib
import io
import json
import re
import struct
import zipfile

STATION_BYTES = 10
TRAIN = struct.Struct("<BxHHH")
CODE = re.compile(r"([A-Z])([1-9]\d{0,3})")


def rows(feed, name):
    with feed.open(name) as table:
        yield from csv.DictReader(io.TextIOWrapper(table, "utf-8-sig"))


def read_gtfs(path):
    """Return ({code: (origin, destination)}, date of the data)."""
    with zipfile.ZipFile(path) as feed:
        stations = {r["stop_id"]: r["stop_name"] for r in rows(feed, "stops.txt")}
        ends = {}
        for r in rows(feed, "stop_times.txt"):
            stop = (int(r["stop_sequence"]), r["stop_id"])
            first, last = ends.get(r["trip_id"], (stop, stop))
            ends[r["trip_id"]] = (min(first, stop), max(last, stop))
        # Dates a number runs on, for each pair of ends it is listed with
        running = {}
        for r in rows(feed, "calendar_dates.txt"):
            if r["exception_type"] == "1":
                running.setdefault(r["service_id"], set()).add(r["date"])
        found = {}
        for r in rows(feed, "trips.txt"):
            if r["trip_id"] in ends:
                pair = tuple(stations[stop] for _, stop in ends[r["trip_id"]])
                dates = found.setdefault(r["trip_short_name"], {}).setdefault(
                    pair, set()
                )
                dates |= running.get(r["service_id"], set())
        trains = {
            code: max(sorted(pairs), key=lambda pair: len(pairs[pair]))
            for code, pairs in found.items()
        }
        return trains, next(rows(feed, "feed_info.txt"))["feed_version"]


def read_extra(path):
    with open(path, encoding="utf-8-sig", newline="") as table:
        return {
            r["code"]: (r["origin"], r["destination"]) for r in csv.DictReader(table)
        }


def pack(trains, date):
    keys = {}
    for code, pair in trains.items():
        match = CODE.fullmatch(code)
        if not match:
            raise SystemExit(f"not a train number: {code!r}")
        keys[match[1], int(match[2])] = pair

    names = sorted({name for pair in keys.values() for name in pair})
    place = {name: i for i, name in enumerate(names)}
    out = [b"LBJT", bytes((1, STATION_BYTES, TRAIN.size, 0))]
    out.append(struct.pack("<IHH", int(date), len(names), len(keys)))
    for name in names:
        text = name.encode("gb2312")
        if len(text) > STATION_BYTES:
            raise SystemExit(f"station name too long: {name}")
        out.append(text.ljust(STATION_BYTES, b"\0"))
    for (letter, number), (origin, destination) in sorted(keys.items()):
        out.append(TRAIN.pack(ord(letter), number, place[origin], place[destination]))
    return b"".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("gtfs")
    parser.add_argument("table")
    parser.add_argument("--extra", help="CSV of trains the dataset does not have")
    parser.add_argument("--about", help="JSON file about the table to write")
    parser.add_argument(
        "--at-least", type=int, default=0, help="refuse a dataset with fewer trains"
    )
    args = parser.parse_args()

    trains, date = read_gtfs(args.gtfs)
    listed = len(trains)
    if listed < args.at_least:
        raise SystemExit(f"only {listed} trains in the dataset")
    if args.extra:
        trains = {**read_extra(args.extra), **trains}
    table = pack(trains, date)

    with open(args.table, "wb") as out:
        out.write(table)
    if args.about:
        about = {
            "date": int(date),
            "trains": len(trains),
            "size": len(table),
            "md5": hashlib.md5(table).hexdigest(),
        }
        with open(args.about, "w", encoding="ascii") as out:
            json.dump(about, out)
            out.write("\n")
    print(
        f"{date}: {listed} trains in the dataset, {len(trains) - listed} added, {len(table)} bytes"
    )


if __name__ == "__main__":
    main()
