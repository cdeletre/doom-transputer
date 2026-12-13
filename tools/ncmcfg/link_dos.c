/* Couche lien DOS : C012 d'une carte hote B004/B008 par scrutation.
 * Licence MIT (voir LICENSE). Compilee seulement par OpenWatcom (__DOS__).
 *
 * Registres (notes 18.9, guide IMS B008 tableau 7 p. 30 ; B004 deduit
 * identique, guide B008 2.5.1 p. 17) :
 *   base+0 donnee recue, base+1 donnee a emettre,
 *   base+2 etat reception (bit 0 = octet present),
 *   base+3 etat emission (bit 0 = pret).
 * Init : 0 dans base+2 et base+3 = interruptions coupees (initC012,
 * annexe C p. 32-33). Jamais de reset ni d'analyse (base+0x10/0x11). */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <conio.h>
#include "ncmlink.h"
#include "link_dos.h"

static unsigned g_base;

/* millisecondes ecoulees depuis *t0 (clock() : pas de 55 ms sous DOS).
 * Si clock() recule (minuit), le compte repart de zero. */
static long elapsed_ms(clock_t *t0)
{
    clock_t now = clock();
    if (now < *t0) { *t0 = now; return 0; }
    return (long)(((double)(now - *t0) * 1000.0) / CLOCKS_PER_SEC);
}

/* Delai d'emission : le NCM lit toujours ; 5 s suffisent (choix). */
#define DOS_OUT_MS 5000L

static int dos_out(ncm_link *l, const unsigned char *b, int n)
{
    int i;
    clock_t t0;
    (void)l;
    for (i = 0; i < n; i++) {
        t0 = clock();
        while ((inp(g_base + 3) & 1) == 0)
            if (elapsed_ms(&t0) > DOS_OUT_MS) return -1;
        outp(g_base + 1, b[i]);
    }
    return 0;
}

static int dos_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    int i;
    clock_t t0;
    (void)l;
    for (i = 0; i < n; i++) {
        t0 = clock();
        while ((inp(g_base + 2) & 1) == 0)
            if (elapsed_ms(&t0) > timeout_ms) return -2;
        b[i] = (unsigned char)(inp(g_base) & 0xFF);
    }
    return 0;
}

int link_dos_init(ncm_link *l, unsigned base)
{
    g_base = base;
    /* Bus ISA sans carte : lecture a 0xFF, et le bit 0 a 1 ferait croire a
     * des octets sans fin. Les bits 1-7 des etats ne sont pas documentes
     * (deduit : a 0 sur une vraie carte). */
    if (inp(base + 2) == 0xFF && inp(base + 3) == 0xFF) {
        fprintf(stderr, "ncmcfg : aucune carte a l'adresse 0x%X "
                "(mauvaise adresse -b ?)\n", base);
        return -1;
    }
    outp(base + 2, 0);
    outp(base + 3, 0);
    l->out = dos_out;
    l->in = dos_in;
    l->priv = NULL;
    return 0;
}
