#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The FM-1 package: firmware/build/kaosloops[-X.Y].fwsc.   ./build.sh [--release X.Y]
# Needs JieLi's Linux toolchain ($JIELI_TOOLCHAIN), three files of its AC79 SDK ($AC79_SDK) and Python 3 with Pillow:
# .github/workflows/release.yml has them all. fm1-base (MPL-2.0) is fetched at the commit below.
set -e
cd "$(dirname "$0")"
BASE=7bc43d485ee4bc3e2735f05beab88d5e897e4940
if [ ! -d fm1-base ]; then
    git init -q fm1-base
    git -C fm1-base fetch -q --depth 1 https://github.com/charlesvestal/fm1-base "$BASE"
    git -C fm1-base checkout -q FETCH_HEAD
    git -C fm1-base submodule update -q --init --recursive --depth 1
fi
test "$(git -C fm1-base rev-parse HEAD)" = "$BASE" || { echo "fm1-base is not at $BASE"; exit 1; }
mkdir -p build
cc -O2 -o build/mkbreaks tools/mkbreaks.c -lm
build/mkbreaks firmware/breaks_data.c
python3 fm1-base/tools/build.py firmware "$@"
