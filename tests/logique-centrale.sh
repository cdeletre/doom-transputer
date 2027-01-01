#!/bin/bash
# logique-centrale.sh -- central logic node (gds_sim -logic): the 3 demos
# must give the single-node reference frame log (wad/ref_N.log), with 1,
# 2, 4 and 11 render nodes, with frames forced onto LOGIC (-logicevery k)
# and the automap lines seen (-mappedlog) must be those of a single node.
# The attract loop (pages, demos, map changes, wipes from delegated
# frames) is played too, 12500 frames, against a single node, with 2 and
# 4 render nodes and with frames forced onto LOGIC.
# At most 2 runs at a time.  Needs wad/doom1.wad.  Exit 0 if all identical.
set -u
cd "$(dirname "$0")/../wad" || exit 2
B=../${B:-build}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0

run ()	# name demo gds_sim-options... -- doom-options...
{
    local name=$1 d=$2; shift 2
    local opts=() dopts=()
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do opts+=("$1"); shift; done
    [ $# -gt 0 ] && shift
    dopts=("$@")
    timeout 900 $B/gds_sim "${opts[@]}" -framelog "$T/$name.log" -- \
	$B/doom_pc -vtime -timedemo demo$d "${dopts[@]}" \
	> "$T/$name.out" 2> "$T/$name.err"
    local rc=$?
    if [ $rc -ne 0 ]; then
	echo "ECHEC $name : gds_sim rc=$rc"; grep -v '^PROF' "$T/$name.err" | tail -3
	return 1
    fi
    if ! cmp -s ref_$d.log "$T/$name.log"; then
	echo "ECHEC $name : $(diff ref_$d.log "$T/$name.log" | grep -c '^<') image(s) différente(s)," \
	     "première : $(diff ref_$d.log "$T/$name.log" | grep -m1 '^<')"
	return 1
    fi
    echo "ok    $name"
}

jobs=()
wait2 ()
{
    while [ "$(jobs -rp | wc -l)" -ge 2 ]; do wait -n || fail=1; done
}

for d in 1 2 3; do
    [ -f ref_$d.log ] || $B/doom_pc -vtime -timedemo demo$d -framelog ref_$d.log >/dev/null 2>&1
    for n in 1 2 4 11; do
	wait2; run d${d}_n$n $d -logic $n & done
    wait2; run d${d}_n4_e2 $d -logic 4 -- -logicevery 2 &
    wait2; run d${d}_n4_e3 $d -logic 4 -- -logicevery 3 &
    wait2; run d${d}_n11_e7 $d -logic 11 -- -logicevery 7 &
    wait2; run d${d}_n4_map $d -logic 4 -- -mappedlog "$T/d${d}_logic.map" &
    wait2; ( $B/doom_pc -vtime -timedemo demo$d -mappedlog "$T/d${d}_mono.map" >/dev/null 2>&1; true ) &
done
# attract loop: the reference from a single node
$B/doom_pc -vtime -quitafter 12500 -framelog "$T/attract_ref.log" >/dev/null 2>&1
attract ()	# name gds_sim-options... -- doom-options...
{
    local name=$1; shift
    local opts=()
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do opts+=("$1"); shift; done
    [ $# -gt 0 ] && shift
    timeout 900 $B/gds_sim "${opts[@]}" -framelog "$T/$name.log" -- \
	$B/doom_pc -vtime -quitafter 12500 "$@" > "$T/$name.out" 2> "$T/$name.err"
    local rc=$?
    if [ $rc -ne 0 ] || ! cmp -s "$T/attract_ref.log" "$T/$name.log"; then
	echo "ECHEC $name : rc=$rc, $(diff "$T/attract_ref.log" "$T/$name.log" | grep -c '^<') image(s) différente(s)"
	return 1
    fi
    echo "ok    $name ($(grep -o '[0-9]* screens sent back' "$T/$name.out"))"
}
wait2; attract boucle_n4 -logic 4 &
wait2; attract boucle_n2 -logic 2 &
wait2; attract boucle_n11_e7 -logic 11 -- -logicevery 7 &
while [ "$(jobs -rp | wc -l)" -gt 0 ]; do wait -n || fail=1; done

for d in 1 2 3; do
    if [ -s "$T/d${d}_mono.map" ] && cmp -s "$T/d${d}_mono.map" "$T/d${d}_logic.map"; then
	echo "ok    d${d} lignes vues ($(wc -l < "$T/d${d}_mono.map") lignes)"
    else
	echo "ECHEC d${d} lignes vues différentes ou absentes"; fail=1
    fi
    grep -h '^SNAP' "$T/d${d}_n4.err" | sed "s/^/demo$d /"
done
[ $fail -eq 0 ] && echo "logique-centrale : OK" || echo "logique-centrale : ECHEC"
exit $fail
