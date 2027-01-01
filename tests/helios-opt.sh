#!/bin/sh
# helios-opt.sh -- boucle d'essai des optimisations sous l'emulateur Helios.
#
#   tests/helios-opt.sh [fichiers .c ou .s (platform/helios) a recompiler]
#
# Recompile les fichiers donnes (de src/, gds/ ou platform/pc/) avec Helios C,
# relie doomopt avec les autres objets deja dans le dossier de l'emulateur,
# joue NFRAMES images de demo3 en temps simule (T800 a 25 MHz, memoire a
# 4 cycles), compare chaque image au PC (wad/ref_3.log) et affiche le temps
# de rendu. PCPROF=prefixe ecrit aussi le profil par adresse (tools/pcprof).
#
# NOLOG=1 : sans -framelog (son CRC coute cher : pour mesurer la cadence).
# Environnement : HELIOS_EMU, NFRAMES (300), CFLAGS_H (options de c en plus),
# DOOMARGS (options de doom en plus), MHZ (25), MEMCYC (4), ZONEKB (1800), T4BIN (~/t4-temps/t4 : t4 avec le temps simule).
set -u
TOP=$(cd "$(dirname "$0")/.." && pwd)
EMU=${HELIOS_EMU:-$HOME/transputer-commun/helios-emu}
W=$EMU/travail
N=${NFRAMES:-300}
OPTS="-DNORMALUNIX -DDOOM_PROFILE -DDOOM_ASM ${CFLAGS_H:-}"
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
cp "$TOP"/src/*.h "$TOP"/gds/*.h "$W"/ || exit 2
{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom'
  for f in "$@"; do
    b=$(basename "$f")
    for d in src gds platform/pc platform/helios; do [ -f "$TOP/$d/$b" ] && cp "$TOP/$d/$b" "$W/$b"; done
    case $b in
      *.s) rm -f "$W/${b%.s}.o"; echo "c -c $b";;
      *)   rm -f "$W/${b%.c}.o"; echo "c -c $OPTS $b";;
    esac
  done
  echo 'c -o doomopt *.o'
} > "$T/build.cmd"
{ echo 'set path=(. /helios/bin)'; echo 'cd /helios/doom'
  LOG="-framelog o3.log"; [ -n "${NOLOG:-}" ] && LOG=
  echo "doomopt -vtime -zonekb ${ZONEKB:-1800} -timedemo demo3 -quitafter $N $LOG ${DOOMARGS:-}"
} > "$T/run.cmd"
rm -f "$W/doomopt" "$W/o3.log"
# compile and link in one emulator run, play in another: the profile
# (PCPROF) must not count the linker, which runs at the same addresses
HOTE_OPT="-T 7200" "$EMU/helios" 1 "$T/build.cmd" > "$T/build.out" 2>&1
cat "$T/build.out" >> "$T/run.out"
env T4MHZ=${MHZ:-25} T4MEMCYC=${MEMCYC:-4} ${PCPROF:+T4PCPROF=$PCPROF} \
  HOTE_OPT="-T 7200 -t ${T4BIN:-$HOME/t4-temps/t4}" "$EMU/helios" 1 "$T/run.cmd" >> "$T/run.out" 2>&1
tr -d '\r' < "$T/run.out" | grep -E ', [1-9][0-9]* (errors|serious)|Serious|Fatal|rror|I_FastCall|I_FastCode|[Ww]arning:' | grep -v '^Error: timed ' | head -30
[ -f "$W/doomopt" ] || { echo "helios-opt: edition de liens ratee"; tr -d '\r' < "$T/run.out" | tail -20; exit 1; }
if [ -n "${NOLOG:-}" ]; then echo "images : non comparees (NOLOG)"; rc=0; else
got=$(tr -d '\r' < "$W/o3.log" | wc -l)
if [ "$(tr -d '\r' < "$W/o3.log")" = "$(head -n "$got" "$TOP/wad/ref_3.log")" ] && [ "$got" -gt 0 ]; then
  echo "images : $got identiques au PC"; rc=0
else
  echo "images : DIFFERENTES du PC ($got)"; tr -d '\r' < "$W/o3.log" | diff - "$TOP/wad/ref_3.log" | head -3; rc=1
fi
fi
tr -d '\r' < "$T/run.out" | grep -E '^PROF' | awk '{for(i=1;i<=NF;i++) if($i=="frames") f=$(i+1); else if($i=="render_s") r=$(i+1); else if ($i=="display_s") d=$(i+1); else if ($i=="ticker_s") t=$(i+1);
  printf "%s\n%d images : rendu %.1f ms, affichage %.1f ms, logique %.1f ms par image : %.2f images/s\n", $0, f, 1000*r/f, 1000*d/f, 1000*t/f, f/(d+t)}'
exit $rc
