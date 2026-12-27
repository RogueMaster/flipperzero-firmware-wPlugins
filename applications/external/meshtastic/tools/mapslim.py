#!/usr/bin/env python3
"""A Protomaps basemap cut down for the Flipper's map screen (plugins/map.c).

The Flipper has no gzip and a few kilobytes to read tiles with, so this writes a PMTiles v3
archive with nothing compressed, whose tiles are Mapbox Vector Tiles (still readable by
any PMTiles tool) holding only what a 128x64 one-bit screen can show:

  water   shorelines (the outlines of water polygons, not their tile-edge cuts), rivers
  roads   highways, major and minor roads, rail and paths, by zoom
  places  a few names a tile: towns, then (zoomed in) named points of interest

Coordinates are snapped to an extent of 256 (a unit is a pixel on the screen at the tile's
own zoom) and simplified to that. In each layer the keys and values come before the
features, which the Flipper's one-pass reader (mt_pmtiles.c) relies on.

Get an extract first, with the pmtiles CLI (https://docs.protomaps.com/pmtiles/cli):

  pmtiles extract https://build.protomaps.com/20261225.pmtiles area.pmtiles \\
      --bbox=-108.0,33.9,-107.05,34.35 --maxzoom=14

then:

  python3 tools/mapslim.py area.pmtiles map.pmtiles

and copy map.pmtiles to the SD card as apps_data/meshtastic/map.pmtiles.

Needs: pip install pmtiles mapbox-vector-tile shapely
Map data (c) OpenStreetMap contributors, ODbL; the Flipper shows the credit.
"""

import argparse
import gzip
import hashlib
import io
import json
import struct
import sys
import unicodedata

import mapbox_vector_tile
from pmtiles.reader import MmapSource, Reader, all_tiles
from pmtiles.tile import (
    Compression,
    TileType,
    serialize_header,
    tileid_to_zxy,
    write_varint,
)
from shapely.geometry import LineString, MultiLineString, box, shape
from shapely.ops import linemerge

EXTENT = 256
ROAD_KINDS = ["highway", "major", "minor", "rail", "path"]
WATER_KINDS = ["shore", "river", "stream"]
PLACE_KINDS = ["place", "poi"]
NAME_LEN = 20  # the Flipper keeps 21 bytes a name
PLACES_PER_TILE = 4


def road_kind(props, z):
    kind = props.get("kind")
    if kind == "highway":
        return 0
    if kind == "major_road" and z >= 7:
        return 1
    if kind == "minor_road" and z >= 12:
        return 2
    if kind == "rail" and z >= 11:
        return 3
    if kind == "path" and z >= 14:
        return 4
    return None


def water_line_kind(props, z):
    kind = props.get("kind")
    if kind in ("river", "canal") and z >= 9:
        return 1
    if kind in ("stream", "ditch", "drain") and z >= 13:
        return 2
    return None


def ascii_name(props):
    name = props.get("name:en") or props.get("name") or ""
    name = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode()
    return " ".join(name.split())[:NAME_LEN]


def lines_of(geom):
    """The LineStrings in a shapely geometry, whatever it is."""
    if geom.is_empty:
        return []
    if geom.geom_type == "LineString":
        return [geom]
    if geom.geom_type in ("MultiLineString", "GeometryCollection"):
        out = []
        for part in geom.geoms:
            out.extend(lines_of(part))
        return out
    return []


def to_pixels(geom, scale):
    from shapely import affinity

    return affinity.scale(geom, xfact=scale, yfact=scale, origin=(0, 0))


def snap(line):
    """Integer points with no repeats; None when fewer than two are left."""
    points = []
    for x, y in line.coords:
        p = (int(round(x)), int(round(y)))
        if not points or points[-1] != p:
            points.append(p)
    return points if len(points) >= 2 else None


# ---- encoding: just enough of the Mapbox Vector Tile protobuf


def varint(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def zigzag(n):
    return (n << 1) ^ (n >> 31)


def field(number, wire, payload):
    tag = varint((number << 3) | wire)
    if wire == 2:
        return tag + varint(len(payload)) + payload
    return tag + payload


def packed(values):
    return b"".join(varint(v) for v in values)


def line_geometry(points):
    cmds = [(1 & 7) | (1 << 3)]
    x0, y0 = points[0]
    cmds += [zigzag(x0), zigzag(y0)]
    cmds.append((2 & 7) | ((len(points) - 1) << 3))
    px, py = x0, y0
    for x, y in points[1:]:
        cmds += [zigzag(x - px), zigzag(y - py)]
        px, py = x, y
    return cmds


def point_geometry(x, y):
    return [(1 & 7) | (1 << 3), zigzag(x), zigzag(y)]


def feature(tags, geom_type, geometry):
    return (
        field(2, 2, packed(tags))
        + field(3, 0, varint(geom_type))
        + field(4, 2, packed(geometry))
    )


def layer(name, keys, values, features):
    if not features:
        return b""
    body = (
        field(15, 0, varint(2))
        + field(1, 2, name.encode())
        + field(5, 0, varint(EXTENT))
    )
    body += b"".join(field(3, 2, k.encode()) for k in keys)
    body += b"".join(field(4, 2, field(1, 2, v.encode())) for v in values)
    body += b"".join(field(2, 2, f) for f in features)
    return field(3, 2, body)


# ---- one tile


def slim_tile(raw, z):
    tile = mapbox_vector_tile.decode(raw, default_options={"y_coord_down": True})
    water, roads, places = [], [], []
    cut = box(0, 0, EXTENT, EXTENT)
    edge = cut.exterior.buffer(0.6)
    keep = box(-8, -8, EXTENT + 8, EXTENT + 8)

    for name, lay in tile.items():
        scale = EXTENT / lay.get("extent", 4096)
        for f in lay["features"]:
            props = f["properties"]
            geom = shape(f["geometry"])
            if name == "water" or (name == "earth" and props.get("kind") == "ocean"):
                if geom.geom_type in ("Polygon", "MultiPolygon"):
                    if geom.area * scale * scale < 6:
                        continue
                    shore = (
                        to_pixels(geom.boundary, scale)
                        .intersection(cut)
                        .difference(edge)
                    )
                    for line in lines_of(
                        linemerge(lines_of(shore)) if lines_of(shore) else shore
                    ):
                        pts = snap(line.simplify(0.6))
                        if pts:
                            water.append(feature([0, 0], 2, line_geometry(pts)))
                else:
                    kind = water_line_kind(props, z)
                    if kind is None:
                        continue
                    for line in lines_of(to_pixels(geom, scale).intersection(keep)):
                        pts = snap(line.simplify(0.6))
                        if pts:
                            water.append(feature([0, kind], 2, line_geometry(pts)))
            elif name == "roads":
                kind = road_kind(props, z)
                if kind is None:
                    continue
                for line in lines_of(to_pixels(geom, scale).intersection(keep)):
                    pts = snap(line.simplify(0.5))
                    if pts:
                        roads.append((kind, feature([0, kind], 2, line_geometry(pts))))
            elif name in ("places", "pois") and geom.geom_type == "Point":
                label = ascii_name(props)
                if not label:
                    continue
                x, y = int(geom.x * scale), int(geom.y * scale)
                if not (0 <= x < EXTENT and 0 <= y < EXTENT):
                    continue
                if name == "pois" and (z < 13 or props.get("min_zoom", 99) > z + 1):
                    continue
                rank = (
                    0 if name == "places" else 1,
                    -props.get("population_rank", 0),
                    props.get("min_zoom", 99),
                )
                places.append((rank, label, x, y, 0 if name == "places" else 1))

    # Minor ways under major ones, so the major ones are drawn last, on top.
    roads.sort(key=lambda r: -r[0])
    places.sort()
    places = places[:PLACES_PER_TILE]
    names = []
    for _, label, _, _, _ in places:
        if label not in names:
            names.append(label)
    # Values: the names, then the kinds (a feature's kind is len(names) + 0 or 1).
    place_features = [
        feature([0, names.index(label), 1, len(names) + kind], 1, point_geometry(x, y))
        for _, label, x, y, kind in places
    ]

    return (
        layer("water", ["kind"], WATER_KINDS, water)
        + layer("roads", ["kind"], ROAD_KINDS, [f for _, f in roads])
        + layer("places", ["name", "kind"], names + PLACE_KINDS, place_features)
    )


# ---- the archive


def directory(entries):
    out = io.BytesIO()
    write_varint(out, len(entries))
    last = 0
    for e in entries:
        write_varint(out, e[0] - last)
        last = e[0]
    for e in entries:
        write_varint(out, e[3])
    for e in entries:
        write_varint(out, e[2])
    for i, e in enumerate(entries):
        if i > 0 and e[1] == entries[i - 1][1] + entries[i - 1][2]:
            write_varint(out, 0)
        else:
            write_varint(out, e[1] + 1)
    return out.getvalue()


def directories(entries, leaf_size=0):
    """The root, and the leaves when the root would not fit in the archive's first 16 KB (or
    leaf_size asks for them)."""
    root = directory(entries)
    if not leaf_size and len(root) <= 16384 - 127:
        return root, b""
    leaf_size = leaf_size or 512
    while True:
        roots, leaves = [], bytearray()
        for i in range(0, len(entries), leaf_size):
            chunk = entries[i : i + leaf_size]
            data = directory(chunk)
            roots.append((chunk[0][0], len(leaves), len(data), 0))
            leaves += data
        root = directory(roots)
        if len(root) <= 16384 - 127:
            return root, bytes(leaves)
        leaf_size *= 2


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("source", help="a Protomaps basemap extract (.pmtiles)")
    ap.add_argument("output", help="the Flipper's map (.pmtiles)")
    ap.add_argument("--minzoom", type=int, default=6)
    ap.add_argument("--maxzoom", type=int, default=14)
    ap.add_argument(
        "--leaves",
        type=int,
        default=0,
        help="leaf directories of this many entries (for tests)",
    )
    args = ap.parse_args()

    with open(args.source, "rb") as f:
        reader = Reader(MmapSource(f))
        header = reader.header()
        if header["tile_type"] != TileType.MVT:
            sys.exit("not a vector tile archive")
        tiles = []
        for (z, x, y), data in all_tiles(reader.get_bytes):
            if not (args.minzoom <= z <= args.maxzoom):
                continue
            if header["tile_compression"] == Compression.GZIP:
                data = gzip.decompress(data)
            tiles.append(((z, x, y), data))

    from pmtiles.tile import zxy_to_tileid

    slim = {}
    for (z, x, y), data in tiles:
        out = slim_tile(data, z)
        if out:
            slim[zxy_to_tileid(z, x, y)] = out

    # Tile data in tile-id order, each distinct tile once, runs of one tile coalesced.
    entries, blob, seen = [], bytearray(), {}
    for tid in sorted(slim):
        data = slim[tid]
        digest = hashlib.sha256(data).digest()
        if digest in seen:
            offset = seen[digest]
        else:
            offset = len(blob)
            seen[digest] = offset
            blob += data
        last = entries[-1] if entries else None
        if (
            last
            and last[0] + last[3] == tid
            and last[1] == offset
            and last[2] == len(data)
        ):
            entries[-1] = (last[0], last[1], last[2], last[3] + 1)
        else:
            entries.append((tid, offset, len(data), 1))

    root, leaves = directories(entries, args.leaves)
    metadata = json.dumps(
        {
            "name": "Meshtastic Flipper map",
            "description": "Protomaps basemap, slimmed for a 128x64 screen (tools/mapslim.py)",
            "attribution": "(c) OpenStreetMap contributors",
            "vector_layers": [
                {"id": "water", "fields": {"kind": "String"}},
                {"id": "roads", "fields": {"kind": "String"}},
                {"id": "places", "fields": {"name": "String", "kind": "String"}},
            ],
        }
    ).encode()

    zooms = [tileid_to_zxy(t)[0] for t in slim]
    out = {
        "root_offset": 127,
        "root_length": len(root),
        "metadata_offset": 127 + len(root),
        "metadata_length": len(metadata),
        "leaf_directory_offset": 127 + len(root) + len(metadata),
        "leaf_directory_length": len(leaves),
        "tile_data_offset": 127 + len(root) + len(metadata) + len(leaves),
        "tile_data_length": len(blob),
        "addressed_tiles_count": len(slim),
        "tile_entries_count": len(entries),
        "tile_contents_count": len(seen),
        "clustered": True,
        "internal_compression": Compression.NONE,
        "tile_compression": Compression.NONE,
        "tile_type": TileType.MVT,
        "min_zoom": min(zooms),
        "max_zoom": max(zooms),
        "min_lon_e7": header["min_lon_e7"],
        "min_lat_e7": header["min_lat_e7"],
        "max_lon_e7": header["max_lon_e7"],
        "max_lat_e7": header["max_lat_e7"],
        "center_zoom": max(args.minzoom, min(12, max(zooms))),
        "center_lon_e7": header["center_lon_e7"],
        "center_lat_e7": header["center_lat_e7"],
    }
    with open(args.output, "wb") as f:
        f.write(serialize_header(out))
        f.write(root)
        f.write(metadata)
        f.write(leaves)
        f.write(blob)

    size = 127 + len(root) + len(metadata) + len(leaves) + len(blob)
    print(
        f"{args.output}: {len(slim)} tiles (z{min(zooms)}-{max(zooms)}), {len(seen)} distinct, "
        f"{len(entries)} entries, root {len(root)} B, leaves {len(leaves)} B, {size / 1024:.0f} KB"
    )


if __name__ == "__main__":
    main()
