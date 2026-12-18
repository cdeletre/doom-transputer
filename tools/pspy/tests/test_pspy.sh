#!/bin/sh
# Tests de bout en bout de pspy_sim. Usage : test_pspy.sh binaire
# Licence MIT (voir ../ncmcfg/LICENSE)
B=${1:-build/pspy_sim}
fails=0
ok() { echo "ok   $1"; }
ko() { echo "ECHEC $1"; fails=$((fails+1)); }

t_aide() {
    out=$("$B" -h 2>&1); rc=$?
    if [ "$rc" = 0 ] && echo "$out" | grep -q pspy \
       && echo "$out" | grep -q '1\.0' && echo "$out" | grep -q 'Andy Rabagliati'
    then ok t_aide; else ko "t_aide (code $rc) : $out"; fi
}
t_aide

[ "$fails" = 0 ] || { echo "$fails echec(s)"; exit 1; }
