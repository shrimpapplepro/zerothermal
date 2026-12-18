#!/usr/bin/env bash
# Builds the device .deb natively on a remote arm64 Debian trixie host, inside a
# Docker image with cmake, ninja and g++, and copies it to dist/. .

#   HOST=user@build-host IMAGE=<image> tools/build-device.sh
# HOST/IMAGE/REMOTE can also live in tools/local.env (gitignored).
set -euo pipefail
LOCAL_ENV="$(cd "$(dirname "$0")" && pwd)/local.env"
# shellcheck disable=SC1090
[ -f "$LOCAL_ENV" ] && . "$LOCAL_ENV"
: "${HOST:?set HOST=user@build-host (or put it in tools/local.env)}"
: "${IMAGE:?set IMAGE=<docker image with cmake/ninja/g++> (or put it in tools/local.env)}"
NAME="$(basename "$(cd "$(dirname "$0")/.." && pwd)")"
REMOTE="${REMOTE:-$NAME-src}"
SRC="$(cd "$(dirname "$0")/.." && pwd)"
GIT="$(git -C "$SRC" describe --always --dirty --abbrev=7 2>/dev/null || echo nogit)"

echo "==> sync to $HOST:~/$REMOTE"
ssh "$HOST" "mkdir -p $REMOTE"
rsync -a --delete --exclude build/ --exclude build-dev/ --exclude .git/ --exclude dist/ --exclude .DS_Store \
    --exclude third_party/fonts/ --exclude tools/local.env "$SRC/" "$HOST:$REMOTE/"

echo "==> build in $IMAGE ($GIT)"
ssh "$HOST" "cd $REMOTE && docker run --rm -u \$(id -u):\$(id -g) -e HOME=/tmp -v \$PWD:/src -w /src $IMAGE sh -ec '
    cmake -B build-dev -G Ninja -DZC_DEVICE=ON -DCMAKE_BUILD_TYPE=Release -DZT_GIT_OVERRIDE=$GIT >/dev/null
    cmake --build build-dev -j4
    rm -rf dist && cd build-dev && cpack -G DEB >/dev/null && ls ../dist/*.deb'"

mkdir -p "$SRC/dist"
rsync -a "$HOST:$REMOTE/dist/*.deb" "$SRC/dist/"
ls -la "$SRC"/dist/*.deb
