#!/bin/sh
# Tests du programme ncmcfg_sim (version simulee). Usage : test_main.sh binaire
B=${1:-build/ncmcfg_sim}
D=$(dirname "$0")/data
T=${TMPDIR:-/tmp}/ncmcfg_t.$$
fails=0
ok() { echo "ok   $1"; }
ko() { echo "ECHEC $1"; fails=$((fails+1)); }
# run nom code_attendu motif -- args...
run() {
    nom=$1; code=$2; pat=$3; shift 3
    out=$("$B" "$@" 2>&1); rc=$?
    if [ "$rc" = "$code" ] && echo "$out" | grep -q -- "$pat"; then ok "$nom"
    else ko "$nom (code $rc) : $out"; fi
}
run t_main_plan_a 0 '64 <> 0' -n $D/pipe3.dsc
run t_main_plan_b 0 '2 <> 16' -n $D/pipe3.dsc
run t_main_plan_c 0 '18 <> 32' -n $D/pipe3.dsc
run t_main_envoi 0 'configuration envoyee' $D/special.dsc
run t_main_muet 2 'pas de réponse\|pas de reponse' -F $D/pipe3.dsc
run t_main_nack 2 'refus\|NCM' -N 11 $D/pipe3.dsc
run t_main_version 0 'NCM 3\.' -v
run t_main_delai 1 'delai' -t 0 $D/pipe3.dsc
run t_main_option 1 'inconnue' -z $D/pipe3.dsc
run t_main_absent 1 'ouvrir' /nonexistent.dsc
printf '# a\n# b\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 40\nLINK 10000 0, 0 0\nLINK 0 2, 40 0\n' > $T
run t_main_sc64 1 'MC2/32' -n $T
out=$("$B" -n $T 2>&1); echo "$out" | grep -q '40' && ok t_main_sc64_40 || ko t_main_sc64_40
rm -f $T
R=$HOME/ref/ncm/Ncm_mc2/CONFIG/TWOPIPE.DSC
if [ -f "$R" ]; then
    out=$("$B" -n "$R" 2>&1); rc=$?
    if [ "$rc" = 0 ] || { [ "$rc" = 1 ] && [ -n "$out" ]; }; then ok t_main_twopipe
    else ko "t_main_twopipe (code $rc)"; fi
fi
[ $fails = 0 ] || { echo "test_main.sh : $fails echec(s)"; exit 1; }
echo "test_main.sh : OK"
