#!/bin/sh
# clean build in the tc32 docker image; the makefile does not track headers
set -e
cd "$(dirname "$0")/.."
docker run --rm --platform linux/amd64 -v "$PWD":/src -w /src/usb-power-zh-z38 tc32-build sh -c \
	'mkdir -p tools/linux && ln -sfn /opt/tc32/tc32 tools/linux/tc32 && make -s clean "$@" >/dev/null && make -s "$@"' sh "$@"
