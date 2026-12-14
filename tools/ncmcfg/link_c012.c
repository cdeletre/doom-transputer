/* Couche lien C012 d'une carte hote B004/B008, par scrutation. Commune a
 * DOS et Windows : les acces aux ports passent par port_in/port_out
 * (port_dos.c, port_win.c). Licence MIT (voir LICENSE).
 *
 * Registres (notes 18.9, guide IMS B008 tableau 7 p. 30 ; B004 deduit
 * identique, guide B008 2.5.1 p. 17) :
 *   base+0 donnee recue, base+1 donnee a emettre,
 *   base+2 etat reception (bit 0 = octet present),
 *   base+3 etat emission (bit 0 = pret).
 * Init : 0 dans base+2 et base+3 = interruptions coupees (initC012,
 * annexe C p. 32-33).
 * Sans -l : jamais de reset ni d'analyse (base+0x10/0x11) ; l'adaptateur
 * doit etre relie directement a ConfigIn.
 * Avec -l n : ConfigIn est sur le lien n du transputer de la carte (B004
 * cablee pour "boot_ncm -l 3"). link_c012_relay reinitialise ce transputer
 * (doReset, annexe C p. 33 ; le C012 de la B008 est reinitialise avec lui,
 * schema p. 49) et lui charge par le lien 0 le relais de relay.c. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "ncmlink.h"
#include "port.h"
#include "link_c012.h"
#include "relay.h"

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
        while ((port_in(g_base + 3) & 1) == 0)
            if (elapsed_ms(&t0) > DOS_OUT_MS) return -1;
        port_out(g_base + 1, b[i]);
    }
    return 0;
}

static int dos_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    int i;
    clock_t t0;
    (void)l;
    for (i = 0; i < n; i++) {
        long to = timeout_ms;
        if (timeout_ms <= 0) {
            /* lecture non bloquante : un seul test avant le premier octet,
             * ensuite 100 ms par octet (la suite d'un mot arrive vite) */
            if (i == 0) {
                if ((port_in(g_base + 2) & 1) == 0) return -2;
            } else
                to = 100L;
        }
        t0 = clock();
        while ((port_in(g_base + 2) & 1) == 0)
            if (elapsed_ms(&t0) > to) return -2;
        b[i] = (unsigned char)(port_in(g_base) & 0xFF);
    }
    return 0;
}

/* attente active d'au moins ms millisecondes */
static void wait_ms(long ms)
{
    clock_t t0 = clock();
    while (elapsed_ms(&t0) < ms)
        ;
}

int link_c012_relay(unsigned base, int link)
{
    unsigned char pkt[RELAY_MAX];
    int n, i, k;
    clock_t t0;
    n = relay_boot(link, pkt, (int)sizeof pkt);
    if (n < 0) {
        fprintf(stderr, "ncmcfg : lien %d invalide pour le relais (1..3)\n", link);
        return -1;
    }
    /* doReset (annexe C) : analyse a 0, reset a 1, puis a 0 ; les boucles
     * de l'annexe deviennent des attentes de 100 ms (pas de clock() 55 ms) */
    port_out(base + 0x11, 0);
    wait_ms(100L);
    port_out(base + 0x10, 1);
    wait_ms(100L);
    port_out(base + 0x10, 0);
    wait_ms(100L);
    port_out(base + 2, 0);
    port_out(base + 3, 0);
    for (k = 0; k < 16 && (port_in(base + 2) & 1); k++)   /* octets perimes */
        (void)port_in(base);
    for (i = 0; i < n; i++) {
        t0 = clock();
        while ((port_in(base + 3) & 1) == 0)
            if (elapsed_ms(&t0) > 2000L) {
                fprintf(stderr, "ncmcfg : le transputer de la carte n'accepte pas "
                        "le relais (octet %d sur %d) ; cavalier Link de la B004 ?\n",
                        i, n);
                return -1;
            }
        port_out(base + 1, pkt[i]);
    }
    return 0;
}

int link_c012_init(ncm_link *l, unsigned base)
{
    if (port_init() != 0) return -1;
    g_base = base;
    /* Bus ISA sans carte : lecture a 0xFF, et le bit 0 a 1 ferait croire a
     * des octets sans fin. Les bits 1-7 des etats ne sont pas documentes
     * (deduit : a 0 sur une vraie carte). */
    if (port_in(base + 2) == 0xFF && port_in(base + 3) == 0xFF) {
        fprintf(stderr, "ncmcfg : aucune carte a l'adresse 0x%X "
                "(mauvaise adresse -b ?)\n", base);
        return -1;
    }
    port_out(base + 2, 0);
    port_out(base + 3, 0);
    l->out = dos_out;
    l->in = dos_in;
    l->priv = NULL;
    return 0;
}
