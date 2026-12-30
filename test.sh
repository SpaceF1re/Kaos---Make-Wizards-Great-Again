#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The tests, on this computer: the engine alone, then the whole instrument played by a script. ./test.sh [DIR for WAVs and pictures]
set -e
cd "$(dirname "$0")"
mkdir -p build
CC="${CC:-cc}"
F="-O2 -g -ffp-contract=off -std=gnu99 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers $SAN"
$CC -O2 -o build/mkbreaks tools/mkbreaks.c -lm
build/mkbreaks firmware/breaks_data.c 2>/dev/null
$CC $F -c -o build/breaks.o firmware/breaks_data.c
$CC $F -Ifirmware -o build/engtest sim/engtest.c firmware/engine.c build/breaks.o -lm & P=$!
$CC $F -Isim/inc -Ifirmware -o build/uitest sim/uitest.c firmware/engine.c build/breaks.o -lm
wait $P
build/engtest $1 > build/engtest.log 2>&1 & E=$!
build/uitest $1 || { cat build/engtest.log; exit 1; }
wait $E || { cat build/engtest.log; exit 1; }
tail -1 build/engtest.log
