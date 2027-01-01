#!/bin/sh
# helios-emu.sh -- compile DOOM with the real Helios C 2.08 compiler inside
# the t4 transputer emulator (Helios 1.31), link it, play the demos headless
# and compare every frame CRC with the PC reference logs (wad/ref_N.log).
#
#   tests/helios-emu.sh [demos]        default: "1 2 3"
#
# Environment:
#   HELIOS_EMU   emulator directory (default ~/transputer-commun/helios-emu);
#                its ./helios script runs Helios commands on emulated T800s.
#                Not in git: it holds a licensed Helios installation.
#   ZONEKB       DOOM zone size in KB (default 1800, fits a 4 MB node)
#   QUITAFTER    stop each demo after N frames (default: whole demo)
#
# Needs wad/doom1.wad and wad/ref_N.log (made by "make check-uchar").
# Exit code 0 when every frame matches.
set -u
TOP=$(cd "$(dirname "$0")/.." && pwd)
EMU=${HELIOS_EMU:-$HOME/transputer-commun/helios-emu}
DEMOS=${1:-"1 2 3"}
ZONEKB=${ZONEKB:-1800}
Q=${QUITAFTER:+-quitafter $QUITAFTER}
W=$EMU/travail
OPTS="-DNORMALUNIX -DDOOM_PROFILE -DDOOM_ASM"	# DOOM_ASM: platform/helios/*.s

[ -x "$EMU/helios" ] || { echo "helios-emu: no emulator in $EMU (set HELIOS_EMU)"; exit 2; }
[ -f "$TOP/wad/doom1.wad" ] || { echo "helios-emu: wad/doom1.wad missing"; exit 2; }
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT

# the emulator sees $W as /helios/doom
rm -f "$W"/*.c "$W"/*.h "$W"/*.s "$W"/*.o "$W"/h?.log "$W"/doom
cp "$TOP"/src/*.[ch] "$TOP"/gds/*.[ch] "$TOP"/platform/pc/*.c "$TOP"/platform/helios/*.s "$W"/ || exit 2
cp "$TOP/wad/doom1.wad" "$W"/ || exit 2

# compile in two emulator instances at once
SRCS=$(cd "$W" && ls *.c)
for k in 0 1; do
  { echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom'
    echo "$SRCS" | awk -v k=$k -v o="$OPTS" 'NR%2==k{print "c -c " o " " $1}'
    [ $k = 0 ] && (cd "$W" && for f in *.s; do echo "c -c $f"; done); } > "$T/c$k.cmd"
  HOTE_OPT="-T 900" "$EMU/helios" 1 "$T/c$k.cmd" > "$T/c$k.out" 2>&1 &
done
wait
n=$(echo "$SRCS" | wc -l)
ok=$(cat "$T"/c?.out | tr -d '\r' | grep -c ' 0 errors, 0 serious errors')
echo "compile: $ok of $n files accepted by Helios C, $(cd "$W" && ls *.s | wc -l) written in assembler"
if [ "$ok" != "$n" ]; then
  cat "$T"/c?.out | tr -d '\r' | grep -E ', (Error|Serious|Fatal)'; exit 1
fi

# link, then play the demos
{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom'; echo 'c -o doom *.o'
  for d in $DEMOS; do echo "doom -vtime -zonekb $ZONEKB -timedemo demo$d $Q -framelog h$d.log"; done
} > "$T/run.cmd"
HOTE_OPT="-T 7200" "$EMU/helios" 1 "$T/run.cmd" > "$T/run.out" 2>&1
# -timedemo always ends with "Error: timed N gametics..." (I_Error): not a failure
tr -d '\r' < "$T/run.out" | grep -E '^Error' | grep -v '^Error: timed ' && exit 1
[ -f "$W/doom" ] || { echo "helios-emu: link failed"; tr -d '\r' < "$T/run.out" | tail -20; exit 1; }
echo "link: doom, $(wc -c < "$W/doom") bytes"

rc=0
for d in $DEMOS; do
  ref=$TOP/wad/ref_$d.log
  [ -f "$ref" ] || { echo "demo$d: no $ref (run make check-uchar)"; rc=1; continue; }
  got=$(tr -d '\r' < "$W/h$d.log" | wc -l)
  if [ -n "${QUITAFTER:-}" ]; then want=$(head -n "$got" "$ref"); else want=$(cat "$ref"); fi
  if [ "$(tr -d '\r' < "$W/h$d.log")" = "$want" ]; then
    echo "demo$d: identical to the PC build ($got frames)"
  else
    echo "demo$d: DIFFERENT (first mismatch below)"; rc=1
    tr -d '\r' < "$W/h$d.log" | diff - "$ref" | head -4
  fi
done
exit $rc
