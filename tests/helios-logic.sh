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
#   ZONERELAY    logic19: zone of the relays R1-R3 (4 MB nodes), in KB
#   GFXRAM=1     logic19: the IWAD's graphics (tests/gfxwad.py) in the /ram
#                of X1 (sprites) and X2 (walls, flats), read by the render
#                nodes (-gfxwad) instead of the host's file server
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
#   TOPO=logic13 logic11 and two Helios access nodes for the grid
#                (helios13, 11 and 12); map logic13d, where the links
#                between relays and grid nodes are not declared. NRENDER
#                1-8: 02-05, then 08 09 10 07 (PUS: another list).
#                DUMB may then name grid
#                nodes (4-7) too: each sends on its link 0 to its relay,
#                which forwards its images (-forward) on its own dumb link
#                to the GDS-II; every image names its node (-stripnode)
#   SNAPDUMB=1   with TOPO=logic13: LOGIC's snapshots and the returns of
#                the DUMB nodes on dumb links too (-nodelink, -snaplink,
#                -snapfwd), map logic13e; not for 02 or 07
#   REAL=1       with TOPO=logic7, logic11 or logic13, the MC2's speeds
#                (checked on the machine, 2027-01-01): LOGIC and T1-T4 at 30 MHz, 4 memory
#                cycles; the GDS-II and the grid at 25 MHz, 5 cycles; links at 1.7 MB/s between LOGIC, T1-T4 and the
#                GDS-II (direct), 1.3 MB/s elsewhere (through a C004). Sets
#                the t4 variables (t4 nodes: 2 LOGIC, 3-6 T1-T4, 7 GDS-II)
#                not already set
#   TOPO=logic19 12 render nodes around LOGIC (helios19, proposal of
#                2027-01-01): relays R1-R3 (02-04), A1-A3 (07 10 13) behind
#                them, B (08 11 14) and C (09 12 15) behind the As; Helios
#                reaches them through access nodes (05 16 17). NRENDER
#                1-12; every node on dumb links (images, snapshots and
#                returns), map logic19
#   SIMGO=K      with REAL=1: Helios and DOOM start at the PC's clock, the
#                simulated time begins when the GDS-II shows its K-th image
#                (t4 T4SIMGO, T4SIMGO_TOP): on a big network and a busy
#                PC, Helios's delays expire under simulated time at the
#                start (nodes taken for crashed). Keep K well below 200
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
if [ -n "${REAL:-}" ]; then
  # logic19: LOGIC (t4 node 2) and R1-R3 (3-5) at 30 MHz; GDS-II 7;
  #  links R-A through a C004 (1.3 MB/s)
  case "${TOPO:-anneau}" in logic7|logic11|logic13|logic19) ;;
    *) echo "helios-logic: REAL needs TOPO=logic7, logic11, logic13 or logic19"; exit 2;; esac
  r() { eval "[ -n \"\${$1:-}\" ]" || export "$1=$2"; }
  # logic19: t4 node 6 is X1, a grid node (25 MHz, links through C004s)
  fast="3 4 5 6"; [ "${TOPO:-}" = logic19 ] && fast="3 4 5"
  r T4MHZ 25; r T4MEMCYC 5; r T4LIEN 1.3
  for n in 2 $fast; do r T4MHZ_$n 30; r T4MEMCYC_$n 4; done
  r T4LIEN_2 1.7; r T4LIEN_7 1.7
  for n in $fast; do r T4LIEN0_$n 1.7; r T4LIEN1_$n 1.7; done
fi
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
elif [ "${TOPO:-anneau}" = logic19 ]; then
  # 12 render nodes around LOGIC (helios19): relays R1-R3 (02-04), then
  # A1-A3 (07 10 13) behind them, then B1-B3 and C1-C3 behind the As
  H6=${HELIOS19:-$EMU/helios19}; GPU=06
  PU=$(echo ${PUS:-02 03 04 07 10 13 08 11 14 09 12 15} | cut -d' ' -f1-$R)
  case $R in [1-9]|1[0-2]) ;; *) echo "helios-logic: NRENDER 1 to 12 with TOPO=logic19"; exit 2;; esac
  export HELIOSMAP=${HELIOSMAP:-logic19}
elif [ "${TOPO:-anneau}" = logic13 ]; then
  # logic11 plus two Helios access nodes for the grid (11 on the root,
  # linked to 07 08 and 12; 12 linked to 09 10): the links between each
  # relay and its grid node are not in the map (logic13d), they are for
  # DUMB; 07, behind T1 whose GDS-II link stays with Helios, comes last
  H6=${HELIOS13:-$EMU/helios13}; GPU=06
  PU=$(echo ${PUS:-02 03 04 05 08 09 10 07} | cut -d' ' -f1-$R)
  case $R in [1-8]) ;; *) echo "helios-logic: NRENDER 1 to 8 with TOPO=logic13"; exit 2;; esac
  # SNAPDUMB: LOGIC's links to 03-05 out of the map too
  [ -n "${SNAPDUMB:-}" ] && export HELIOSMAP=${HELIOSMAP:-logic13e}
  export HELIOSMAP=${HELIOSMAP:-logic13d}
else
  GPU=05
  case $R in 2) PU="02 04";; 3) PU="02 04 03";; *) echo "helios-logic: NRENDER 2 or 3"; exit 2;; esac
fi
if [ -n "${GFXRAM:-}" ]; then
  [ "${TOPO:-}" = logic19 ] || { echo "helios-logic: GFXRAM needs TOPO=logic19"; exit 2; }
  python3 -I "$TOP/tests/gfxwad.py" "$TOP/wad/DOOM1.WAD" "$W/gfxs.wad" "$W/gfxp.wad" || exit 2
fi
gs=; ls=; tf=; dg=; lx=
isdumb() { for d in ${DUMB:-}; do [ "$d" = "$1" ] && return 0; done; return 1; }
# relay processor in front of grid processor $1, and its link to it
relayof() { case $1 in 07) echo "02 3";; 08) echo "03 2";; 09) echo "04 2";; 10) echo "05 2";; esac; }
# render node index of processor $1 in PU (none: empty)
indexof() { j=0; for q in $PU; do [ "$q" = "$1" ] && { echo $j; return; }; j=$((j+1)); done; }
# SNAPDUMB=1: snapshots and returns on the dumb links too (logic13e)
sd() { [ -n "${SNAPDUMB:-}" ] && isdumb $1; }
if [ "${TOPO:-}" = logic19 ]; then
  # every node on dumb links: images, snapshots and returns. Group g
  # (0-2) is Rg, then Ag behind its link 2, then Bg and Cg behind links 1
  # and 2 of Ag; LOGIC and the GDS-II reach group g on their link g.
  k=0
  for pu in $PU; do
    case $pu in
    02|03|04) g=$((${pu#0} - 2)); dn=" -stripdumb 1";;
    07|10|13) g=$(( (${pu#0} - 7) / 3 )); dn=" -stripdumb 0";;
    *)        g=$(( (${pu#0} - 8) / 3 )); dn=" -stripdumb 0";;
    esac
    eval "g$k=$g; p$k=$pu"
    dg="$dg -dumb $k $g"; lx="$lx -nodelink $k $g"
    eval "dn$k=\"\$dn -stripnode $k -snaplink 0 $k\""
    ls="$ls, ,"; gs="$gs, ,"
    k=$((k+1))
  done
  # who passes on whose images and snapshots
  j=0
  while [ $j -lt $k ]; do
    eval "pu=\$p$j"
    case $pu in
    07|10|13) r=$(( (${pu#0} - 7) / 3 ))		# Ag behind Rg's link 2
      eval "dn$r=\"\$dn$r -snapfwd 2 $j\"";;
    08|09|11|12|14|15)
      a=$(( (${pu#0} - 8) / 3 * 3 + 7 ))		# Ag, in front of it
      al=$(( (${pu#0} - 8) % 3 + 1 ))		# its link 1 (B) or 2 (C)
      r=$(( (${pu#0} - 8) / 3 ))
      ai=$(indexof $(printf %02d $a))
      [ -n "$ai" ] || { echo "helios-logic: $pu renders without $(printf %02d $a) in front of it"; exit 2; }
      eval "dn$ai=\"\$dn$ai -forward $al 1 -snapfwd $al $j\""
      eval "dn$r=\"\$dn$r -snapfwd 2 $j\"";;
    esac
    j=$((j+1))
  done
  # each relay passes on the images of its whole group (Ag's link 2)
  j=0
  while [ $j -lt 3 ] && [ $j -lt $k ]; do
    n=0; q=0
    while [ $q -lt $k ]; do eval "[ \$g$q = $j ] && [ \$p$q != \$p$j ]" && n=$((n+1)); q=$((q+1)); done
    [ $n -gt 0 ] && eval "dn$j=\"\$dn$j -forward 2 $n\""
    j=$((j+1))
  done
  # ZONERELAY: the zone of R1-R3 (4 MB) apart from the grid nodes' (2 MB)
  j=0
  while [ $j -lt $k ]; do
    Aj=$A; eval "pu=\$p$j"
    case $pu in 02|03|04) [ -n "${ZONERELAY:-}" ] && Aj=$(echo "$A" | sed "s/-zonekb $Z /-zonekb $ZONERELAY /");; esac
    [ -n "${GFXRAM:-}" ] && Aj="$Aj -gfxwad /Cluster/05/ram/gfxs.wad /Cluster/16/ram/gfxp.wad"
    eval "tf=\"\$tf ^^ n$j \$Aj -renderonly -stripfd 3\$dn$j\""; j=$((j+1))
  done
  DUMB=$(seq 0 $((k-1)) | tr '\n' ' '); SNAPDUMB=1
else
k=0
for pu in $PU; do
  if sd $k; then
    [ "${TOPO:-}" = logic13 ] && [ "$pu" != 02 ] && [ "$pu" != 07 ] || { echo "helios-logic: SNAPDUMB needs TOPO=logic13, and not 02 or 07 (LOGIC reaches Helios through 02)"; exit 2; }
    ls="$ls, ,"
  else
    ls="$ls, >| s$k, <| r$k"
  fi
  dn=
  if isdumb $k; then
    case $pu in
    0[2-5])
      # a relay: link 1 to the GDS-II, which reads it on its link pu-2
      [ "$GPU" = 06 ] || { echo "helios-logic: DUMB needs TOPO=logic7, logic11 or logic13"; exit 2; }
      gl=$((${pu#0} - 2))
      dn=" -stripdumb 1"; dg="$dg -dumb $k $gl"
      # the grid node behind this relay on a dumb link too (logic13):
      # the relay passes its images on
      for q in $PU; do
        set -- $(relayof $q)
        j=$(indexof $q)
        [ "${1:-}" = "$pu" ] && isdumb $j && dn="$dn -forward $2 -stripnode $k"
        [ "${1:-}" = "$pu" ] && sd $j && dn="$dn -snapfwd $2 $j"
      done;;
    *)
      [ "${TOPO:-}" = logic13 ] || { echo "helios-logic: DUMB for a grid node needs TOPO=logic13"; exit 2; }
      set -- $(relayof $pu)
      r=$(indexof $1)
      [ -n "$r" ] && isdumb $r || { echo "helios-logic: grid node $k on a dumb link needs its relay $1 rendering, in DUMB"; exit 2; }
      gl=$((${1#0} - 2))
      dn=" -stripdumb 0 -stripnode $k"; dg="$dg -dumb $k $gl";;
    esac
  fi
  # snapshots: LOGIC's link to the relay in front (or to this relay)
  if sd $k; then
    dn="$dn -snaplink 0 $k"; lx="$lx -nodelink $k $gl"
  fi
  tf="$tf ^^ n$k $A -renderonly -stripfd 3$dn"
  # no image pipe for a node on a dumb link: Helios would send its
  # traffic there
  if [ -n "$dn" ]; then gs="$gs, ,"; else gs="$gs, <| i$k,"; fi
  k=$((k+1))
done
fi
[ -n "$dg" ] && [ -z "${HELIOSMAP:-}" ] && export HELIOSMAP=${TOPO}d
{
  echo "component gdsrecv { code /helios/doom/gds/gdsrecvl; puid /Cluster/$GPU; streams , , , , <| g, >| b$(echo "$gs" | sed -E 's/[ ,]+$//'); }"
  echo "component lg { code /helios/doom/doom; puid /Cluster/01; streams , , , >| g, <| b$(echo "$ls" | sed -E 's/[ ,]+$//'); }"
  k=0
  for pu in $PU; do
    i=">| i$k,"
    for d in ${DUMB:-}; do [ "$d" = "$k" ] && i=","; done
    if sd $k; then
      echo "component n$k { code /helios/doom/doom; puid /Cluster/$pu; }"
    else
      echo "component n$k { code /helios/doom/doom; puid /Cluster/$pu; streams , , , $i <| s$k, >| r$k; }"
    fi
    k=$((k+1))
  done
  echo
  echo "gdsrecv ${LOG} ${GDSOPT:-}$dg -logic $R ^^ lg $A -logic $R -stripfd 3$lx$tf"
} > "$W/gds/dlogic.cdl"

{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom/gds'
  for f in gdsrecv gdsfast gds_scale crc32 stripmsg; do echo "c -c $f.c"; done
  echo 'c -o gdsrecvl gdsrecv.o gdsfast.o gds_scale.o crc32.o stripmsg.o'
  echo 'cd /helios/doom'
  # logic7 boots its nodes one after the other through T1: be sure they
  # are all there before the task force
  for pu in 01 $PU $GPU; do echo "ls /Cluster/$pu/tasks"; done
  [ "${TOPO:-}" = logic13 ] && for pu in 11 12 07 08 09 10; do echo "ls /Cluster/$pu/tasks"; done
  [ "${TOPO:-}" = logic19 ] && for pu in 05 16 17 02 03 04 07 08 09 10 11 12 13 14 15; do echo "ls /Cluster/$pu/tasks"; done
  if [ -n "${GFXRAM:-}" ]; then
    echo 'cp /helios/doom/gfxs.wad /Cluster/05/ram/gfxs.wad'
    echo 'cp /helios/doom/gfxp.wad /Cluster/16/ram/gfxp.wad'
    echo 'ls -l /Cluster/05/ram /Cluster/16/ram'
  fi
  echo 'cdl -o dlogic gds/dlogic.cdl'
  echo 'set cdl'
  echo 'dlogic'
} > "$T/run.cmd"
# the GDS-II (G300, VRAM, VSYNC) is emulated only with T4GDS: without it,
# gdsrecv sees no VSYNC and waits 1 s for it at every frame
mkdir -p "$T/gds"
if [ -n "${SIMGO:-}" ]; then
  export T4SIMGO="$T/simgo" T4SIMGO_TOP="$SIMGO"; rm -f "$T4SIMGO"
fi
# a task force launch fails about once in ten (Helios Processor Manager,
# see EMULATEUR-HELIOS.md): "Exec format error", "appears to have crashed",
# "failed to boot": launch again, at most 3 times
for try in 1 2 3; do
  T4GDS=${T4GDS:-$T/gds} HOTE_OPT="-m 23 -T ${TLIMIT:-5400}" "$H6" "$T/run.cmd" > "$T/run.out" 2>&1
  tr -d '\r' < "$T/run.out" > "$W/dlogic.out"
  [ -n "${SIMGO:-}" ] && rm -f "$T4SIMGO"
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
