/* Couche lien du faux MC2, pour pspy_sim et mtest_sim sous Linux.
 * Memes codes de retour que b004link.dos : ReadLink et WriteLink rendent le
 * nombre d'octets passes (0 si le delai est ecoule), ER_LINK_BAD pour un
 * mauvais lien, ER_LINK_CANT pour Count < 1 ou un deuxieme OpenLink.
 * Les delais sont en dixiemes de seconde (timeafter() de b004link.dos) :
 * une lecture ou une ecriture incomplete fait avancer l'horloge virtuelle
 * du faux de ce delai.
 * Le faux est cree par OpenLink depuis la variable PSPY_FAKE (options de
 * fake_new) et libere par CloseLink, ou a la sortie du programme (son etat
 * est alors ecrit meme apres AbortExit).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include "inmos.h"
#include "linkio.h"
#include "cklib.h"
#include "fakemc2.h"

#define LIEN_ACTIF 1

static fake_mc2 *faux = NULL;
static int sortie_prevue = 0;

static void libere_faux(void)
{
    if (faux) { fake_free(faux); faux = NULL; }
}

void link_wait_ms(long ms)
{
    if (faux) fake_wait_ms(faux, ms);
}

LINK OpenLink(char *Name)
{
    const char *o = getenv("PSPY_FAKE");
    char err[200];
    (void)Name;
    if (faux) return ER_LINK_CANT;
    if (!o || !*o) {
        fprintf(stderr, "# faux MC2 : variable PSPY_FAKE absente\n");
        return ER_NO_LINK;
    }
    faux = fake_new(o, err, (int)sizeof err);
    if (!faux) {
        fprintf(stderr, "# faux MC2 : %s\n", err);
        return ER_LINK_SYNTAX;
    }
    if (!sortie_prevue) { atexit(libere_faux); sortie_prevue = 1; }
    return LIEN_ACTIF;
}

int CloseLink(LINK LinkId)
{
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    libere_faux();
    return SUCCEEDED;
}

int ReadLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{
    int n;
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    if (Count < 1) return ER_LINK_CANT;
    n = fake_host_read(faux, Buffer, (int)Count);
    if ((unsigned int)n < Count) fake_wait_ms(faux, 100L * Timeout);
    return n;
}

int WriteLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{
    int n;
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    if (Count < 1) return ER_LINK_CANT;
    n = fake_host_write(faux, Buffer, (int)Count);
    if ((unsigned int)n < Count) fake_wait_ms(faux, 100L * Timeout);
    return n;
}

/* B004ResetLink et B004AnalyseLink : 4 et 5 waitfor(1) */
int ResetLink(LINK LinkId)
{
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    fake_reset_root(faux);
    fake_wait_ms(faux, 400);
    return SUCCEEDED;
}

int AnalyseLink(LINK LinkId)
{
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    fake_analyse_root(faux);
    fake_wait_ms(faux, 500);
    return SUCCEEDED;
}

/* Le faux ne signale jamais d'erreur : 1 (pas d'erreur), comme
 * link_b004.c et b004link.dos. */
int TestError(LINK LinkId)
{
    if (!faux || LinkId != LIEN_ACTIF) return ER_LINK_BAD;
    return 1;
}
