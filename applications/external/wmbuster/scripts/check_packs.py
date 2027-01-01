#!/usr/bin/env python3
"""Link every driver pack of application.fam on the host.

ufbt only warns when a plugin lacks a function: a driver that is in the pack's
registry but not in its sources would crash or refuse to load on the Flipper.
Also compares the packs with src/drivers/packs/packs.h.

Usage: scripts/check_packs.py        (CC names the compiler)
"""
import os
import pathlib
import shlex
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

HEADER = """#pragma once
#include <stdint.h>
typedef struct {
    const char* appid;
    uint32_t ep_api_version;
    const void* entry_point;
} FlipperAppPluginDescriptor;
"""

MAIN = """#include "drivers/engine/driver.h"
#include "drivers/packs/packs.h"
#include <flipper_application/flipper_application.h>
#include <stdio.h>
#include <string.h>
const FlipperAppPluginDescriptor* wmbus_pack_ep(void);
int main(int argc, char** argv) {
    const FlipperAppPluginDescriptor* d = wmbus_pack_ep();
    if(argc != 3 || d->entry_point != &wmbus_engine_api || !wmbus_engine_registry_len) return 1;
    int known = 0, count = 0;
    for(int i = 0; i < WmbusPack_Count; i++) known += !strcmp(argv[1], wmbus_pack_name(i));
    sscanf(argv[2], "%d", &count);
    if(known != 1 || count != WmbusPack_Count) return puts("not the packs of packs.h"), 1;
    printf("%d drivers\\n", (int)wmbus_engine_registry_len);
    return 0;
}
"""


class Any:
    def __getattr__(self, name):
        return name


def packs():
    apps = []
    env = {"App": lambda **kw: apps.append(kw), "FlipperAppType": Any()}
    exec((ROOT / "application.fam").read_text(), env)
    return [a for a in apps if a["apptype"] == "PLUGIN"]


def main():
    cc = shlex.split(os.environ.get("CC") or "cc")
    found = packs()
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / "flipper_application").mkdir()
        (tmp / "flipper_application/flipper_application.h").write_text(HEADER)
        (tmp / "main.c").write_text(MAIN)
        for app in found:
            name = app["appid"].removeprefix("wmbuster_")
            srcs = [str(ROOT / s) for s in app["sources"]]
            srcs += [str(tmp / "main.c"), str(ROOT / "src/drivers/packs/route.c")]
            exe = str(tmp / name)
            r = subprocess.run(
                cc + ["-std=gnu11", f"-I{tmp}", f"-I{ROOT / 'src'}", "-o", exe] + srcs,
                capture_output=True,
                text=True,
            )
            if r.returncode == 0:
                r = subprocess.run(
                    [exe, name, str(len(found))], capture_output=True, text=True
                )
            ok = r.returncode == 0
            print(
                f"{'ok  ' if ok else 'FAIL'} pack {name}: {(r.stdout or r.stderr).strip()}"
            )
            failed += not ok
    if failed or not found:
        print(f"packs: {failed} of {len(found)} failed")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
