/* Relecture par lex() (celui de mtest) d'une sortie de pspy : lignes #,
 * vitesses en k, lettres de fin de ligne du mode /pa. Le fichier est
 * prepare par test_pspy.sh (variable PSPY_SORTIE).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    p = find(root, 2);  /* ligne 292k forcee par le script */
    CHECK(p != NULL);
    if (p != NULL)
        CHECK(p->linkspeed > 2.92e5 - 1e3 && p->linkspeed < 2.92e5 + 1e3);
}

void t_speedstr(void)
{
    char b[16];
    int i;
    float v[] = { 292e3f, 999999.f, 1.74e6f, 1.80e6f, 9.99e6f, 9.996e6f,
                  12.5e6f, 99.9e6f, 99.96e6f, 500e6f };
    const char *e[] = { " 292k", "1000k", "1.74M", "1.80M", "9.99M", "10.0M",
                        "12.5M", "99.9M", "99.9M", "99.9M" };
    for (i = 0; i < 10; i++) {
        speedstr(v[i], b);
        CHECK(strlen(b) <= 5);
        CHECK(strcmp(b, e[i]) == 0);
    }
}

/* Sortie de pspy /d (lignes "# dsc ..." a la fin) relue par lex() ;
 * fichier prepare par test_pspy.sh (variable PSPY_SORTIE_D). */
void t_d_lex(void)
{
    const char *nom = getenv("PSPY_SORTIE_D");
    FILE *f;
    struct tpstats *root = NULL;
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
}
