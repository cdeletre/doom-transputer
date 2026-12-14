#!/bin/sh
# Tests du programme dsc2rm. Usage : test_dsc2rm.sh binaire
B=${1:-build/dsc2rm}
D=$(dirname "$0")/data
T=${TMPDIR:-/tmp}/dsc2rm_t.$$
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
run t_d2r_lien0 1 'serveur' -h 00:0 $D/pipe3.dsc $T.rm
run t_d2r_lien4 1 'lien' -h 00:4 $D/pipe3.dsc $T.rm
run t_d2r_nom 1 'nom' -h ab-c:3 $D/pipe3.dsc $T.rm
run t_d2r_absent 1 'ouvrir' /nonexistent.dsc $T.rm
run t_d2r_usage 1 'usage' $D/pipe3.dsc
rm -f $T.rm
run t_d2r_normal 0 '' $D/pipe3.dsc $T.rm
[ -s $T.rm ] && ok t_d2r_cree || ko t_d2r_cree
grep -q 'Configure { driver; inmos MC2/32-2; pa_c.d }' $T.rm && ok t_d2r_defaut || ko t_d2r_defaut
run t_d2r_options 0 '' -o 'debug inmos MC2/32-2' -h 0A:2 $D/pipe3.dsc $T.rm
grep -q 'debug inmos' $T.rm && grep -q 'processor 0A	{ ~IO, , ~01, ; }' $T.rm && ok t_d2r_opt_ecrit || ko t_d2r_opt_ecrit
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~01; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_gabarit 0 'doit declarer ~01' -t $T.t $D/pipe3.dsc $T.rm
grep -c . $T.rm >/dev/null && grep -q 'Reset ' $T.rm && ok t_d2r_gabarit_bloc || ko t_d2r_gabarit_bloc
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~7; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_sans_01 0 'attention' -t $T.t $D/pipe3.dsc $T.rm
printf 'rien\r\n' > $T.t
run t_d2r_gabarit_sans_marque 1 'une seule ligne' -t $T.t $D/pipe3.dsc $T.rm
run t_d2r_gabarit_absent 1 'gabarit' -t /nonexistent.rm $D/pipe3.dsc $T.rm
rm -f $T.t $T.rm
if [ $fails = 0 ]; then echo "dsc2rm : OK"; exit 0; fi
echo "dsc2rm : $fails echec(s)"; exit 1
