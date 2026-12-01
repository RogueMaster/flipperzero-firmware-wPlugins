#!/usr/bin/env python3
"""Launch/close the app N times and check its MMDVM port answers every time.

    stress_launch.py [N] [--rpc]

--rpc takes an RPC screen capture between the launch and the probe (the
sequence that preceded the one dead-port failure seen). Receive-only: never arms TX.
"""
import glob, os, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fzcli import Flipper, mmdvm_version

n = int(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1].isdigit() else 20
rpc = '--rpc' in sys.argv
stop = '--stop' in sys.argv  # leave the first failure in place for inspection
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, '..', 'host', 'out', 'stress')
os.makedirs(out, exist_ok=True)
f = Flipper()
if f.app_running():
    f.close_app()
fails = 0
for i in range(1, n + 1):
    t0 = time.time()
    if not f.launch():
        print(f'{i:2d}: launch did not re-enumerate', flush=True)
        fails += 1
        continue
    t1 = time.time()
    rpc_rc = None
    if rpc:
        r = subprocess.run([sys.executable, os.path.join(here, 'fzscreen.py'), os.path.join(out, 'shot.png')],
                           capture_output=True, timeout=60)
        rpc_rc = r.returncode
    t2 = time.time()
    v = mmdvm_version()
    t3 = time.time()
    ok = v is not None
    fails += not ok
    print(f'{i:2d}: {"ok  " if ok else "FAIL"} launch {t1-t0:4.1f}s rpc {t2-t1:4.1f}s (rc {rpc_rc}) probe {t3-t2:4.1f}s {v or ""}', flush=True)
    if not ok:
        print('    ports:', sorted(p.rsplit('-', 1)[-1] for p in glob.glob('/dev/serial/by-id/usb-Flipper_Devices*')), flush=True)
        # Evidence before anything changes: is the app alive, does the CLI answer?
        print('    loader info:', f.cmd('loader info')[:60], flush=True)
        subprocess.run([sys.executable, os.path.join(here, 'fzscreen.py'), os.path.join(out, f'fail-{i}.png')],
                       capture_output=True, timeout=30)
        print('    second probe:', mmdvm_version(), flush=True)
        if stop:
            print('stopped at the failure, app left running', flush=True)
            sys.exit(2)
    f.close_app()
print(f'done: {n - fails}/{n} ok')
