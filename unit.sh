#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# A virtual FM-1: the tests of ./test.sh again, on the machine code ./build.sh made for the FM-1.   ./unit.sh
# The build's code is disassembled with JieLi's tools and turned into C (unit/pi32v2.py), then runs in the FM-1's memory map beside
# this computer's own build: every block of sound, every screen, light, saved byte and USB answer must be the same. SAVE goes to a
# simulated flash chip, with the power cut at every single operation of it, and while a pattern plays. It also counts what the sound costs (unit/engvm.c).
# unit/frames: what docs/play sends to an FM-1 for a sound (unit/usb_page.js), received, saved, and there after off and on.
# Not in it: the start code, the clocks, the USB and audio hardware, how long an instruction takes. About a minute.
set -e -o pipefail
cd "$(dirname "$0")"
T="${JIELI_TOOLCHAIN:?set it to where the JieLi toolchain is}/pi32v2/bin"; O=build/unit; ELF=app/build/kaosloops.elf
test -f "$ELF" || { echo "./build.sh first"; exit 1; }
mkdir -p $O build
CC="${CC:-cc}"; F="-std=gnu99 -ffp-contract=off -w -Iunit -Iapp -Isim/inc -I$O"
"$T/objdump" -t "$ELF" > $O/sym.txt; "$T/objdump" -d -mcpu=r3 "$ELF" > $O/dis.txt
awk '{n = $NF} n ~ /^(eng|usr|usr_busy|u|usb|fm1_ms|flash_ok)$/ {printf "#define AT_%s 0x%s\n#define SZ_%s 0x%s\n", n, $1, n, $(NF - 1)}' $O/sym.txt > $O/at.h
cat $O/sym.txt $O/dis.txt | python3 unit/pi32v2.py 'eng_[a-z_]+|sound|bk_go' '' > $O/cpu_eng.c
cat $O/sym.txt $O/dis.txt | python3 unit/pi32v2.py 'app_(init|frame|render|splash|sysex|overload|panic|say)|d_[a-z0-9]+|plat_store_.*|sysex_byte|ota_frame_(get|done)|sound|bk_go|eng_block' \
    'lcd_.*|plat_(buttons|enc|lights|leds|lock|unlock|midi_.*|sysex_.*|sense|analog_mask)|fm1_.*|usb_.*|touch_.*|fl_.*_ram|ota_wire_send' > $O/cpu_app.c
test -f build/breaks.o || { $CC -O2 -o build/mkbreaks tools/mkbreaks.c -lm; build/mkbreaks app/breaks_data.c 2>/dev/null; $CC -O2 -c -o build/breaks.o app/breaks_data.c; }
$CC $F -O1 -c -o $O/cpu_eng.o $O/cpu_eng.c & A=$!
$CC $F -O1 -c -o $O/cpu_app.o $O/cpu_app.c & B=$!
$CC $F -O2 -c -o $O/pc.o app/engine.c; $CC $F -O2 -c -o $O/cpu.o unit/cpu.c
cp $O/pc.o $O/pc_.o; objcopy $(nm $O/pc_.o | awk '$2 ~ /[TBDRCV]/ {print "--redefine-sym " $3 "=pc_" $3}') $O/pc_.o
$CC $F -O2 -include unit/vmeng.h -c -o $O/engvm.o unit/engvm.c; $CC $F -O2 -DVM=20 -include unit/vmeng.h -c -o $O/engtest.o sim/engtest.c
$CC $F -O2 -DVM=20 -c -o $O/uitest.o sim/uitest.c
wait $A; wait $B
$CC -o $O/engtest $O/engtest.o $O/engvm.o $O/cpu.o $O/cpu_eng.o $O/pc_.o build/breaks.o -lm
$CC -o $O/uitest $O/uitest.o $O/cpu.o $O/cpu_app.o $O/pc.o build/breaks.o -lm
export BUILD=app/build
$O/engtest > $O/engtest.log 2>&1 & A=$!
LOCK=0 LOADS=1 COLD=1 $O/engtest > $O/load.log 2>&1 & B=$!
$O/uitest > $O/uitest.log 2>&1 & C=$!
R=0
# (one more at a time: four in all)
for f in unit/frames/*.bin; do for p in 0 1 2; do FRAMES=$f PART=$p/3 $O/uitest > $O/save$p.log 2>&1 || R=1; tail -4 $O/save$p.log; done; done
wait $C || R=1; tail -8 $O/uitest.log
wait $A || R=1; tail -2 $O/engtest.log
wait $B || R=1; echo "what the sound costs, the caches emptied before every block of 256 frames:"; cat $O/load.log
exit $R
