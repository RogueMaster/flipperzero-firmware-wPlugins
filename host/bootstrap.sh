#!/bin/sh
# One-time setup for running the Flipper D-STAR hotspot on a Linux PC.
#
# Fetches MMDVMHost and DStarGateway (both GPL; kept out of this repo in ref/) at the
# versions this project was tested with, builds the container image they run in, and
# compiles both inside it. Nothing is installed on the host itself.
# Needs: podman (or docker), git, python3, curl, and with podman your user in the group that owns
# /dev/ttyACM* (usually dialout).
set -e
cd "$(dirname "$0")/.."
. host/container.sh

MMDVMHOST_URL=https://github.com/g4klx/MMDVMHost
MMDVMHOST_REV=c145bc840f514fb1aca145a84ec319918aebf265   # tested 2026-11-28
DSTARGW_URL=https://github.com/F4FXL/DStarGateway.git
DSTARGW_REV=0c1dbb5bd473f3e8f2380d13a6f2592a0844f046     # v0.7, tested 2026-11-28

if [ "$(id -u)" = 0 ]; then
  echo "Run this as yourself, not root: it would leave root-owned files in the repo." >&2
  exit 1
fi
for c in git python3 curl; do
  command -v $c >/dev/null 2>&1 || { echo "Please install $c first." >&2; exit 1; }
done

mkdir -p ref host/out
[ -d ref/MMDVMHost/.git ] || git clone -q "$MMDVMHOST_URL" ref/MMDVMHost
git -C ref/MMDVMHost fetch -q origin 2>/dev/null || true
git -C ref/MMDVMHost checkout -q "$MMDVMHOST_REV"
[ -d ref/DStarGateway/.git ] || git clone -q "$DSTARGW_URL" ref/DStarGateway
git -C ref/DStarGateway fetch -q --tags origin 2>/dev/null || true
git -C ref/DStarGateway checkout -q "$DSTARGW_REV"

echo "Building the container image (first time: a few minutes)..."
"$CONTAINER" build -q -t flipper-dstar-mmdvm -f host/mmdvmhost/Containerfile host/mmdvmhost >/dev/null
echo "Compiling MMDVMHost and DStarGateway..."
host/mmdvmhost/build.sh >/dev/null || {
  echo "The build failed. See host/out/mmdvmhost-build.log and host/out/dstargateway-build.log." >&2
  exit 1
}
echo "Ready. Start the D-STAR Hotspot app on the Flipper, then run: ./flipper-hotspot YOURCALL"
