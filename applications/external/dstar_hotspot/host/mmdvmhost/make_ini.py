#!/usr/bin/env python3
"""Write a D-STAR-only, simplex MMDVM-Host.ini.

usage: make_ini.py EXAMPLE.ini OUT.ini UARTPORT [--callsign N0CALL] [--module B] [--freq 441000000]
                   [--gateway] [--cwid MINUTES] [--udp-modem HOST:PORT]
Every section with an Enable key is disabled except [D-Star]; all networks,
remote control, lock file, CW ID and transparent data stay off. With --gateway,
[D-Star Network] is enabled towards a DStarGateway on 127.0.0.1 (20010 <-> 20011),
and per-frame modem trace/debug logging is turned off (it is huge during real QSOs).
With --udp-modem (macOS, where UARTPORT is ignored), the modem is reached over UDP at
HOST:PORT (host/mac/flipper_bridge.py) from local port 3335.
"""
import argparse

ap = argparse.ArgumentParser()
ap.add_argument("src"); ap.add_argument("dst"); ap.add_argument("port")
ap.add_argument("--callsign", default="N0CALL")
ap.add_argument("--module", default="B")
ap.add_argument("--freq", default="441000000")
ap.add_argument("--gateway", action="store_true")
ap.add_argument("--cwid", type=int, default=0, help="CW ID every N minutes (0 = off)")
ap.add_argument("--udp-modem", metavar="HOST:PORT", help="reach the modem over UDP (macOS bridge)")
a = ap.parse_args()
src, dst, port = a.src, a.dst, a.port
set_keys = {
    "General": {"Callsign": a.callsign.upper(), "Id": "1234567", "Duplex": "0", "Daemon": "0", "Timeout": "180"},
    "Log": {"MQTTLevel": "0", "DisplayLevel": "1"},
    "CW Id": {"Enable": "0"},
    "Modem": {"Protocol": "uart", "UARTPort": port, "UARTSpeed": "115200", "RXFrequency": a.freq,
              "TXFrequency": a.freq, "TXInvert": "0", "RXInvert": "0", "PTTInvert": "0", "TXDelay": "100",
              "Trace": "1", "Debug": "1", "RFLevel": "100"},
    "D-Star": {"Enable": "1", "Module": a.module.upper(), "SelfOnly": "0", "AckReply": "1", "AckTime": "750",
               "AckMessage": "0", "ErrorReply": "1", "RemoteGateway": "0"},
}
if a.udp_modem:
    host, _, uport = a.udp_modem.rpartition(":")
    set_keys["Modem"].update({"Protocol": "udp", "ModemAddress": host, "ModemPort": uport,
                              "LocalAddress": "0.0.0.0", "LocalPort": "3335"})
if a.cwid > 0:
    # The modem sends it as MCW (an 800 Hz tone FM listeners hear), only while TX is armed.
    set_keys["CW Id"] = {"Enable": "1", "Time": str(a.cwid)}
if a.gateway:
    set_keys["D-Star Network"] = {"Enable": "1", "LocalAddress": "127.0.0.1", "LocalPort": "20011",
                                  "GatewayAddress": "127.0.0.1", "GatewayPort": "20010", "Debug": "0"}
    set_keys["Modem"].update({"Trace": "0", "Debug": "0"})
section = None
seen = set()
out = []
for line in open(src):
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        section = s[1:-1]
        out.append(line)
        continue
    if "=" in s and not s.startswith("#") and section:
        key = s.split("=", 1)[0]
        if section in set_keys and key in set_keys[section]:
            out.append(f"{key}={set_keys[section][key]}\n")
            seen.add((section, key))
            continue
        if key == "Enable" and section not in ("D-Star",):
            out.append("Enable=0\n")
            continue
    out.append(line)
open(dst, "w").writelines(out)
missing = [(s, k) for s, ks in set_keys.items() for k in ks if (s, k) not in seen]
if missing:
    print("not in the example (defaults apply):", missing)
