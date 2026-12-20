/* Tests de dsccmp() sur des arbres tpstats construits a la main pour
 * tests/data/petit.dsc (racine B004 : lien 2 -> noeud 0 L0).
 * Noeuds pspy : 1 = processeur 0, 2 = processeur 1, 3 = processeur 2,
 * 4 = processeur 1100.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_main.h"
#include "../linkio.h"
#include "../inmos.h"
#include "../checklib.h"
#include "../cklib.h"
#include "../dsccmp.h"

#define NT 5

static struct tpstats T[NT];

static void relie(int a, int la, int b, int lb)
{
    T[a].links[la] = &T[b]; T[a].linkno[la] = lb;
    T[b].links[lb] = &T[a]; T[b].linkno[lb] = la;
}

/* arbre complet de petit.dsc ; coupe : liaisons a ne pas faire (bits) */
#define SANS_1_3  1     /* 2 L3 - 4 L1 (processeurs 1 L3 - 1100 L1) */
#define SANS_2_2  2     /* 3 L2 - 4 L0 (processeurs 2 L2 - 1100 L0) */
#define AUTRE_1_3 4     /* 2 L3 - 4 L3 au lieu de 4 L1 */
static void arbre(int var)
{
    int i;
    memset(T, 0, sizeof T);
    for (i = 0; i < NT; i++) {
        int l;
        T[i].tpid = i;
        T[i].next = i + 1 < NT ? &T[i + 1] : NULL;
        T[i].parent = i ? &T[0] : NULL;
        for (l = 0; l < 4; l++) { T[i].links[l] = NULL; T[i].linkno[l] = -1; }
    }
    T[1].bootlink = 0;
    relie(0, 2, 1, 0);      /* racine - processeur 0 */
    T[0].linkno[0] = 0; T[0].links[0] = NULL;
    relie(1, 2, 2, 0);      /* 0 L2 - 1 L0 */
    relie(1, 1, 3, 1);      /* 0 L1 - 2 L1 */
    relie(2, 2, 3, 0);      /* 1 L2 - 2 L0 */
    if (var & AUTRE_1_3) relie(2, 3, 4, 3);
    else if (!(var & SANS_1_3)) relie(2, 3, 4, 1);
    if (!(var & SANS_2_2)) relie(3, 2, 4, 0);
}

static dsc_net net;
static route_edge edges[DSC_MAXLINK];

static int charge(const char *nom)
{
    FILE *f = fopen(nom, "r");
    char err[200];
    int r;
    CHECK(f != NULL);
    if (f == NULL) return -1;
    r = dsc_read(f, &net, err, sizeof err);
    fclose(f);
    CHECK(r == 0);
    if (r != 0) return -1;
    r = route_assign(&net, 1, DSC_MAXLINK, edges, err, sizeof err);
    CHECK(r == 0);
    return r;
}

/* lance dsccmp, rend le code ; sortie dans buf */
static int lance(char *buf, int len)
{
    FILE *o = tmpfile();
    int r, n;
    CHECK(o != NULL);
    r = dsccmp(&T[0], &net, edges, 1, o);
    rewind(o);
    n = (int)fread(buf, 1, len - 1, o);
    buf[n] = '\0';
    fclose(o);
    return r;
}

void t_dc_conforme(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(0);
    r = lance(b, sizeof b);
    CHECK(r == 0);
    CHECK(strstr(b, "# dsc : 4/4 processeurs, 6/6 liaisons conformes\n") != NULL);
    CHECK(strstr(b, "# dsc : noeud pspy 1 = processeur 0\n") != NULL);
    CHECK(strstr(b, "# dsc : noeud pspy 4 = processeur 1100\n") != NULL);
    CHECK(strstr(b, "manque") == NULL);
}

void t_dc_manque(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(SANS_1_3);
    r = lance(b, sizeof b);
    CHECK(r == 1);
    CHECK(strstr(b, "# dsc manque : 1 L3 - 1100 L1\n") != NULL);
    CHECK(strstr(b, "absent") == NULL);
    CHECK(strstr(b, "4/4 processeurs, 5/6 liaisons conformes") != NULL);
}

void t_dc_absent(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(SANS_1_3 | SANS_2_2);
    r = lance(b, sizeof b);
    CHECK(r == 3);
    CHECK(strstr(b, "# dsc absent : processeur 1100\n") != NULL);
    CHECK(strstr(b, "# dsc manque : 1 L3 - 1100 L1\n") != NULL);
    CHECK(strstr(b, "# dsc manque : 2 L2 - 1100 L0\n") != NULL);
    CHECK(strstr(b, "3/4 processeurs, 4/6 liaisons conformes") != NULL);
}

void t_dc_autre_lien(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(AUTRE_1_3);
    r = lance(b, sizeof b);
    CHECK(r == 1);
    CHECK(strstr(b, "# dsc autre lien : 1 L3 - 1100 L3 (prevu L1)\n") != NULL);
    CHECK(strstr(b, "en trop") == NULL);
    CHECK(strstr(b, "manque") == NULL);
}

/* liaison trouvee mais absente du plan */
void t_dc_en_trop(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(0);
    relie(1, 3, 4, 2);      /* 0 L3 - 1100 L2 : pas dans le plan */
    r = lance(b, sizeof b);
    CHECK(r == 1);
    CHECK(strstr(b, "# dsc en trop : 0 L3 - 1100 L2\n") != NULL);
}

/* le lien de boot du premier noeud n'est pas celui du plan */
void t_dc_boot_autre(void)
{
    char b[4000];
    int r;
    if (charge("tests/data/petit.dsc")) return;
    arbre(0);
    T[1].bootlink = 1;
    T[0].linkno[2] = 1;
    r = lance(b, sizeof b);
    CHECK(r == 1);
    CHECK(strstr(b, "# dsc autre lien : hote - 0 L1 (prevu L0)\n") != NULL);
}

/* un noeud trouve qui n'est apparie a aucun processeur du plan est nomme
 * "pspy N" dans "en trop", pour ne pas le confondre avec un numero du
 * .dsc */
void t_dc_en_trop_inconnu(void)
{
    static struct tpstats X;
    char b[4000];
    int r, l;
    if (charge("tests/data/petit.dsc")) return;
    arbre(0);
    memset(&X, 0, sizeof X);
    for (l = 0; l < 4; l++) { X.links[l] = NULL; X.linkno[l] = -1; }
    X.tpid = 5;
    X.parent = &T[0];
    X.bootlink = 0;
    T[NT - 1].next = &X;
    T[4].links[2] = &X; T[4].linkno[2] = 0;     /* 1100 L2 - pspy 5 L0 */
    X.links[0] = &T[4]; X.linkno[0] = 2;
    r = lance(b, sizeof b);
    CHECK(r != 0);
    CHECK(strstr(b, "# dsc en trop : 1100 L2 - pspy 5 L0\n") != NULL);
}
