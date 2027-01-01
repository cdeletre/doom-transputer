#!/bin/sh
# run.sh -- DOOM's hot loops (hb.c) built by INMOS ANSI C D7214c and by
# Helios C 2.08, run on the same emulated T800 in simulated time.
#
#   tests/compare-cc/run.sh [MHZ [MEMCYC]]      (default 25 MHz, 5 cycles)
#
# Needs, outside git:
#   ICTOOLS     INMOS D7214c toolset with lower-case names (icc.btl,
#               ilink.btl, icollect.btl, startup.lnk, *.lib, *.h),
#               default ~/ref/inmos-c-d7214c/d7214c/ictools/lower
#   T4          t4 with simulated time (default ~/t4-temps/t4)
#   HELIOS_EMU  Helios under t4 (default ~/transputer-commun/helios-emu)
# Both programs print the same checksums; ticks are 64 us (priority 1).
set -e
MHZ=${1:-25}
MEM=${2:-5}
ICTOOLS=${ICTOOLS:-$HOME/ref/inmos-c-d7214c/d7214c/ictools/lower}
T4=${T4:-$HOME/t4-temps/t4}
HELIOS_EMU=${HELIOS_EMU:-$HOME/transputer-commun/helios-emu}
SRC=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

cp "$SRC/hb.c" "$SRC/pad.c" "$W/"
cd "$W"
export ISEARCH="$ICTOOLS/"
run () { "$T4" -s8 -ss -se -sb "$@" | tr -d '\r' | { grep -v '^-I-EMU' || true; }; }
# pad.c first: otherwise hb.c's code lands in on-chip RAM
run "$ICTOOLS/icc.btl" pad.c -t8
run "$ICTOOLS/icc.btl" hb.c -t8 -fs -dHB_INMOS
run "$ICTOOLS/ilink.btl" pad.tco hb.tco -f startup.lnk -t8 -o hb.lku
run "$ICTOOLS/icollect.btl" hb.lku -t
echo "== INMOS C D7214c, $MHZ MHz, memory $MEM cycles"
T4MHZ=$MHZ T4MEMCYC=$MEM run hb.btl

mkdir -p "$HELIOS_EMU/travail/cc"
cp "$SRC/hb.c" "$HELIOS_EMU/travail/cc/"
printf 'set path=(. /helios/bin)\ncd /helios/doom/cc\nc -o hb hb.c\nhb\n' > hb.cmd
echo "== Helios C 2.08, $MHZ MHz, memory $MEM cycles"
T4MHZ=$MHZ T4MEMCYC=$MEM HOTE_OPT="-T 3000 -t $T4" \
    "$HELIOS_EMU/helios" 1 "$W/hb.cmd" 2>&1 | tr -d '\r' |
    grep -E 'priority|ticks|rror'
