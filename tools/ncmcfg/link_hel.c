/* Couche lien Helios : un lien du transputer passe en mode dumb, puis
 * LinkIn/LinkOut. Licence MIT (voir LICENSE). Compilee sous Helios (__TRAN).
 *
 * Methode : Helios Application Guide p. 70-72, listing 13 (notes 18.7).
 * Prototypes verifies dans <link.h> et <config.h> d'Helios :
 *   word LinkData(word link, LinkInfo *info);
 *   word Configure(LinkConf newconf);   LinkConf = Flags, Mode, State, Id
 *   word LinkIn(word size, word link, void *buf, word timeout);
 *   word LinkOut(word size, word link, void *buf, word timeout);
 * Le delai est en microsecondes (OneSec = 1000000 dans <helios.h>).
 * Valeur de retour : 0 = reussite, sinon erreur (deduit du listing 13).
 * A la fin, le lien reste en mode dumb : il est relie a ConfigIn. */
#include <stdio.h>
#include <helios.h>
#include <link.h>
#include <config.h>
#include "ncmlink.h"
#include "link_hel.h"

static word g_link;

/* Delai d'emission (choix, comme la version DOS). */
#define HEL_OUT_US (5L * 1000000L)

/* ms -> us, borne pour rester dans un word 32 bits */
static word us_of_ms(long ms)
{
    if (ms > 2000000L) ms = 2000000L;
    return (word)(ms * 1000L);
}

static int hel_out(ncm_link *l, const unsigned char *b, int n)
{
    (void)l;
    if (n <= 0) return 0;
    if (LinkOut((word)n, g_link, (void *)b, (word)HEL_OUT_US) != 0)
        return -1;
    return 0;
}

static int hel_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    (void)l;
    if (n <= 0) return 0;
    /* Helios ne distingue pas clairement delai et erreur : on retient
     * le delai, cas normal d'un NCM muet. */
    if (LinkIn((word)n, g_link, (void *)b, us_of_ms(timeout_ms)) != 0)
        return -2;
    return 0;
}

int link_hel_init(ncm_link *l, int linkno)
{
    LinkInfo info;
    LinkConf conf;

    if (linkno < 0 || linkno > 3) {
        fprintf(stderr, "ncmcfg : lien %d hors de 0..3\n", linkno);
        return -1;
    }
    g_link = (word)linkno;
    if (LinkData(g_link, &info) != 0) {
        fprintf(stderr, "ncmcfg : LinkData(%d) refuse\n", linkno);
        return -1;
    }
    if (info.State == Link_State_Running) {
        fprintf(stderr, "ncmcfg : le lien %d porte le reseau Helios, refus\n",
                linkno);
        return -1;
    }
    if (info.Mode != Link_Mode_Dumb) {
        conf.Flags = info.Flags;
        conf.Mode = Link_Mode_Dumb;
        conf.State = Link_State_Dumb;
        conf.Id = info.Id;
        if (Configure(conf) != 0) {
            fprintf(stderr, "ncmcfg : passage du lien %d en mode dumb refuse\n",
                    linkno);
            return -1;
        }
    }
    l->out = hel_out;
    l->in = hel_in;
    l->priv = NULL;
    return 0;
}
