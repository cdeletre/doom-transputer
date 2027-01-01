#!/bin/sh
# helios-linkbench.sh -- tests/helios/linkbench.c under the Helios emulator
# (helios7, central logic topology): 64000-byte blocks from T4 (/Cluster/05,
# link 1) to the GDS-II (/Cluster/06, link 3), through a Helios pipe then
# through that link in dumb mode; the receiver prints its processor cost.
#
#   tests/helios-linkbench.sh [blocks]     default: 30
#
# LBRUN: the runs, default "lbpipe lbdumb"; the dumb run last, as it takes
# that link out of the Helios network. A task force launch fails about
# once in ten (see helios-logic.sh): the whole run is then started again,
# at most 3 times.
# Environment: HELIOS_EMU, T4MHZ, T4MEMCYC (as tests/helios-logic.sh).
set -u
TOP=$(cd "$(dirname "$0")/.." && pwd)
EMU=${HELIOS_EMU:-$HOME/transputer-commun/helios-emu}
W=$EMU/travail
N=${1:-30}
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
mkdir -p "$W/lb" "$T/gds"
cp "$TOP/tests/helios/linkbench.c" "$W/lb/"
cat > "$W/lb/lbpipe.cdl" <<X
component s { code /helios/doom/lb/linkbench; puid /Cluster/05; streams , , , , >| p; }
component r { code /helios/doom/lb/linkbench; puid /Cluster/06; streams , , , , <| p; }

s pipe send $N ^^ r pipe recv $N
X
cat > "$W/lb/lbdumb.cdl" <<X
component s { code /helios/doom/lb/linkbench; puid /Cluster/05; }
component r { code /helios/doom/lb/linkbench; puid /Cluster/06; }

s dumb send $N 1 ^^ r dumb recv $N 3
X
{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom/lb'
  echo 'c -o linkbench linkbench.c'
  for pu in 01 02 03 04 05 06; do echo "ls /Cluster/$pu/tasks"; done
  echo 'cdl -o lbpipe lbpipe.cdl'; echo 'cdl -o lbdumb lbdumb.cdl'
  echo 'set cdl'
  for tf in ${LBRUN:-lbpipe lbdumb}; do
    if [ "$tf" = lbdumb ]; then
      # without CDL (the task force of two stream-less components fails
      # with "Exec format error" every time): remote, receiver first
      echo "remote 06 /helios/doom/lb/linkbench dumb recv $N 3 &"
      echo "remote 05 /helios/doom/lb/linkbench dumb send $N 1"
      echo "sleep 5"
    else echo "$tf"; fi
  done
} > "$T/run.cmd"
for try in 1 2 3; do
  T4GDS=${T4GDS:-$T/gds} HOTE_OPT="-m 23 -T ${TLIMIT:-1800}" "$EMU/helios7" "$T/run.cmd" > "$T/run.out" 2>&1
  tr -d '\r' < "$T/run.out" > "$W/lb/linkbench.out"
  grep -qE 'Exec format error|appears to have crashed|failed to boot' "$W/lb/linkbench.out" || break
  echo "helios-linkbench: task force launch failed (try $try), launching again"
done
grep -E 'linkbench|Serious|Error' "$W/lb/linkbench.out"
