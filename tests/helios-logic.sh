#!/bin/sh
# helios-logic.sh -- the central logic node under the Helios emulator:
# LOGIC on /Cluster/01, render nodes on /Cluster/02 and /Cluster/04 (its
# neighbours on the ring), gdsrecv -logic 2 on the emulated GDS-II
# (/Cluster/05), as a CDL task force on the 6-node network (helios6).
# The GDS-II's frame log is compared with the PC reference (wad/ref_D.log).
#
#   tests/helios-logic.sh [demo]          default: 3
#
# Run tests/helios-emu.sh first: it compiles DOOM with Helios C (the doom
# binary in the emulator's work directory). This script compiles gdsrecv.
#
# Environment:
#   HELIOS_EMU   emulator directory (default ~/transputer-commun/helios-emu)
#   HELIOS6      6-node launcher (default ~/t4-temps/helios6)
#   QUITAFTER    frames to play (default 300)
#   ZONEKB       DOOM zone size in KB (default 1600)
#   DOOMOPT      extra doom options for all three DOOM processes
#   GDSOPT       extra gdsrecv options
#   NRENDER      render nodes, 2 (default: /Cluster/02 and 04) or 3 (and 03)
#   TOPO=logic7  the central logic topology (helios7): LOGIC on 01 linked to
#                T1-T4 (02-05), each linked to the GDS-II (06); NRENDER 1-4
#   TOPO=logic11 logic7 and a grid node behind each relay (helios11, 07-10);
#                NRENDER 1-8, relays first
#   DUMB="1 2 3" with TOPO=logic7 or logic11: these relays (render nodes
#                0-3, T1-T4) send their images to the GDS-II on their link
#                1 in dumb mode (-stripdumb), the GDS-II reads relay k on
#                its link k (-dumb); keep one relay (0, T1) in the Helios
#                network, for the GDS-II's output and its frame log. The
#                emulator then boots with the map logic7d or logic11d
#                (HELIOSMAP), where those links are not declared: else the
#                network server takes the GDS-II for crashed and tries to
#                boot it again through them
#   NOLOG=1      no frame log on the GDS-II (its CRCs cost about 2.4 s a
#                frame at 25 MHz): measures the frame rate, checks nothing
# Exit code 0 when every frame matches.
set -u
TOP=$(cd "$(dirname "$0")/.." && pwd)
EMU=${HELIOS_EMU:-$HOME/transputer-commun/helios-emu}
H6=${HELIOS6:-$HOME/t4-temps/helios6}
D=${1:-3}
N=${QUITAFTER:-300}
Z=${ZONEKB:-1600}
W=$EMU/travail
[ -f "$W/doom" ] || { echo "helios-logic: no $W/doom (run tests/helios-emu.sh)"; exit 2; }
[ -f "$TOP/wad/ref_$D.log" ] || { echo "helios-logic: no wad/ref_$D.log (make check-uchar)"; exit 2; }
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT

mkdir -p "$W/gds"
cp "$TOP"/gds/*.[ch] "$TOP"/gds/helios/*.[ch] "$W/gds/" || exit 2
rm -f "$W/gds/"*.o "$W/gds/gdsrecvl" "$W/lg.log" "$W/dlogic"

LOG="-framelog lg.log"; [ -n "${NOLOG:-}" ] && LOG=
# one line per component and for the task force (CDL compiler 2.04),
# no comma in an argument
A="-vtime -zonekb $Z -timedemo demo$D -quitafter $N ${DOOMOPT:-}"
R=${NRENDER:-2}
if [ "${TOPO:-anneau}" = logic7 ]; then
  # LOGIC linked to T1-T4 (/Cluster/02-05), each linked to the GDS-II (06)
  H6=${HELIOS7:-$EMU/helios7}; GPU=06
  case $R in 1) PU=02;; 2) PU="02 03";; 3) PU="02 03 04";; 4) PU="02 03 04 05";;
    *) echo "helios-logic: NRENDER 1 to 4 with TOPO=logic7"; exit 2;; esac
elif [ "${TOPO:-anneau}" = logic11 ]; then
  # logic7 plus one grid node behind each relay: 07 behind T1 (02), 08
  # behind T2, 09 behind T3, 10 behind T4 (helios11); relays first
  H6=${HELIOS11:-$EMU/helios11}; GPU=06
  PU=$(echo 02 03 04 05 07 08 09 10 | cut -d' ' -f1-$R)
  case $R in [1-8]) ;; *) echo "helios-logic: NRENDER 1 to 8 with TOPO=logic11"; exit 2;; esac
else
  GPU=05
  case $R in 2) PU="02 04";; 3) PU="02 04 03";; *) echo "helios-logic: NRENDER 2 or 3"; exit 2;; esac
fi
gs=; ls=; tf=; dg=
k=0
for pu in $PU; do
  ls="$ls, >| s$k, <| r$k"
  dn=
  for d in ${DUMB:-}; do
    [ "$d" = "$k" ] || continue
    [ "$GPU" = 06 ] && [ "$k" -le 3 ] || { echo "helios-logic: DUMB only for relays 0-3 with TOPO=logic7 or logic11"; exit 2; }
    dn=" -stripdumb 1"; dg="$dg -dumb $k $k"
  done
  tf="$tf ^^ n$k $A -renderonly -stripfd 3$dn"
  # no image pipe for a relay on a dumb link: Helios would send its
  # traffic there
  if [ -n "$dn" ]; then gs="$gs, ,"; else gs="$gs, <| i$k,"; fi
  k=$((k+1))
done
[ -n "$dg" ] && export HELIOSMAP=${TOPO}d
{
  echo "component gdsrecv { code /helios/doom/gds/gdsrecvl; puid /Cluster/$GPU; streams , , , , <| g, >| b$(echo "$gs" | sed -E 's/[ ,]+$//'); }"
  echo "component lg { code /helios/doom/doom; puid /Cluster/01; streams , , , >| g, <| b$ls; }"
  k=0
  for pu in $PU; do
    i=">| i$k,"
    for d in ${DUMB:-}; do [ "$d" = "$k" ] && i=","; done
    echo "component n$k { code /helios/doom/doom; puid /Cluster/$pu; streams , , , $i <| s$k, >| r$k; }"
    k=$((k+1))
  done
  echo
  echo "gdsrecv ${LOG} ${GDSOPT:-}$dg -logic $R ^^ lg $A -logic $R -stripfd 3$tf"
} > "$W/gds/dlogic.cdl"

{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom/gds'
  for f in gdsrecv gdsfast gds_scale crc32 stripmsg; do echo "c -c $f.c"; done
  echo 'c -o gdsrecvl gdsrecv.o gdsfast.o gds_scale.o crc32.o stripmsg.o'
  echo 'cd /helios/doom'
  # logic7 boots its nodes one after the other through T1: be sure they
  # are all there before the task force
  for pu in 01 $PU $GPU; do echo "ls /Cluster/$pu/tasks"; done
  echo 'cdl -o dlogic gds/dlogic.cdl'
  echo 'set cdl'
  echo 'dlogic'
} > "$T/run.cmd"
# the GDS-II (G300, VRAM, VSYNC) is emulated only with T4GDS: without it,
# gdsrecv sees no VSYNC and waits 1 s for it at every frame
mkdir -p "$T/gds"
# a task force launch fails about once in ten (Helios Processor Manager,
# see EMULATEUR-HELIOS.md): "Exec format error", "appears to have crashed",
# "failed to boot": launch again, at most 3 times
for try in 1 2 3; do
  T4GDS=${T4GDS:-$T/gds} HOTE_OPT="-m 23 -T ${TLIMIT:-5400}" "$H6" "$T/run.cmd" > "$T/run.out" 2>&1
  tr -d '\r' < "$T/run.out" > "$W/dlogic.out"
  grep -qE 'Exec format error|appears to have crashed|failed to boot|error contacting Processor Manager' "$W/dlogic.out" || break
  echo "helios-logic: task force launch failed (try $try), launching again"
done
grep -E ', (Error|Serious|Fatal)' "$W/dlogic.out" && { echo "helios-logic: gdsrecv does not compile"; exit 1; }
grep -E 'gdsrecv|LOGIC|render node|^Error|PROF' "$W/dlogic.out" | grep -v '^Error: timed ' | head -20
[ -n "${NOLOG:-}" ] && exit 0
[ -f "$W/lg.log" ] || { echo "helios-logic: no frame log (output: $W/dlogic.out)"; exit 1; }
got=$(tr -d '\r' < "$W/lg.log" | wc -l)
if [ "$(tr -d '\r' < "$W/lg.log")" = "$(head -n "$got" "$TOP/wad/ref_$D.log")" ] && [ "$got" -ge "$N" ]; then
  echo "demo$D: LOGIC + $R render nodes identical to the PC build ($got frames)"
else
  echo "demo$D: DIFFERENT or short ($got of $N frames; first mismatch below)"
  tr -d '\r' < "$W/lg.log" | diff - "$TOP/wad/ref_$D.log" | head -4
  exit 1
fi
