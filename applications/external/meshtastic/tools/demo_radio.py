# SPDX-License-Identifier: GPL-3.0-only
"""The radio for tools/demo.sh: a replay session on the emulator's UART that also takes
scripted packets, so a demo can show a direct message or an alarm at the moment it wants.

Run with meshtastic-mcp's environment:

    uv run --project ~/Source/meshtastic-mcp python tools/demo_radio.py TTY COMMANDS

It serves a small, chatty synthetic mesh (always the same one: a fixed seed) on TTY, and
follows the COMMANDS file, one command a line, as tools/demo.sh appends them:

    text N MESSAGE     node N (an index into the mesh's nodes) says MESSAGE on the primary
    dm N MESSAGE       node N sends MESSAGE to this radio
    detect N MESSAGE   node N's Detection Sensor reports MESSAGE (a tripwire)
    names              print the first nodes' names, for writing a script

Status goes to stdout: "ready" once serving, "synced" when the app has finished its
handshake, "quiet" when the mesh has played out, then a line per command.

    python tools/demo_radio.py --contact-url

prints the contact link (the one in a phone app's contact QR code) of a node that is not
in the mesh, for a demo's NFC tag to carry.
"""

from __future__ import annotations

import os
import random
import sys
import time

from meshtastic.protobuf import mesh_pb2, portnums_pb2

from meshtastic_mcp.replay import ReplayParams, ReplaySession, sim

BROADCAST = 0xFFFFFFFF
# Fixed, so every run looks the same; every node with a public key (a node's page shows
# its fingerprint) and half with sensors.
PROFILE = {"pki_fraction": 1.0, "env_sensor_fraction": 0.5, "text_dm_fraction": 0.1}
WINDOW_S = (
    900  # the capture's last quarter hour is played, quickly, then the mesh is quiet
)


def main(tty: str, commands: str) -> int:
    cap = sim.generate(
        nodes=40,
        days=1,
        seed=2026,
        start=int(time.time()) - 86400,
        profile=sim.preset_profile("meshcon", PROFILE),
    )
    # The node list sorts by when each node was last heard, so a mesh that keeps talking
    # reorders it under the cursor. This one plays its last WINDOW_S seconds at 15 packets
    # a second and then says nothing more: from then on only the demo's own packets
    # change what the app shows, and the node one comes from is the top of the list.
    params = ReplayParams(
        serial=tty,
        loop=False,
        rate=15.0,
        start=cap.span[1] - WINDOW_S,
        node_delay=0.0,
        local_metrics_interval=30.0,
        mdns=False,
        # this radio, as the app shows it (the screenshots' name)
        observer_long="Packet Raccoon",
        observer_short="\U0001F99D",  # raccoon
    )
    sess = ReplaySession("demo", cap, params)
    sess.start()
    me = sess.params.observer_num
    print("ready", flush=True)

    def packet(n: int, to: int, port: int, text: str) -> mesh_pb2.MeshPacket:
        node = cap.nodes[n % len(cap.nodes)]
        mp = mesh_pb2.MeshPacket(
            to=to, id=random.getrandbits(31), hop_start=3, hop_limit=3
        )
        setattr(mp, "from", node.num)
        mp.decoded.portnum = port
        mp.decoded.payload = text.encode()
        mp.rx_snr = 6.25
        return mp

    synced = quiet = False
    last_count, last_change = 0, time.time()
    open(commands, "a").close()
    with open(commands, encoding="utf-8") as fh:
        fh.seek(0, os.SEEK_END)  # only what is written from now on
        # Not until the session ends: a session that does not loop counts as ended once
        # its window has played, while the app is still connected and served.
        while True:
            # The stream starts once a client has finished a full handshake: the app is
            # synced and on its home screen. (It starts again for each new client.)
            if not synced and sess.state.stream_started_at is not None:
                synced = True
                print("synced", flush=True)
            if sess.state.packets_sent != last_count:
                last_count, last_change = sess.state.packets_sent, time.time()
            elif synced and not quiet and time.time() - last_change > 3:
                quiet = True
                print("quiet", flush=True)
            line = fh.readline()
            if not line:
                time.sleep(0.1)
                continue
            verb, _, rest = line.strip().partition(" ")
            if verb == "names":
                for i, node in enumerate(cap.nodes[:40]):
                    extras = ("key " if node.public_key else "") + (
                        "pos" if node.lat_i is not None else ""
                    )
                    print(
                        f"{i}: {node.long_name} ({node.short_name}) {extras}",
                        flush=True,
                    )
                continue
            n_text, _, text = rest.partition(" ")
            try:
                n = int(n_text)
            except ValueError:
                print(f"? {line.strip()}", flush=True)
                continue
            text = text.replace("\\a", "\a")  # a bell, written as \a in a script
            if verb == "text":
                mp = packet(n, BROADCAST, portnums_pb2.PortNum.TEXT_MESSAGE_APP, text)
            elif verb == "dm":
                mp = packet(n, me, portnums_pb2.PortNum.TEXT_MESSAGE_APP, text)
            elif verb == "detect":
                mp = packet(
                    n, BROADCAST, portnums_pb2.PortNum.DETECTION_SENSOR_APP, text
                )
            else:
                print(f"? {line.strip()}", flush=True)
                continue
            sess.inject([mp], channel=cap.channels[0])
            print(
                f"{verb} from {cap.nodes[n % len(cap.nodes)].long_name}: {text!r}",
                flush=True,
            )


def contact_url() -> str:
    import base64

    from meshtastic.protobuf import admin_pb2

    contact = admin_pb2.SharedContact(node_num=0x7A11A9E1)
    contact.user.id = "!7a11a9e1"
    contact.user.long_name = "Trail Angel"
    contact.user.short_name = "TRLA"
    contact.user.public_key = bytes(range(7, 39))
    raw = base64.urlsafe_b64encode(contact.SerializeToString()).rstrip(b"=").decode()
    return f"https://meshtastic.org/v/#{raw}"


if __name__ == "__main__":
    if sys.argv[1:] == ["--contact-url"]:
        print(contact_url())
        sys.exit(0)
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
