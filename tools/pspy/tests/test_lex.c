/* Relecture par lex() (celui de mtest) d'une sortie de pspy : lignes #,
 * vitesses en k, lettres de fin de ligne du mode /pa. Le fichier est
 * prepare par test_pspy.sh (variable PSPY_SORTIE).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include "test_main.h"
#include "../linkio.h"
#include "../inmos.h"
#include "../checklib.h"
#include "../cklib.h"

void t_lex_sortie_pspy(void)
{
    const char *nom = getenv("PSPY_SORTIE");
    FILE *f;
    struct tpstats *root = NULL, *p;
    char pipe[256], link[256], banner[256];
    int n;

    CHECK(nom != NULL);
    if (nom == NULL) return;
    f = fopen(nom, "r");
    CHECK(f != NULL);
    if (f == NULL) return;
    n = lexquiet(f, &root, pipe, link, banner);
    fclose(f);
    CHECK(n == 37);
    p = find(root, 0);
    CHECK(p != NULL);
    if (p != NULL)
        CHECK(p->linkspeed > 1.74e6 - 1e4 && p->linkspeed < 1.74e6 + 1e4);
    p = find(root, 1);
    CHECK(p != NULL);
    if (p != NULL)
        CHECK(p->linkspeed > 1.80e6 - 1e4 && p->linkspeed < 1.80e6 + 1e4);
}
