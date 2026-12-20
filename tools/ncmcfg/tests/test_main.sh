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
run t_main_muet 2 'pas de reponse' -F $D/pipe3.dsc
run t_main_nack 2 'connexions (11)' -N 11 $D/pipe3.dsc
run t_main_nack14 2 'remise a zero (14)' -N 14 $D/pipe3.dsc
run t_main_nack17 2 'reservation (17)' -N 17 $D/pipe3.dsc
run t_main_close_apres_erreur 2 'closed=1' -D -N 11 $D/pipe3.dsc
run t_main_dump_ok 0 'reset=1 nconn=3 nalloc=3 closed=1 violations=0' -D $D/pipe3.dsc
run t_main_k 0 'reset=0 nconn=3' -k -D $D/pipe3.dsc
run t_main_k_nack14 0 'configuration envoyee' -k -N 14 $D/pipe3.dsc
run t_main_special_non_envoyes 0 'nalloc=2 closed=1' -D $D/special.dsc
run t_main_special_plan 0 'speciaux (non reserves) : 1200 1300' -n $D/special.dsc
run t_main_u2 0 '65 <> 0' -n -u 2 $D/pipe3.dsc
run t_main_u9 1 'utilisateur' -u 9 $D/pipe3.dsc
run t_main_u_texte 1 'utilisateur' -u 2x $D/pipe3.dsc
run t_main_t_texte 1 'delai' -t 5x $D/pipe3.dsc
run t_main_t_manquant 1 'usage' $D/pipe3.dsc -t
run t_main_hote_ncu 0 'NCU 1 :' -n -u 8 $D/pipe3.dsc
run t_main_version 0 'NCM 3\.' -v
run t_main_version_invalide 2 'reponse invalide' -V -1.-1 -v
run t_main_version_invalide_envoi 2 'closed=1' -D -V -1.-1 $D/pipe3.dsc
run t_main_version_4 0 'attention, NCM 3.0' -V 4.0 -v
run t_main_version_4_envoi 0 'configuration envoyee' -V 4.0 $D/pipe3.dsc
run t_main_delai 1 'delai' -t 0 $D/pipe3.dsc
run t_main_option 1 'inconnue' -z $D/pipe3.dsc
run t_main_absent 1 'ouvrir' /nonexistent.dsc
printf '# a\n# b\nPROCESSOR 0 10000\nPROCESSOR 1 0\nLINK 10000 0, 0 1\n' > $T.x
run t_main_x_refus 1 'processeur' -x -n $T.x
run t_main_sans_x 0 'NCU 0' -n $T.x
out=$("$B" -q $D/pipe3.dsc 2>&1); [ $? = 0 ] && [ -z "$out" ] && ok t_main_q || ko "t_main_q : $out"
rm -f $T.x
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
run t_main_moni_q 0 'Enter command' -K Q
run t_main_moni_f10 0 'quitte sans Q' -K '!'
run t_main_moni_muet 2 'pas de contact' -F -K Q
run t_main_h 0 'usage' -h
run t_main_j_refus 1 'journal' -j /nonexistent/x/y -K Q
"$B" -j $T.j -K Q >/dev/null 2>&1; rc=$?
if [ "$rc" = 0 ] && grep -q ' > 13$' $T.j; then ok t_main_j; else ko "t_main_j (code $rc)"; fi
rm -f $T.j
NCMCFG=-F "$B" -K Q >/dev/null 2>&1; rc=$?
[ "$rc" = 2 ] && ok t_main_env || ko "t_main_env (code $rc)"
out=$(NCMCFG=x.dsc "$B" -v 2>&1); rc=$?
if [ "$rc" = 1 ] && echo "$out" | grep -q NCMCFG; then ok t_main_env_fichier; else ko "t_main_env_fichier (code $rc) : $out"; fi
out=$(NCMCFG='   ' "$B" -v 2>&1); rc=$?
if [ "$rc" = 0 ] && echo "$out" | grep -q 'NCM 3\.'; then ok t_main_env_blancs; else ko "t_main_env_blancs (code $rc) : $out"; fi
out=$(NCMCFG='-u 2' "$B" -n -u 3 $D/pipe3.dsc 2>&1); rc=$?
if [ "$rc" = 0 ] && echo "$out" | grep -q '66 <> 0'; then ok t_main_env_priorite; else ko "t_main_env_priorite (code $rc) : $out"; fi
out=$(NCMCFG=$(printf 'a%.0s' $(seq 300)) "$B" -v 2>&1); rc=$?
if [ "$rc" = 1 ] && echo "$out" | grep -q 'NCMCFG trop long'; then ok t_main_env_long; else ko "t_main_env_long (code $rc) : $out"; fi
out=$(NCMCFG=$(printf -- '-q %.0s' $(seq 33)) "$B" -v 2>&1); rc=$?
if [ "$rc" = 1 ] && echo "$out" | grep -q 'NCMCFG trop long'; then ok t_main_env_mots; else ko "t_main_env_mots (code $rc) : $out"; fi
run t_main_c_conforme 0 'conforme au plan' -c -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_absente 3 'absente' -c -P $D/pipe3.dsc $D/special.dsc
run t_main_c_sens 3 'sens unique' -c -E sens -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_reset 0 'attention' -c -E reset -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_page 2 'non reconnue' -c -E page -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_muet 2 'pas de reponse' -c -F $D/pipe3.dsc
run t_main_c_touches 0 'autres_touches=0 q=1' -D -c -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_page_q 2 'q=1' -D -c -E page -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_c_sans_fichier 1 'usage' -c
run t_main_c_n 1 'incompatibles' -c -n $D/pipe3.dsc
"$B" -j $T.j -c -P $D/pipe3.dsc $D/pipe3.dsc >/dev/null 2>&1
run t_main_c_rejoue 0 'conforme au plan' -J $T.j -c $D/pipe3.dsc
rm -f $T.j
# Journaux reels de Duncan (2026-12-16) : gardes hors du depot (fichiers
# partages, non publies). Rejoues s'ils sont presents dans NCMCFG_JOURNAUX
# (par defaut ~/ref/ami-input), sinon sautes.
J=${NCMCFG_JOURNAUX:-$HOME/ref/ami-input}
J1=$J/journal-2026-12-16/S.TXT
J2E=$J/journal-2026-12-16-essai2/E.TXT
J2S=$J/journal-2026-12-16-essai2/S.TXT
if [ -f "$J1" ] && [ -f "$J2E" ] && [ -f "$J2S" ]; then
# 1er essai : en-tetes "N C U  0   link board.", pages "No connections.",
# Q sur chaque page, fin du flux apres la derniere
run t_main_c_duncan1 3 'absente' -J "$J1" -c $D/special.dsc
run t_main_r_duncan1 0 '' -r $T.r -J "$J1"
run t_main_r_duncan1_vide 0 'reserves : ;' -n -x $T.r
rm -f $T.r
# 2e essai : envoi puis verification
run t_main_duncan2_envoi 0 'configuration envoyee' -u 1 -J "$J2E" $D/special2.dsc
run t_main_duncan2_verif 0 'conforme au plan (5 paires sur 2 NCU)' -u 1 -c -J "$J2S" $D/special2.dsc
run t_main_duncan2_ecart 3 'absente' -u 1 -c -J "$J2S" $D/pipe3.dsc
else
echo "saute : journaux reels de Duncan absents ($J)"
fi
# exemple DOOM : 3 blocs de 8, 3 maitres, GDS ; liens exacts sans renumerotation
run t_main_doom3x8_plan 0 'proc 1400 :  L0->L0  L1->L1  L3->L3' -n -x $D/../../exemples/doom3x8.dsc
run t_main_doom3x8_verif 0 'conforme au plan (56 paires sur 2 NCU)' -x -c -P $D/../../exemples/doom3x8.dsc $D/../../exemples/doom3x8.dsc
# deux entrees utilisateur : 10000 (-u) et 1000n (entree n)
run t_main_deux_hotes 0 'NCU 0 :  64 <> 0  2 <> 18  16 <> 65' -n -x $D/deux_hotes.dsc
run t_main_deux_hotes_u2 1 'entree utilisateur 2' -n -x -u 2 $D/deux_hotes.dsc
run t_main_deux_hotes_renum 1 'plusieurs entrees utilisateur' -n $D/deux_hotes_renum.dsc
# ponts entre NCU (-p) : deux liaisons pair - impair
P=$D/pont.dsc
run t_main_pont_sans_p 1 'voir -p' -n -x $P
run t_main_pont_plan 0 'ponts (2 sur 8) : 0 L2 - 1 L1 par 88:88 ; 1 L3 - 2 L0 par 89:89' -n -x -p 88-95 $P
run t_main_pont_plan_ncu0 0 'NCU 0 :  64 <> 0  2 <> 88  32 <> 89' -n -x -p 88-95 $P
run t_main_pont_plan_ncu1 0 'NCU 1 :  88 <> 16  89 <> 18' -n -x -p 88-95 $P
run t_main_pont_croise 0 'NCU 1 :  95 <> 16  94 <> 18' -n -x -p 88-95:95-88 $P
run t_main_pont_epuise 1 'plus de pont libre (1 declare par -p)' -n -x -p 90 $P
run t_main_pont_envoi 0 'reset=1 nconn=5' -D -x -p 88-95 $P
run t_main_pont_verif 0 'conforme au plan (5 paires sur 2 NCU)' -x -c -p 88-95 -P $P $P
run t_main_pont_verif_sans_p 3 'en trop' -x -c -P $P -p 88-95 $D/pipe3.dsc
run t_main_pont_syntaxe 1 'syntaxe' -n -x -p 88- $P
run t_main_pont_processeur 1 'processeur' -n -x -p 12 $P
run t_main_pont_special 1 'processeur special 1200' -n -x -p 88:75 $D/special.dsc
run t_main_pont_conflit 1 "celui de l'entree utilisateur 1" -n -x -p 64 $P
run t_main_pont_avert 0 'attention, pont sur le canal 66 du NCU 0 = entree utilisateur 3' -n -x -p 66-67 $P
run t_main_pont8 0 'conforme au plan (17 paires sur 2 NCU)' -x -c -p 88-95 -P $D/../../exemples/pont8.dsc $D/../../exemples/pont8.dsc
run t_main_pont8_croise 0 'NCU 1 :  95 <> 16  94 <> 32' -n -x -p 88-95:95-88 $D/../../exemples/pont8.dsc
out=$(NCMCFG='-p 88-95' "$B" -n -x $P 2>&1); rc=$?
if [ "$rc" = 0 ] && echo "$out" | grep -q 'ponts (2 sur 8)'; then ok t_main_pont_env; else ko "t_main_pont_env (code $rc) : $out"; fi
run t_main_pont_deux_hotes_renum 0 'ponts (1 sur 1)' -n -p 88 $D/deux_hotes_renum.dsc
run t_main_pont_r 0 '' -r $T.r -x -p 88-95:95-88 -P $P
if grep -q 'rejouer avec -p 88:95,89:94' $T.r && grep -q 'LINK 0 2, 1 1' $T.r; then ok t_main_pont_r_ecrit; else ko "t_main_pont_r_ecrit : $(cat $T.r)"; fi
run t_main_pont_r_relu 0 'NCU 1 :  95 <> 16  94 <> 18' -n -x -p 88-95:95-88 $T.r
rm -f $T.r
run t_main_doom3x10_verif 0 'conforme au plan (71 paires sur 2 NCU)' -x -c -P $D/../../exemples/doom3x10.dsc $D/../../exemples/doom3x10.dsc
run t_main_r 0 '' -r $T.r -P $D/pipe3.dsc
run t_main_r_relu 0 '64 <> 0' -n -x $T.r
rm -f $T.r
run t_main_r_fichier 1 'qu.avec -c' -r $T.r $D/pipe3.dsc
run t_main_r_n 1 'incompatibles' -r $T.r -n -P $D/pipe3.dsc
run t_main_r_refus 1 'impossible a creer' -r /nonexistent/x/y -P $D/pipe3.dsc
run t_main_rc 0 'conforme au plan' -r $T.r -c -P $D/pipe3.dsc $D/pipe3.dsc
run t_main_rc_ecart 3 'absente' -r $T.r -c -P $D/pipe3.dsc $D/special.dsc
run t_main_r_page 2 'non reconnue' -r $T.r -E page -P $D/pipe3.dsc
rm -f $T.r
run t_main_r_efface_lien 2 'pas de reponse' -r $T.r -F -P $D/pipe3.dsc
[ ! -e $T.r ] && ok t_main_r_efface || ko t_main_r_efface
cp $D/pipe3.dsc $T.c
run t_main_r_meme 1 'meme fichier' -c -P $D/pipe3.dsc -r $T.c $T.c
cmp -s $D/pipe3.dsc $T.c && ok t_main_r_meme_intact || ko t_main_r_meme_intact
printf 'contenu\n' > $T.r
run t_main_r_garde 2 'pas de reponse' -r $T.r -F -P $D/pipe3.dsc
[ "$(cat $T.r)" = contenu ] && ok t_main_r_garde_intact || ko t_main_r_garde_intact
run t_main_n_sans_fichier 1 'usage' -n
out=$(NCMCFG=-j "$B" $D/pipe3.dsc 2>&1); rc=$?
if [ "$rc" = 1 ] && echo "$out" | grep -q 'sans valeur'; then ok t_main_env_sans_valeur_j; else ko "t_main_env_sans_valeur_j (code $rc) : $out"; fi
cp $D/pipe3.dsc $T.c
out=$(NCMCFG=-r "$B" $T.c 2>&1); rc=$?
if [ "$rc" = 1 ] && echo "$out" | grep -q 'sans valeur'; then ok t_main_env_sans_valeur_r; else ko "t_main_env_sans_valeur_r (code $rc) : $out"; fi
cmp -s $D/pipe3.dsc $T.c && ok t_main_env_sans_valeur_r_intact || ko t_main_env_sans_valeur_r_intact
run t_main_j_meme_dsc 1 'meme fichier' -j $T.c -c -P $D/pipe3.dsc $T.c
cmp -s $D/pipe3.dsc $T.c && ok t_main_j_meme_dsc_intact || ko t_main_j_meme_dsc_intact
run t_main_j_meme_r 1 'meme fichier' -j $T.c -r $T.c -P $D/pipe3.dsc
cmp -s $D/pipe3.dsc $T.c && ok t_main_j_meme_r_intact || ko t_main_j_meme_r_intact
rm -f $T.r $T.c
[ $fails = 0 ] || { echo "test_main.sh : $fails echec(s)"; exit 1; }
echo "test_main.sh : OK"
