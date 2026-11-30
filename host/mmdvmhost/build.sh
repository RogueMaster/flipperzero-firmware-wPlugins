#!/bin/sh
# Build MMDVMHost and DStarGateway (ref/, GPL) and the test suite's virtual modem in the container.
# DStarGateway v0.7 needs two GCC 15 workarounds: force-include <cstdint>, and no -Werror.
set -e
cd "$(dirname "$0")/../.."
. host/container.sh
mkdir -p host/out
"$CONTAINER" run --rm $(ct_user) -v "$PWD":/w:z -w /w flipper-dstar-mmdvm sh -c '
  cd ref/MMDVMHost && make -j"$(nproc)" >/w/host/out/mmdvmhost-build.log 2>&1 && ls -la MMDVM-Host &&
  if [ -d /w/ref/DStarGateway ]; then
    cd /w/ref/DStarGateway && make -j"$(nproc)" CPPFLAGS="-W -O2 -Wall -std=c++17 -include cstdint" \
      DStarGateway/dstargateway >/w/host/out/dstargateway-build.log 2>&1 && ls -la DStarGateway/dstargateway
  fi &&
  cd /w/host && rm -f out/vmodem-ct && cc -O2 -std=c11 -D_DEFAULT_SOURCE -o out/vmodem-ct sim/vmodem.c sim/cc1101_sim.c ../app/core/*.c -lm -lutil'
