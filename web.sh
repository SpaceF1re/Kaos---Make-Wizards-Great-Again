#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The browser version: docs/play/index.html, one file. Needs clang with wasm-ld, and Python 3.
set -e
cd "$(dirname "$0")"
mkdir -p build docs/play
cc -O2 -o build/mkbreaks tools/mkbreaks.c -lm
build/mkbreaks firmware/breaks_data.c 2>/dev/null
clang --target=wasm32 -msign-ext -O2 -ffp-contract=off -std=gnu99 -nostdlib -ffreestanding -DWEB -Isim/inc -Ifirmware -Wl,--no-entry -Wl,--strip-all \
    -o build/app.wasm sim/sim.c firmware/engine.c firmware/breaks_data.c
python3 - <<'P'
import base64
s = open('sim/page.html').read().replace('@@WASM@@', base64.b64encode(open('build/app.wasm', 'rb').read()).decode())
open('docs/play/index.html', 'w').write(s)
print('docs/play/index.html', len(s), 'bytes')
P
