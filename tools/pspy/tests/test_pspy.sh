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
    PSPY_FAKE=dsc=$N/exemples/doom3x10.dsc,etat=$T/e2 \
        "$B" -r -x < /dev/null > "$T/doom1.out" 2> "$T/doom1.err"; rc=$?
    n=$(lignes "$T/doom1.out")
    if [ "$rc" = 0 ] && [ "$n" = 37 ]; then ok t_doom_premier
    else ko "t_doom_premier (code $rc, $n lignes)"; cat "$T/doom1.out" "$T/doom1.err"; fi
}
t_doom_premier

# Symptome de Duncan : au deuxieme appel sans /pa, les routeurs perimes
# repondent aux sondes avec leurs anciens numeros.
t_doom_second_sans_pa() {
    PSPY_FAKE=dsc=$N/exemples/doom3x10.dsc,etat=$T/e2 \
        "$B" -r -x < /dev/null > "$T/doom2.out" 2> "$T/doom2.err"; rc=$?
    n=$(lignes "$T/doom2.out")
    n1=$(lignes "$T/doom1.out")
    if [ "$n1" = 37 ] && [ "$n" -ge 1 ] && { [ "$n" -lt 37 ] ||
         { [ "$rc" != 0 ] && grep -q 'Check link connections' "$T/doom2.err"; }; }
    then ok "t_doom_second_sans_pa (code $rc, $n lignes)"
    else ko "t_doom_second_sans_pa (code $rc, $n lignes)"; cat "$T/doom2.out" "$T/doom2.err"; fi
}
t_doom_second_sans_pa

[ "$fails" = 0 ] || { echo "$fails echec(s)"; exit 1; }
