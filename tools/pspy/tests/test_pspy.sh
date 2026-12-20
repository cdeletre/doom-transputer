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

# Faux MC2 (PSPY_FAKE) : une ligne de transputer = ^ *[0-9]+ +T[0-9]
# Sous Linux, les options commencent par '-' (SWITCHAR de check.c) ; -x
# ignore le modele (l'entree standard n'est pas un terminal).
N=../ncmcfg
# DOOM3X10 du 2026-12-16 (avant le cablage 9-0), fige : les scenarios /pa
# ci-dessous dependent de la numerotation qu'il donne.
DOOM=tests/data/doom3x10-20261216.dsc
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
lignes() { grep -c '^ *[0-9][0-9]* *T[0-9]' "$1"; }

t_spec_premier() {
    PSPY_FAKE=dsc=$N/tests/data/special.dsc,etat=$T/e1 \
        "$B" -r -x < /dev/null > "$T/spec.out" 2> "$T/spec.err"; rc=$?
    n=$(lignes "$T/spec.out")
    if [ "$rc" = 0 ] && [ "$n" = 5 ]; then ok t_spec_premier
    else ko "t_spec_premier (code $rc, $n lignes)"; cat "$T/spec.out" "$T/spec.err"; fi
}
t_spec_premier

t_doom_premier() {
    PSPY_FAKE=dsc=$DOOM,etat=$T/e2 \
        "$B" -r -x < /dev/null > "$T/doom1.out" 2> "$T/doom1.err"; rc=$?
    n=$(lignes "$T/doom1.out")
    if [ "$rc" = 0 ] && [ "$n" = 37 ]; then ok t_doom_premier
    else ko "t_doom_premier (code $rc, $n lignes)"; cat "$T/doom1.out" "$T/doom1.err"; fi
}
t_doom_premier

# Symptome de Duncan : au deuxieme appel sans /pa, les routeurs perimes
# repondent aux sondes avec leurs anciens numeros.
t_doom_second_sans_pa() {
    PSPY_FAKE=dsc=$DOOM,etat=$T/e2 \
        "$B" -r -x < /dev/null > "$T/doom2.out" 2> "$T/doom2.err"; rc=$?
    n=$(lignes "$T/doom2.out")
    n1=$(lignes "$T/doom1.out")
    if [ "$n1" = 37 ] && [ "$n" -ge 1 ] && { [ "$n" -lt 37 ] ||
         { [ "$rc" != 0 ] && grep -q 'Check link connections' "$T/doom2.err"; }; }
    then ok "t_doom_second_sans_pa (code $rc, $n lignes)"
    else ko "t_doom_second_sans_pa (code $rc, $n lignes)"; cat "$T/doom2.out" "$T/doom2.err"; fi
}
t_doom_second_sans_pa

# ---- Mode Parsytec /pa ----
# Lettre de fin de ligne : ] p, ] i ou ] -. sansl retire la lettre.
P=tests/data/petit.dsc
D=$DOOM
tplignes() { grep '^ *[0-9][0-9]* *T[0-9]' "$1"; }
sansl() { tplignes "$1" | sed 's/ \][ pi-]*$/ ]/'; }
lettre() { tplignes "$1" | awk -v n="$2" '$1 == n { print $NF }'; }

t_pa_option() {
    PSPY_FAKE=dsc=$P "$B" -r -PA -x < /dev/null > "$T/opt.out" 2> "$T/opt.err"; rc=$?
    n=$(lignes "$T/opt.out")
    PSPY_FAKE=dsc=$P "$B" -px < /dev/null > "$T/opt2.out" 2>&1; rc2=$?
    n2=$(lignes "$T/opt2.out")
    "$B" -h > "$T/opt3.out" 2>&1
    # -p garde son sens (modele sur l'entree standard) : -p -f se contredisent
    "$B" -p -f inexistant < /dev/null > "$T/opt4.out" 2>&1; rc4=$?
    "$B" -pa -f inexistant < /dev/null > "$T/opt5.out" 2>&1; rc5=$?
    if [ "$rc" = 0 ] && [ "$n" = 5 ] && grep -q '\] [pi-]$' "$T/opt.out" \
       && [ "$rc2" = 0 ] && [ "$n2" = 0 ] && grep -q Usage "$T/opt2.out" \
       && grep -q -- '-pa ' "$T/opt3.out" \
       && [ "$rc4" = 1 ] && grep -q 'either -f or -p' "$T/opt4.out" \
       && [ "$rc5" = 1 ] && ! grep -q 'either -f or -p' "$T/opt5.out" \
       && grep -q 'cannot open network template' "$T/opt5.out"
    then ok t_pa_option
    else ko "t_pa_option (codes $rc $rc2 $rc4 $rc5, $n/$n2 lignes)"
         cat "$T/opt.out" "$T/opt.err" "$T/opt2.out" "$T/opt4.out" "$T/opt5.out"; fi
}
t_pa_option

# /j fichier : les lignes de trace de pspy (# session, # reset Parsytec,
# # lien, # temoin, # lettre) vont dans ce fichier, avec ou sans /i ; la
# sortie standard ne change pas ; avec /i, la sortie d'erreur garde les
# memes lignes. Fichier impossible a ouvrir : message, code 1, rien
# d'explore.
t_journal() {
    PSPY_FAKE=dsc=$P "$B" -r -pa -x < /dev/null > "$T/j0.out" 2> "$T/j0.err"
    PSPY_FAKE=dsc=$P "$B" -r -pa -j "$T/j1.txt" -x < /dev/null \
        > "$T/j1.out" 2> "$T/j1.err"; rc1=$?
    PSPY_FAKE=dsc=$P "$B" -r -pa -i -j "$T/j2.txt" -x < /dev/null \
        > "$T/j2.out" 2> "$T/j2.err"; rc2=$?
    PSPY_FAKE=dsc=$P,etat=$T/jx "$B" -r -pa -j "$T/absent/j.txt" -x < /dev/null \
        > "$T/j3.out" 2> "$T/j3.err"; rc3=$?
    PSPY_FAKE=dsc=$P "$B" -r -j "$T/j4.txt" -x < /dev/null > "$T/j4.out" 2>&1; rc4=$?
    PSPY_FAKE=dsc=$P "$B" -r -x < /dev/null > "$T/j5.out" 2>&1
    "$B" -h > "$T/j6.out" 2>&1
    if [ "$rc1" = 0 ] && cmp -s "$T/j0.out" "$T/j1.out" && [ ! -s "$T/j1.err" ] \
       && grep -q '^# session Parsytec : [0-9]' "$T/j1.txt" \
       && grep -q '^# reset Parsytec : noeud [0-9]* lien [0-3]$' "$T/j1.txt" \
       && grep -q '^# lien [0-3] du noeud [0-9]* : ' "$T/j1.txt" \
       && grep -q '^# temoin : noeud [0-9]* lien [0-3]$' "$T/j1.txt" \
       && [ "$(grep -c '^# lettre noeud [0-9]* : [pi-]$' "$T/j1.txt")" = 4 ] \
       && [ "$rc2" = 0 ] && cmp -s "$T/j2.err" "$T/j2.txt" \
       && [ "$(grep -v '^# session' "$T/j1.txt" | wc -l)" = "$(grep -v '^# session' "$T/j2.txt" | wc -l)" ] \
       && [ "$rc3" = 1 ] && grep -qx "pspy : journal $T/absent/j.txt impossible a ouvrir" "$T/j3.err" \
       && [ ! -s "$T/j3.out" ] && [ ! -e "$T/jx" ] \
       && [ "$rc4" = 0 ] && cmp -s "$T/j4.out" "$T/j5.out" && [ -f "$T/j4.txt" ] \
       && grep -q -- '-j <file>' "$T/j6.out"
    then ok t_journal
    else ko "t_journal (codes $rc1 $rc2 $rc3 $rc4)"; cat "$T/j1.txt" "$T/j1.err" "$T/j3.out" "$T/j3.err"
         diff "$T/j2.err" "$T/j2.txt"; fi
}
t_journal

# Premier appel : /pa trouve le meme reseau qu'ispy.
t_pa_premier_identique() {
    PSPY_FAKE=dsc=$D,etat=$T/p1 "$B" -r -pa -x < /dev/null \
        > "$T/pa1.out" 2> "$T/pa1.err"; rc=$?
    sansl "$T/pa1.out" > "$T/pa1.sans"
    tplignes "$T/doom1.out" > "$T/doom1.tp"
    if [ "$rc" = 0 ] && [ "$(lignes "$T/pa1.out")" = 37 ] \
       && cmp -s "$T/pa1.sans" "$T/doom1.tp"
    then ok t_pa_premier_identique
    else ko "t_pa_premier_identique (code $rc)"; diff "$T/doom1.tp" "$T/pa1.sans"; cat "$T/pa1.err"; fi
}
t_pa_premier_identique

# Lettres du premier appel : racine -, les autres p ou -, aucun i.
NP_DOOM=32  # releve au premier passage (36 noeuds du MC2 : 32 p, 4 -)
t_pa_lettre_premier() {
    rac=$(lettre "$T/pa1.out" 0)
    np=$(tplignes "$T/pa1.out" | grep -c '\] p$')
    nm=$(tplignes "$T/pa1.out" | grep -c '\] -$')
    if [ "$rac" = - ] && [ $((np + nm)) = 37 ] && [ "$np" -ge 18 ] \
       && [ "$np" = "$NP_DOOM" ]
    then ok "t_pa_lettre_premier ($np p, $nm -)"
    else ko "t_pa_lettre_premier (racine '$rac', $np p, $nm -)"; cat "$T/pa1.out"; fi
}
t_pa_lettre_premier

# Deuxieme appel /r /pa apres un premier appel sans /pa : tout est retrouve.
t_pa_second() {
    PSPY_FAKE=dsc=$D,etat=$T/p2 "$B" -r -x < /dev/null > /dev/null 2>&1
    PSPY_FAKE=dsc=$D,etat=$T/p2 "$B" -r -pa -i -x < /dev/null \
        > "$T/pa2.out" 2> "$T/pa2.err"; rc=$?
    cp "$T/p2" "$T/p2.apres2"
    sansl "$T/pa2.out" > "$T/pa2.sans"
    # troisieme appel, autre session (la marque depend de l'heure)
    sleep 1
    PSPY_FAKE=dsc=$D,etat=$T/p2 "$B" -r -pa -x < /dev/null \
        > "$T/pa3.out" 2> "$T/pa3.err"; rc3=$?
    sansl "$T/pa3.out" > "$T/pa3.sans"
    if [ "$rc" = 0 ] && [ "$(lignes "$T/pa2.out")" = 37 ] \
       && cmp -s "$T/pa2.sans" "$T/doom1.tp" \
       && [ "$rc3" = 0 ] && cmp -s "$T/pa3.sans" "$T/doom1.tp"
    then ok t_pa_second
    else ko "t_pa_second (codes $rc $rc3)"; cat "$T/pa2.out" "$T/pa2.err" "$T/pa3.out" "$T/pa3.err"; fi
}
t_pa_second

# Boucles du tore : seuls des perimes et des temoins (tpid 255) ont ete
# remis a zero pendant le deuxieme appel. La session finale est la marque
# des routeurs du fichier d'etat (etat 2).
# Ordre des series (spec, "Ordre revise le 2026-12-18") dans la trace -i
# du deuxieme appel : au plus deux series par noeud ; la deuxieme porte sur
# un seul lien, celui du temoin, demarre juste avant elle, apres la premiere.
t_pa_ordre() {
    res=$(awk '
        # "# reset Parsytec : noeud N lien L" ; "# temoin : noeud N lien L"
        /^# reset Parsytec : / {
            nd = $6
            if (prec != "reset " nd) {          # nouvelle serie
                serie[nd]++
                if (serie[nd] == 2 && tem[nd] != $8) bad = bad " temoin:" nd
                if (serie[nd] == 1 && tem[nd] != "") bad = bad " temoin_avant:" nd
            }
            nl[nd "," serie[nd]]++
            prec = "reset " nd; next }
        /^# temoin : / { tem[$5] = $7; prec = "temoin"; next }
        { prec = "" }
        END { for (k in serie) {
                  if (serie[k] > 2) bad = bad " series:" k
                  if (serie[k] == 2) { deux++; if (nl[k ",2"] != 1) bad = bad " liens:" k } }
              print deux + 0, bad }' "$T/pa2.err")
    deux=${res%% *}; bad=${res#* }
    if [ -z "$bad" ] && [ "$deux" -ge 1 ]
    then ok "t_pa_ordre ($deux noeuds a deux series)"
    else ko "t_pa_ordre ($res)"; grep '^# \(reset\|temoin\|lien\)' "$T/pa2.err" | head -60; fi
}
t_pa_ordre

t_pa_boucles() {
    r=$(awk '$1 == "reset" { n++ } END { print n + 0 }' "$T/p2.apres2")
    bad=$(awk '$2 == 2 && NF >= 8 && $3 >= 256 { s = int($3 / 256) }
               $1 == "reset" { r[NR] = $3 }
               END { for (k in r) if (r[k] >= 0 && int(r[k] / 256) == s \
                                      && r[k] % 256 != 255) print r[k] }' "$T/p2.apres2")
    s=$(awk '$2 == 2 && NF >= 8 { print int($3 / 256); exit }' "$T/p2.apres2")
    if [ -n "$s" ] && [ "$s" -ge 1 ] && [ "$r" -ge 1 ] && [ -z "$bad" ]
    then ok "t_pa_boucles (session $s, $r resets)"
    else ko "t_pa_boucles (session '$s', $r resets, ids : $bad)"; cat "$T/p2.apres2"; fi
}
t_pa_boucles

t_pa_jamais_racine() {
    if grep -qx 'racinec0 0' "$T/p2.apres2" && grep -qx 'racinec0 0' "$T/p2"
    then ok t_pa_jamais_racine
    else ko t_pa_jamais_racine; grep racinec0 "$T/p2.apres2" "$T/p2"; fi
}
t_pa_jamais_racine

# Sequence materielle 0xC0 (journal "c0 noeud date valeur paquet segment
# suivant" du fichier d'etat du faux) : pour chaque lien remis a zero,
# 0, 1, 2, 3, 1<<l dans un meme paquet iserver (mode brut), les valeurs non
# nulles dans un meme segment de 32 octets du routeur parent (aucune ne
# reste dans le registre pendant que le routeur attend la suite du paquet),
# puis 0 dans un autre paquet au moins 10 ms plus tard, puis au moins 10 ms
# avant l'octet suivant recu par ce noeud.
seq_c0() {
    awk '
        function fin(m) { if (nb++ < 6) bad = bad " " m ":" $2 "@" $3 }
        $1 != "c0" { next }
        { nd = $2; t = $3; v = $4; pq = $5; sg = $6; su = $7
          k = etape[nd] + 0
          if (k == 0) {
              if (v != 0) { fin("debut"); next }
              p0[nd] = pq; if (pq < 1) fin("hors_paquet")
          } else if (k < 4) {
              if (v != k || pq != p0[nd]) { fin("v" k); etape[nd] = 0; next }
              if (k == 1) s1[nd] = sg
              else if (sg != s1[nd]) fin("segment" k)
          } else if (k == 4) {
              if (v != 1 && v != 2 && v != 4 && v != 8) { fin("lien"); etape[nd] = 0; next }
              if (pq != p0[nd]) fin("paquet_l")
              if (sg != s1[nd]) fin("segment_l")
              tl[nd] = t
          } else {
              if (v != 0) { fin("zero"); etape[nd] = 0; next }
              if (pq == p0[nd]) fin("zero_meme_paquet")
              if (t - tl[nd] < 10) fin("attente1")
              if (su < 0 || su - t < 10) fin("attente2")
              n++; etape[nd] = 0; next
          }
          etape[nd] = k + 1 }
        END { for (k in etape) if (etape[k] != 0 && nb++ < 6) bad = bad " incomplet:" k
              if (nb > 6) bad = bad " (" nb " erreurs)"
              print n + 0, bad }' "$1"
}
t_pa_sequence_c0() {
    r1=$(seq_c0 "$T/p1"); r2=$(seq_c0 "$T/p2.apres2")
    n1=${r1%% *}; n2=${r2%% *}
    if [ "$r1" = "$n1 " ] && [ "$r2" = "$n2 " ] && [ "$n1" -ge 1 ] && [ "$n2" -ge 1 ]
    then ok "t_pa_sequence_c0 ($n1 + $n2 sequences)"
    else ko "t_pa_sequence_c0 (premier : $r1 ; second : $r2)"; grep '^c0 ' "$T/p2.apres2" | head -24; fi
}
t_pa_sequence_c0

# Routeurs perimes fabriques a partir de l'etat d'un premier appel /pa
# (meme numerotation qu'un premier appel) : tous les noeuds en attente,
# sauf le logique 5 (noeud pspy 8 au premier appel ; ses liens : 0 -> 9:2,
# 1 -> 16:3, 2 -> 17:0, 3 -> 3:1), routeur perime avec l'id 3 (marque 0).
# perime BL T2 FICHIER : lien de boot BL, dernier chemin tag[2] = T2.
perime5() {
    awk -v bl="$1" -v t2="$2" '$1 == 5 && $2 == 2 { print 5, 2, 3, bl, 0, t2, 0, 0; next }
         $1 ~ /^[0-9]+$/ { print $1, 0, -1, -1 }' "$T/p1" > "$3"
}
# Aucune ligne reset de l'etat ne porte un id de la session courante
# (marque des routeurs finaux) avec un tpid autre que 255.
nos_resets() {
    awk '$2 == 2 && NF >= 8 && $3 >= 256 { s = int($3 / 256) }
         $1 == "reset" { r[NR] = $3 }
         END { for (k in r) if (r[k] >= 0 && int(r[k] / 256) == s \
                                && r[k] % 256 != 255) print r[k] }' "$1"
}

# Revue n. 2 : le noeud 5 a l'id 3, comme le noeud pspy 3 de la session,
# mais une autre marque. Son lien de boot est mis a 0 : le noeud pspy 3
# (son ancien parent) le sonde par son lien 3, qui n'est pas son lien de
# boot, et le perime repond "3, lien 3". Sans le controle de la marque, ce
# serait "noeud 3, lien 3" (le lien 3 du noeud 3 est T32 a ce moment) : le
# noeud 3 serait relie a lui-meme (3:3 et 3:1 dans les lignes /i de ses
# sondes). Attendu : perime ("..." apres les premieres sondes), remis a
# zero, puis T32.
t_pa_perime_meme_numero() {
    perime5 0 1 "$T/pm"
    PSPY_FAKE=dsc=$D,etat=$T/pm "$B" -r -pa -i -x < /dev/null \
        > "$T/pm.out" 2> "$T/pm.err"; rc=$?
    sansl "$T/pm.out" > "$T/pm.sans"
    if [ "$rc" = 0 ] && [ "$(lignes "$T/pm.out")" = 37 ] \
       && cmp -s "$T/pm.sans" "$T/doom1.tp" && grep -qx 'reset 5 3' "$T/pm" \
       && grep -qx '# reset Parsytec : noeud 3 lien 1' "$T/pm.err" \
       && grep -qx '# lien 1 du noeud 3 : T32' "$T/pm.err" \
       && grep -q '^#  3 T.*\[ *T32 *\.\.\. *1:2 *T32 \]$' "$T/pm.out" \
       && ! grep -q '^#  3 T.* 3:[0-3] ' "$T/pm.out"
    then ok t_pa_perime_meme_numero
    else ko "t_pa_perime_meme_numero (code $rc)"; diff "$T/doom1.tp" "$T/pm.sans"
         grep '^# \(reset\|lien\|lettre\)' "$T/pm.err" | head -20; fi
}
t_pa_perime_meme_numero

# Le meme perime, sonde par son ancien parent sur son lien de boot (3) :
# il sert de relais vers son lien 1 (tag[2]) et le reseau est retrouve.
t_pa_perime_relais() {
    perime5 3 1 "$T/pr"
    PSPY_FAKE=dsc=$D,etat=$T/pr "$B" -r -pa -x < /dev/null \
        > "$T/pr.out" 2> "$T/pr.err"; rc=$?
    sansl "$T/pr.out" > "$T/pr.sans"
    if [ "$rc" = 0 ] && [ "$(lignes "$T/pr.out")" = 37 ] \
       && cmp -s "$T/pr.sans" "$T/doom1.tp" && grep -qx 'reset 5 3' "$T/pr"
    then ok t_pa_perime_relais
    else ko "t_pa_perime_relais (code $rc)"; diff "$T/doom1.tp" "$T/pr.sans"; cat "$T/pr.err"; fi
}
t_pa_perime_relais

# Relais vers un de nos noeuds. Le logique 4 (noeud pspy 3) n'a pas de
# registre 0xC0 : il ne peut pas remettre a zero son voisin perime, le
# logique 5 (lien de boot 0, tag[2] = 3 : vers le lien 1 du noeud 3).
# Le noeud pspy 8 (logique 9) sonde le perime par son lien de boot : le
# relais lui rend "noeud 3 (bonne marque), lien 1". Le controle de
# coherence echoue (le noeud 3 a vu un perime sur son lien 1) : le lien 2
# du noeud 8 n'est ni relie au noeud 3 ni remis a zero (ce peut etre le
# noeud 3, et on ne remet jamais un de nos noeuds a zero). Le perime est
# remis a zero par un autre voisin, puis demarre ; aucun de nos noeuds
# n'est remis a zero et aucun n'est perdu.
t_pa_relais_notre_noeud() {
    perime5 0 3 "$T/rn"
    PSPY_FAKE=dsc=$D,etat=$T/rn,sansreg=4 "$B" -r -pa -i -x < /dev/null \
        > "$T/rn.out" 2> "$T/rn.err"; rc=$?
    l8=$(tplignes "$T/rn.out" | awk '$1 == 8 { print $8 }')
    l3=$(tplignes "$T/rn.out" | awk '$1 == 3 { print $7 }')
    bad=$(nos_resets "$T/rn")
    if [ "$rc" = 0 ] && [ "$(lignes "$T/rn.out")" = 37 ] \
       && [ "$l8" = ... ] && [ "$l3" = ... ] && [ "$(lettre "$T/rn.out" 3)" = i ] \
       && grep -qx '# lien 1 du noeud 3 : perime' "$T/rn.err" \
       && ! grep -q '^# reset Parsytec : noeud 8 lien 2$' "$T/rn.err" \
       && grep -qx 'reset 5 3' "$T/rn" && [ -z "$bad" ]
    then ok t_pa_relais_notre_noeud
    else ko "t_pa_relais_notre_noeud (code $rc, lien 2 du 8 '$l8', lien 1 du 3 '$l3', resets : $bad)"
         tplignes "$T/rn.out"; grep '^# \(reset\|lien\|lettre\|temoin\)' "$T/rn.err" | head -40; fi
}
t_pa_relais_notre_noeud

# Lien vraiment vide (coupe) : un seul essai de reset, puis ...
NV_VIDE=3   # processeur 1 = noeud pspy 3 (releve au premier passage)
t_pa_lien_vide() {
    PSPY_FAKE=dsc=$P,coupe=1:3 "$B" -r -pa -i -x < /dev/null \
        > "$T/lv.out" 2> "$T/lv.err"; rc=$?
    nr=$(grep -c "^# reset Parsytec : noeud $NV_VIDE lien 3\$" "$T/lv.err")
    # aucun lien remis a zero deux fois, sauf celui du temoin (2 fois au plus)
    dbl=$(awk '/^# temoin : / { t[$5 " " $7] = 1 }
               /^# reset Parsytec : / { n[$6 " " $8]++ }
               END { for (k in n) if (n[k] > 2 || (n[k] == 2 && !(k in t))) print k }' "$T/lv.err")
    if [ "$rc" = 0 ] && [ "$(lignes "$T/lv.out")" = 5 ] && [ "$nr" = 1 ] \
       && [ -z "$dbl" ] && grep -q "^# lien 3 du noeud $NV_VIDE : \.\.\.\$" "$T/lv.err"
    then ok t_pa_lien_vide
    else ko "t_pa_lien_vide (code $rc, $nr resets)"; cat "$T/lv.out" "$T/lv.err"; fi
}
t_pa_lien_vide

t_pa_lettre_petit() {
    PSPY_FAKE=dsc=$P "$B" -r -pa -x < /dev/null > "$T/lp.out" 2> "$T/lp.err"; rc=$?
    nm=$(tplignes "$T/lp.out" | grep -c '\] -$')
    if [ "$rc" = 0 ] && [ "$(lignes "$T/lp.out")" = 5 ] \
       && [ "$(lettre "$T/lp.out" 0)" = - ] && [ "$nm" -ge 2 ] \
       && ! grep -q '\] i$' "$T/lp.out"
    then ok "t_pa_lettre_petit ($nm -)"
    else ko "t_pa_lettre_petit (code $rc)"; cat "$T/lp.out" "$T/lp.err"; fi
}
t_pa_lettre_petit

# Noeud INMOS (registre sans effet) : lettre i, son temoin est ensuite
# demarre normalement, aucun noeud perdu.
t_pa_lettre_sansreg() {
    PSPY_FAKE=dsc=$P,sansreg=0 "$B" -r -pa -x < /dev/null \
        > "$T/sr.out" 2> "$T/sr.err"; rc=$?
    sansl "$T/sr.out" > "$T/sr.sans"
    sansl "$T/lp.out" > "$T/lp.sans"
    if [ "$rc" = 0 ] && [ "$(lignes "$T/sr.out")" = 5 ] \
       && [ "$(lettre "$T/sr.out" 1)" = i ] && cmp -s "$T/sr.sans" "$T/lp.sans"
    then ok t_pa_lettre_sansreg
    else ko "t_pa_lettre_sansreg (code $rc)"; cat "$T/sr.out" "$T/sr.err"; fi
}
t_pa_lettre_sansreg

# Avec un modele (-f), compare() remplace la fin de ligne : la lettre est
# remise apres la comparaison.
t_pa_modele() {
    PSPY_FAKE=dsc=$D,etat=$T/pmod "$B" -r -pa -f "$T/pa1.out" < /dev/null \
        > "$T/pmod.out" 2> "$T/pmod.err"; rc=$?
    nl=$(tplignes "$T/pmod.out" | grep -c ' [pi-]$')
    if [ "$rc" = 0 ] && [ "$(lignes "$T/pmod.out")" = 37 ] && [ "$nl" = 37 ] \
       && grep -q CHANGES "$T/pmod.out"
    then ok t_pa_modele
    else ko "t_pa_modele (code $rc, $nl lettres)"; cat "$T/pmod.out" "$T/pmod.err"; fi
}
t_pa_modele

# Sans /pa, aucune lettre.
t_sans_pa_sans_lettre() {
    if ! tplignes "$T/doom1.out" | grep -q '\] [pi-]$'
    then ok t_sans_pa_sans_lettre
    else ko t_sans_pa_sans_lettre; fi
}
t_sans_pa_sans_lettre

# Vitesse du lien de boot : deux decimales, jeton de 5 caracteres au plus.
t_vitesse_format() {
    nm=$(tplignes "$T/doom1.out" | grep -c ' 1\.80M')
    rac=$(tplignes "$T/doom1.out" | awk '$1 == 0 { print $3 }')
    long=$(tplignes "$T/doom1.out" | awk '{ print length($3) }' | sort -n | tail -1)
    if [ "$rac" = 1.74M ] && [ "$nm" = 36 ] && [ "$long" -le 5 ]
    then ok "t_vitesse_format ($nm x 1.80M, racine $rac)"
    else ko "t_vitesse_format (racine '$rac', $nm x 1.80M, long $long)"; cat "$T/doom1.out"; fi
}
t_vitesse_format

# Sortie pour test_lex.c (PSPY_SORTIE) : lignes #, lettres /pa, une ligne
# en k. Le fichier est range a cote du binaire ; le Makefile le passe a
# test_pspy.
t_lex_sortie_pspy() {
    S=$(dirname "$B")/sortie_pspy.txt
    PSPY_FAKE=dsc=$DOOM,etat=$T/e_lex \
        "$B" -r -pa -x < /dev/null > "$T/lex.out" 2> "$T/lex.err"; rc=$?
    { echo "# ligne de commentaire pspy"
      sed '5s/ 1\.80M/ 292k/' "$T/lex.out"
      echo "# fin"; } > "$S"
    if [ "$rc" = 0 ] && [ "$(lignes "$S")" = 37 ] && grep -q ' 292k' "$S" \
       && grep -q '\] p$' "$S" && grep -q '\] -$' "$S"
    then ok t_lex_sortie_pspy
    else ko "t_lex_sortie_pspy (code $rc)"; cat "$T/lex.out" "$T/lex.err"; fi
}
t_lex_sortie_pspy

# ---- Comparaison avec un .dsc (/d, /u, /e) ----
# 38 PROCESSOR dont 2 hotes = 36 processeurs ; 71 LINK dont 2 vers un hote
# = 69 liaisons + l'arete USER1 = 70.
t_d_doom() {
    PSPY_FAKE=dsc=$D,etat=$T/d1 "$B" -r -d $D -x < /dev/null \
        > "$T/d1.out" 2> "$T/d1.err"; rc=$?
    if [ "$rc" = 0 ] \
       && grep -qx '# dsc : 36/36 processeurs, 70/70 liaisons conformes' "$T/d1.out" \
       && grep -q '^# dsc non verifie : entree utilisateur 2' "$T/d1.out" \
       && [ "$(lignes "$T/d1.out")" = 37 ] \
       && [ "$(tail -1 "$T/d1.out" | cut -c1-5)" = '# dsc' ] \
       && ! grep -q '^# dsc \(manque\|en trop\|autre\|absent\)' "$T/d1.out"
    then ok t_d_doom
    else ko "t_d_doom (code $rc)"; tail -8 "$T/d1.out"; cat "$T/d1.err"; fi
}
t_d_doom

# Le DOOM3X10 actuel des exemples (cablage 9-0 du 2026-12-20), avec /pa.
t_d_doom_actuel() {
    E=$N/exemples/doom3x10.dsc
    PSPY_FAKE=dsc=$E "$B" -r -pa -d $E -x < /dev/null \
        > "$T/da2.out" 2> "$T/da2.err"; rc=$?
    if [ "$rc" = 0 ] \
       && grep -qx '# dsc : 36/36 processeurs, 70/70 liaisons conformes' "$T/da2.out" \
       && [ "$(lignes "$T/da2.out")" = 37 ] \
       && ! grep -q '^# dsc \(manque\|en trop\|autre\|absent\)' "$T/da2.out"
    then ok t_d_doom_actuel
    else ko "t_d_doom_actuel (code $rc)"; tail -8 "$T/da2.out"; cat "$T/da2.err"; fi
}
t_d_doom_actuel

# Chaine par les ponts entre NCU (ncmcfg -x -p 88-95) : 8 liaisons pair - impair, + l'hote.
t_d_pont8() {
    E=$N/exemples/pont8.dsc
    PSPY_FAKE=dsc=$E,x "$B" -r -d $E -e -x < /dev/null \
        > "$T/p8.out" 2> "$T/p8.err"; rc=$?
    if [ "$rc" = 0 ] \
       && grep -qx '# dsc : 9/9 processeurs, 9/9 liaisons conformes' "$T/p8.out"
    then ok t_d_pont8
    else ko "t_d_pont8 (code $rc)"; tail -8 "$T/p8.out"; cat "$T/p8.err"; fi
}
t_d_pont8

# avec /pa, les lettres ne genent pas la comparaison
t_d_doom_pa() {
    PSPY_FAKE=dsc=$D,etat=$T/d1p "$B" -r -pa -d $D -x < /dev/null \
        > "$T/d1p.out" 2> "$T/d1p.err"; rc=$?
    if [ "$rc" = 0 ] \
       && grep -qx '# dsc : 36/36 processeurs, 70/70 liaisons conformes' "$T/d1p.out"
    then ok t_d_doom_pa
    else ko "t_d_doom_pa (code $rc)"; tail -8 "$T/d1p.out"; cat "$T/d1p.err"; fi
}
t_d_doom_pa

# /e : liens du fichier gardes tels quels (pas de renumerotation)
t_d_exact() {
    PSPY_FAKE=dsc=$P "$B" -r -d $P -e -x < /dev/null > "$T/de.out" 2> "$T/de.err"; rc=$?
    if [ "$rc" = 0 ] \
       && grep -qx '# dsc : 4/4 processeurs, 6/6 liaisons conformes' "$T/de.out"
    then ok t_d_exact
    else ko "t_d_exact (code $rc)"; cat "$T/de.out" "$T/de.err"; fi
}
t_d_exact

# liaison physique 3 du processeur 17 coupee dans le faux MC2
t_d_coupe() {
    PSPY_FAKE=dsc=$D,coupe=17:3,etat=$T/d2 "$B" -r -d $D -x < /dev/null \
        > "$T/d2.out" 2> "$T/d2.err"; rc=$?
    if [ "$rc" = 1 ] && grep -q '^# dsc manque : .*17 L3' "$T/d2.out"
    then ok t_d_coupe
    else ko "t_d_coupe (code $rc)"; tail -8 "$T/d2.out"; cat "$T/d2.err"; fi
}
t_d_coupe

# Entree utilisateur absente du fichier (hote2.dsc n'a que 10002, /u 1 par
# defaut), puis fichier illisible : message, code 1, exploration affichee.
t_d_entree_absente() {
    PSPY_FAKE=dsc=$P "$B" -r -d tests/data/hote2.dsc -x < /dev/null \
        > "$T/da.out" 2> "$T/da.err"; rc=$?
    PSPY_FAKE=dsc=$P "$B" -r -d tests/data/inexistant.dsc -x < /dev/null \
        > "$T/db.out" 2> "$T/db.err"; rc2=$?
    PSPY_FAKE=dsc=$P "$B" -r -d tests/data/hote2.dsc -u 2 -x < /dev/null \
        > "$T/dc.out" 2> "$T/dc.err"; rc3=$?
    if [ "$rc" = 1 ] && grep -q '^# dsc : entree utilisateur 1 absente' "$T/da.out" \
       && [ "$(lignes "$T/da.out")" = 5 ] \
       && [ "$rc2" = 1 ] && grep -q '^# dsc : ' "$T/db.out" \
       && [ "$(lignes "$T/db.out")" = 5 ] \
       && [ "$rc3" = 0 ] && ! grep -q 'absente' "$T/dc.out"
    then ok t_d_entree_absente
    else ko "t_d_entree_absente (codes $rc $rc2 $rc3)"; cat "$T/da.out" "$T/db.out" "$T/dc.out"; fi
}
t_d_entree_absente

# La sortie de t_d_doom relue par lex() (test C t_d_lex, 37 transputers).
t_d_lex() {
    S=$(dirname "$B")/sortie_d.txt
    cp "$T/d1.out" "$S"
    if [ "$(lignes "$S")" = 37 ] && grep -q '^# dsc : 36/36' "$S"
    then ok t_d_lex
    else ko t_d_lex; fi
}
t_d_lex

# ---- /t : test d'une plage d'adresses (noeud 4 = 1100 dans petit.dsc) ----
t_t_bon() {
    PSPY_FAKE=dsc=$P,mem=1100:90000000:2000,etat=$T/t1 "$B" -r -pa -x \
        -t 4 90000000 2000 -j "$T/t1.j" < /dev/null > "$T/t1.out" 2> "$T/t1.err"; rc=$?
    PSPY_FAKE=dsc=$P,mem=1100:90000000:2000 "$B" -r -x -t 4 '#90000000' 0x2000 \
        < /dev/null > "$T/t1b.out" 2> "$T/t1b.err"; rc2=$?
    if [ "$rc" = 0 ] && [ "$(lignes "$T/t1.out")" = 5 ] \
       && grep -q '^# memoire : noeud 4, 90000000 a 90001FFC (8 Ko)' "$T/t1.out" \
       && grep -q '^# memoire : bon (2048 mots, 2 passes)' "$T/t1.out" \
       && grep -q '^# memoire : noeud 4 arrete' "$T/t1.out" \
       && grep -q '^# memoire : bon' "$T/t1.j" \
       && grep -q '^1100 0 ' "$T/t1" \
       && [ "$rc2" = 0 ] && grep -q '^# memoire : bon' "$T/t1b.out"
    then ok t_t_bon
    else ko "t_t_bon (codes $rc $rc2)"; cat "$T/t1.out" "$T/t1.err" "$T/t1b.out"; fi
}
t_t_bon

t_t_defauts() {
    PSPY_FAKE=dsc=$P,mem=1100:90000000:2000:1000 "$B" -r -pa -x -t 4 90000000 2000 \
        < /dev/null > "$T/t2.out" 2> "$T/t2.err"; rc=$?
    PSPY_FAKE=dsc=$P,mem=1100:90000000:2000,colle=1100:00000100 "$B" -r -pa -x \
        -t 4 90000000 2000 < /dev/null > "$T/t3.out" 2> "$T/t3.err"; rc2=$?
    PSPY_FAKE=dsc=$P,bloque=1100:90000000:1000 "$B" -r -pa -x -t 4 90000000 2000 \
        < /dev/null > "$T/t4.out" 2> "$T/t4.err"; rc3=$?
    if [ "$rc" = 1 ] && grep -q 'valeur ecrite en 90001000, repliement' "$T/t2.out" \
       && grep -q '^# memoire : 2048 lectures fausses sur 4096' "$T/t2.out" \
       && grep -q '^# memoire : dont 2048 repliements' "$T/t2.out" \
       && [ "$(grep -c '^# memoire faux' "$T/t2.out")" = 16 ] \
       && [ "$rc2" = 1 ] && grep -q 'bits faux 00000100$' "$T/t3.out" \
       && ! grep -q 'repliement' "$T/t3.out" \
       && [ "$rc3" = 1 ] && grep -q '^# memoire : pas de reponse a la lecture de 90000000' "$T/t4.out" \
       && [ "$(lignes "$T/t4.out")" = 5 ]
    then ok t_t_defauts
    else ko "t_t_defauts (codes $rc $rc2 $rc3)"; cat "$T/t2.out" "$T/t3.out" "$T/t4.out"; fi
}
t_t_defauts

t_t_refus() {
    PSPY_FAKE=dsc=$P "$B" -r -x -t 0 90000000 100 < /dev/null > "$T/r1.out" 2>&1; rc=$?
    PSPY_FAKE=dsc=$P "$B" -r -x -t 9 90000000 100 < /dev/null > "$T/r2.out" 2>&1; rc2=$?
    PSPY_FAKE=dsc=$P "$B" -r -x -t 4 000000C0 4 < /dev/null > "$T/r3.out" 2>&1; rc3=$?
    PSPY_FAKE=dsc=$P "$B" -r -x -t 4 90000000 < /dev/null > "$T/r4.out" 2>&1; rc4=$?
    if [ "$rc" = 1 ] && grep -q '^# memoire : noeud 0 : racine' "$T/r1.out" \
       && [ "$rc2" = 1 ] && grep -q '^# memoire : noeud 9 absent' "$T/r2.out" \
       && [ "$rc3" = 1 ] && grep -q 'option T : plage avant 80000074' "$T/r3.out" \
       && [ "$(lignes "$T/r3.out")" = 0 ] \
       && [ "$rc4" = 1 ] && grep -q 'option T : noeud, adresse et taille' "$T/r4.out"
    then ok t_t_refus
    else ko "t_t_refus (codes $rc $rc2 $rc3 $rc4)"; cat "$T/r1.out" "$T/r2.out" "$T/r3.out" "$T/r4.out"; fi
}
t_t_refus

# Noeud loin de la racine (plusieurs routeurs) : processeur 9 de DOOM3X10.
t_t_doom() {
    PSPY_FAKE=dsc=$D "$B" -r -pa -x -d "$D" < /dev/null > "$T/t5a.out" 2> /dev/null
    n=$(sed -n 's/^# dsc : noeud pspy \([0-9]*\) = processeur 9$/\1/p' "$T/t5a.out")
    PSPY_FAKE=dsc=$D,mem=9:90000000:1000 "$B" -r -pa -x -t "$n" 90000000 1000 \
        < /dev/null > "$T/t5.out" 2> "$T/t5.err"; rc=$?
    if [ -n "$n" ] && [ "$rc" = 0 ] && grep -q '^# memoire : bon (1024 mots' "$T/t5.out" \
       && [ "$(lignes "$T/t5.out")" = 37 ]
    then ok "t_t_doom (noeud $n)"
    else ko "t_t_doom (noeud $n, code $rc)"; cat "$T/t5.out" "$T/t5.err"; fi
}
t_t_doom

# Executables DOS (OpenWatcom) : construits par la cible dos.
t_dos_exe() {
    W=${WATCOM:-$HOME/opt/openwatcom}
    if [ ! -x "$W/binl64/wcl" ]; then echo "saute : OpenWatcom absent (t_dos_exe)"; return; fi
    D=$(dirname "$0")/../../../build/pspy
    ok_=1
    for e in pspy.exe mtest.exe; do
        [ -f "$D/$e" ] && grep -q 'Andy Rabagliati' "$D/$e" || ok_=0
    done
    if [ "$ok_" = 1 ]; then ok t_dos_exe; else ko "t_dos_exe ($D/pspy.exe, mtest.exe)"; fi
}
t_dos_exe

[ "$fails" = 0 ] || { echo "$fails echec(s)"; exit 1; }
