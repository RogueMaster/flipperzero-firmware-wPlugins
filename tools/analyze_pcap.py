#!/usr/bin/env python3
"""Analyze a pcap produced by the Flipper pwnagotchi app."""

import struct
import sys
from collections import Counter


def parse_ies(ie):
    out = {}
    i = 0
    while i + 2 <= len(ie):
        eid, ln = ie[i], ie[i + 1]
        if i + 2 + ln > len(ie):
            break
        out.setdefault(eid, []).append(ie[i + 2:i + 2 + ln])
        i += 2 + ln
    return out


def security(ies):
    if 48 in ies:
        rsn = ies[48][0]
        has_sae = b"\x00\x0f\xac\x08" in rsn
        has_psk = b"\x00\x0f\xac\x02" in rsn
        if has_sae and has_psk:
            return "wpa2/wpa3"
        if has_sae:
            return "wpa3"
        return "wpa2"
    if 221 in ies:
        for w in ies[221]:
            if w[:3] == b"\x00\x50\xf2" and len(w) > 3 and w[3] == 1:
                return "wpa"
    return "open"


def parse(path):
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 24:
        print(f"{path}: too small ({len(data)} bytes)")
        return
    magic = data[:4]
    if magic == b"\xd4\xc3\xb2\xa1":
        endian = "<"
    elif magic == b"\xa1\xb2\xc3\xd4":
        endian = ">"
    else:
        print(f"{path}: unknown magic {magic.hex()}")
        return
    vmaj, vmin, tz, sig, snap, link = struct.unpack_from(endian + "HHiIII", data, 4)
    print(f"{path}: {len(data)} bytes, v{vmaj}.{vmin}, snaplen={snap}, linktype={link}")

    off = 24
    n = 0
    types = Counter()
    channels = Counter()
    eapol = []
    aps = {}
    first_ts = last_ts = None
    while off + 16 <= len(data):
        ts_sec, ts_usec, incl, orig = struct.unpack_from(endian + "IIII", data, off)
        off += 16
        if incl > len(data) - off:
            print(f"  truncated record {n}: incl={incl}, remaining={len(data)-off}")
            break
        pkt = data[off:off + incl]
        off += incl
        n += 1
        ts = ts_sec + ts_usec / 1e6
        if first_ts is None:
            first_ts = ts
        last_ts = ts

        pos = 0
        ch = None
        if link == 127:
            if len(pkt) < 8:
                continue
            rt_len = struct.unpack_from("<H", pkt, 2)[0]
            present = struct.unpack_from("<I", pkt, 4)[0]
            pos = rt_len
            if present & 0x8 and len(pkt) >= 12:
                freq = struct.unpack_from("<H", pkt, 8)[0]
                if 2400 <= freq <= 2500:
                    ch = 14 if freq == 2484 else (freq - 2407) // 5
                elif 5000 <= freq <= 5900:
                    ch = (freq - 5000) // 5
                channels[ch] += 1
        elif link == 105:
            pos = 0
        else:
            continue

        if len(pkt) < pos + 24:
            continue
        fc = pkt[pos] | (pkt[pos + 1] << 8)
        ftype = (fc >> 2) & 0x3
        subtype = (fc >> 4) & 0xF
        types[(ftype, subtype)] += 1

        if ftype == 0 and subtype in (5, 8):
            hdr = 24
            if len(pkt) < pos + hdr + 12:
                continue
            bssid = pkt[pos + 16:pos + 22]
            cap = struct.unpack_from("<H", pkt, pos + 34)[0] if len(pkt) >= pos + 36 else 0
            ies = parse_ies(pkt[pos + 36:])
            ssid = ies.get(0, [b""])[0].decode("utf-8", "replace")
            ds = ies.get(3, [b""])[0]
            beacon_ch = ds[0] if ds else ch
            key = (bssid.hex(":"), ssid)
            if key not in aps:
                aps[key] = {
                    "ch": beacon_ch,
                    "sec": security(ies),
                    "privacy": bool(cap & 0x10),
                    "count": 0,
                }
            aps[key]["count"] += 1

        if ftype != 2:
            continue
        hdr = 24
        if subtype >= 8:
            hdr += 2
        if len(pkt) < pos + hdr + 8:
            continue
        llc = pkt[pos + hdr:pos + hdr + 8]
        if llc[:3] != b"\xaa\xaa\x03" or llc[6:8] != b"\x88\x8e":
            continue
        e = pkt[pos + hdr + 8:]
        if len(e) < 4:
            continue
        etype = e[1]
        elen = struct.unpack_from(">H", e, 2)[0] if len(e) >= 4 else 0
        info = {
            "ts": ts,
            "ch": ch,
            "etype": etype,
            "elen": elen,
            "to_ds": bool(fc & 0x0100),
            "from_ds": bool(fc & 0x0200),
        }
        if etype == 3 and len(e) >= 7:
            key_info = struct.unpack_from(">H", e, 5)[0]
            info["key_info"] = key_info
            info["ack"] = bool(key_info & 0x0080)
            info["mic"] = bool(key_info & 0x0100)
            info["install"] = bool(key_info & 0x0040)
            info["secure"] = bool(key_info & 0x0200)
            info["pairwise"] = bool(key_info & 0x0008)
            if key_info & 0x0080 and not key_info & 0x0100:
                info["msg"] = 1
            elif not key_info & 0x0080 and key_info & 0x0100 and not key_info & 0x0040 and not key_info & 0x0200:
                info["msg"] = 2
            elif key_info & 0x0080 and key_info & 0x0100 and key_info & 0x0040:
                info["msg"] = 3
            elif not key_info & 0x0080 and key_info & 0x0100 and key_info & 0x0200:
                info["msg"] = 4
            else:
                info["msg"] = 0
            if info["msg"] == 1 and len(e) >= 99:
                kdlen = struct.unpack_from(">H", e, 97)[0]
                kd = e[99:99 + kdlen]
                i = 0
                while i + 2 <= len(kd):
                    eid, ln = kd[i], kd[i + 1]
                    if i + 2 + ln > len(kd):
                        break
                    if eid == 0xDD and ln == 20 and kd[i + 2:i + 5] == b"\x00\x0f\xac" and kd[i + 5] == 4:
                        info["pmkid"] = kd[i + 6:i + 22].hex()
                    i += 2 + ln
        eapol.append(info)

    print(f"  packets={n}, duration={0 if first_ts is None else last_ts-first_ts:.3f}s")
    print("  802.11 types:", dict(sorted(types.items())))
    print("  channels:", dict(sorted(channels.items(), key=lambda x: (x[0] is None, x[0]))))
    print(f"  EAPOL frames: {len(eapol)}")
    for x in eapol[:50]:
        print("   ", x)
    print("  APs:")
    for (bssid, ssid), v in sorted(aps.items(), key=lambda kv: -kv[1]["count"]):
        print(f"    {bssid}  ch={v['ch']}  {v['sec']:9s} privacy={v['privacy']}  "
              f"'{ssid}'  beacons={v['count']}")


if __name__ == "__main__":
    for p in sys.argv[1:]:
        parse(p)
