#!/bin/sh
# Tests du programme dsc2rm. Licence MIT (voir LICENSE).
# Usage : test_dsc2rm.sh binaire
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
# quiet nom -- args : code 0 et aucune sortie
quiet() {
    nom=$1; shift
    out=$("$B" "$@" 2>&1); rc=$?
    if [ "$rc" = 0 ] && [ -z "$out" ]; then ok "$nom"
    else ko "$nom (code $rc) : $out"; fi
}
run t_d2r_lien0 1 'serveur' -h 00:0 $D/pipe3.dsc $T.rm
run t_d2r_lien4 1 'lien' -h 00:4 $D/pipe3.dsc $T.rm
run t_d2r_nom 1 'nom' -h ab-c:3 $D/pipe3.dsc $T.rm
run t_d2r_absent 1 'ouvrir' /nonexistent.dsc $T.rm
run t_d2r_usage 1 'usage' $D/pipe3.dsc
rm -f $T.rm
quiet t_d2r_normal $D/pipe3.dsc $T.rm
[ -s $T.rm ] && ok t_d2r_cree || ko t_d2r_cree
grep -q 'Configure { driver; inmos MC2/32-2; pa_c.d }' $T.rm && ok t_d2r_defaut || ko t_d2r_defaut
quiet t_d2r_options -o 'debug inmos MC2/32-2' -h 0A:2 $D/pipe3.dsc $T.rm
grep -q 'debug inmos' $T.rm && grep -q 'processor 0A	{ ~IO, , ~01, ; }' $T.rm && ok t_d2r_opt_ecrit || ko t_d2r_opt_ecrit
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~01; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_gabarit 0 'doit declarer ~01' -t $T.t $D/pipe3.dsc $T.rm
grep -q 'Reset     { driver; ; pa_ra.d }' $T.rm && ok t_d2r_gabarit_bloc || ko t_d2r_gabarit_bloc
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~010; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_mot_entier 0 'attention, ~01 absent' -t $T.t $D/pipe3.dsc $T.rm
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~01x; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_mot_entier_x 0 'attention, ~01 absent' -t $T.t $D/pipe3.dsc $T.rm
printf '~01\r\n#NCMCFG' > $T.t
run t_d2r_mot_fin 0 'doit declarer' -t $T.t $D/pipe3.dsc $T.rm
out=$("$B" -t $T.t $D/pipe3.dsc $T.rm 2>&1); echo "$out" | grep -q attention && ko t_d2r_mot_fin_sans_attention || ok t_d2r_mot_fin_sans_attention
# deux hotes (10000 et 10002) : seul le premier lien d'hote va a la racine
"$B" $D/deux_hotes.dsc $T.rm >/dev/null 2>&1 && grep -q 'processor 01	{ ~00, , ~02, ; }' $T.rm && grep -q 'processor 02	{ , , ~01, ; }' $T.rm && ok t_d2r_deux_hotes || ko t_d2r_deux_hotes
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~7; }\r\n#NCMCFG\r\n}\r\n' > $T.t
run t_d2r_sans_01 0 'attention' -t $T.t $D/pipe3.dsc $T.rm
printf 'rien\r\n' > $T.t
run t_d2r_gabarit_sans_marque 1 'une seule ligne' -t $T.t $D/pipe3.dsc $T.rm
run t_d2r_gabarit_absent 1 'gabarit' -t /nonexistent.rm $D/pipe3.dsc $T.rm
# un echec ne touche pas a une carte existante
printf 'a\r\n#NCMCFG\r\n#NCMCFG\r\n' > $T.t
printf 'ancienne carte\r\n' > $T.rm; cp $T.rm $T.ref
run t_d2r_echec_deux_marques 1 'une seule ligne' -t $T.t $D/pipe3.dsc $T.rm
cmp -s $T.rm $T.ref && ok t_d2r_echec_intact || ko t_d2r_echec_intact
run t_d2r_echec_lien0 1 'serveur' -h 00:0 $D/pipe3.dsc $T.rm
cmp -s $T.rm $T.ref && ok t_d2r_echec_lien0_intact || ko t_d2r_echec_lien0_intact
printf '# a\n# b\nPROCESSOR 0 10000\nPROCESSOR 1 0\n' > $T.d
run t_d2r_sans_hote 1 "aucune liaison" $T.d $T.rm
cmp -s $T.rm $T.ref && ok t_d2r_sans_hote_intact || ko t_d2r_sans_hote_intact
# la sortie ne doit etre ni le gabarit ni le .dsc
printf 'network /X {\r\n\tprocessor 00\t{ ~IO, , , ~01; }\r\n#NCMCFG\r\n}\r\n' > $T.t
cp $T.t $T.ref
run t_d2r_meme_gabarit 1 'la sortie ne doit pas etre' -t $T.t $D/pipe3.dsc $T.t
cmp -s $T.t $T.ref && ok t_d2r_meme_gabarit_intact || ko t_d2r_meme_gabarit_intact
cp $D/pipe3.dsc $T.d; cp $D/pipe3.dsc $T.ref
run t_d2r_meme_entree 1 'la sortie ne doit pas etre' $T.d $T.d
cmp -s $T.d $T.ref && ok t_d2r_meme_entree_intact || ko t_d2r_meme_entree_intact
# un echec tardif ne supprime pas une sortie existante
printf 'a\r\n#NCMCFG\r\n#NCMCFG\r\n' > $T.t
printf 'ancienne carte\r\n' > $T.rm; cp $T.rm $T.ref
run t_d2r_echec_existant 1 'une seule ligne' -t $T.t $D/pipe3.dsc $T.rm
cmp -s $T.rm $T.ref && ok t_d2r_echec_existant_intact || ko t_d2r_echec_existant_intact
rm -f $T.t $T.rm $T.ref $T.d
if run t_d2r_croisees 0 'attention, 8 liaison(s) pair - impair (la 1re : 0 L2 - 1 L1)' $D/../../exemples/pont8.dsc $T.rm
[ -s $T.rm ] && ok t_d2r_croisees_ecrit || ko t_d2r_croisees_ecrit
rm -f $T.rm
[ $fails = 0 ]; then echo "dsc2rm : OK"; exit 0; fi
echo "dsc2rm : $fails echec(s)"; exit 1
