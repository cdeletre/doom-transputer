/* Couche lien B004 sous DOS : C012 en ports d'E/S, par scrutation.
 * Meme comportement que b004link.dos d'ispy 3.23 : nom vide = 0x150, sinon
 * "#hex" ou "hex" ; registres base+0 entree, +1 sortie, +2 etat d'entree,
 * +3 etat de sortie, +0x10 reset et erreur (lecture, bit 0), +0x11 analyse ;
 * delais en dixiemes de seconde ; memes codes de retour (linkio.h).
 * ResetLink suit doReset de link_c012_relay (analyse 0, reset 1, reset 0,
 * 100 ms entre chaque).
 * Sous DOS clock() ne change que toutes les 55 ms : toute attente est
 * arrondie par exces, plus un pas d'horloge, pour valoir au moins la duree
 * demandee.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <time.h>
#include "inmos.h"
#include "linkio.h"
#include "cklib.h"
#include "parsytec.h"
#include "port.h"

#define C012_DEFAULT_BASE 0x150
#define C012_IDR_OFFSET   0
#define C012_ODR_OFFSET   1
#define C012_ISR_OFFSET   2
#define C012_OSR_OFFSET   3
#define C012_RESET_OFFSET 0x10
#define C012_ERROR_OFFSET 0x10
#define C012_ANALYSE_OFFSET 0x11

static int ActiveLink = NULL_LINK;
static unsigned c012_base;

/* nombre de pas de clock() qui valent au moins ms millisecondes */
static long ticks_for(long ms)
{
    return (ms * (long)CLOCKS_PER_SEC + 999L) / 1000L + 1L;
}

typedef struct { clock_t t0; long ticks; } delai;

static void delai_start(delai *d, long ms)
{
    d->t0 = clock();
    d->ticks = ticks_for(ms);
}

/* 1 si le delai est ecoule ; si clock() recule (minuit), on repart de zero */
static int delai_fini(delai *d)
{
    clock_t now = clock();
    if (now < d->t0) { d->t0 = now; return 0; }
    return (long)(now - d->t0) >= d->ticks;
}

void link_wait_ms(long ms)
{
    delai d;
    delai_start(&d, ms);
    while (!delai_fini(&d))
        ;
}

LINK OpenLink(char *Name)
{
    unsigned b;
    if (ActiveLink != NULL_LINK)
        return ER_LINK_CANT;
    if (Name == NULL || *Name == '\0')
        b = C012_DEFAULT_BASE;
    else if (sscanf(Name, "#%x", &b) != 1 && sscanf(Name, "%x", &b) != 1)
        return ER_LINK_BAD;
    if (port_init() != 0)
        return ER_NO_LINK;
    c012_base = b;
    ActiveLink = 1;
    return ActiveLink;
}

int CloseLink(LINK LinkId)
{
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    ActiveLink = NULL_LINK;
    return SUCCEEDED;
}

int ReadLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{
    int n = 0;
    delai d;
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    if (Count < 1)
        return ER_LINK_CANT;
    delai_start(&d, 100L * Timeout);
    while (Count) {
        if (port_in(c012_base + C012_ISR_OFFSET) & 1) {
            *Buffer++ = (unsigned char)(port_in(c012_base + C012_IDR_OFFSET) & 0xff);
            Count--;
            n++;
        } else if (delai_fini(&d))
            return n;
    }
    return n;
}

int WriteLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{
    int n = 0;
    delai d;
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    if (Count < 1)
        return ER_LINK_CANT;
    delai_start(&d, 100L * Timeout);
    while (Count) {
        if (port_in(c012_base + C012_OSR_OFFSET) & 1) {
            port_out(c012_base + C012_ODR_OFFSET, *Buffer++);
            Count--;
            n++;
        } else if (delai_fini(&d))
            return n;
    }
    return n;
}

int ResetLink(LINK LinkId)
{
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    port_out(c012_base + C012_ANALYSE_OFFSET, 0);
    link_wait_ms(100L);
    port_out(c012_base + C012_RESET_OFFSET, 1);
    link_wait_ms(100L);
    port_out(c012_base + C012_RESET_OFFSET, 0);
    link_wait_ms(100L);
    return SUCCEEDED;
}

int AnalyseLink(LINK LinkId)
{
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    port_out(c012_base + C012_ANALYSE_OFFSET, 0);
    link_wait_ms(100L);
    port_out(c012_base + C012_ANALYSE_OFFSET, 1);
    link_wait_ms(100L);
    port_out(c012_base + C012_RESET_OFFSET, 1);
    link_wait_ms(100L);
    port_out(c012_base + C012_RESET_OFFSET, 0);
    link_wait_ms(100L);
    port_out(c012_base + C012_ANALYSE_OFFSET, 0);
    link_wait_ms(100L);
    return SUCCEEDED;
}

/* 1 si pas d'erreur (bit 0 a 0), 0 sinon : comme b004link.dos */
int TestError(LINK LinkId)
{
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    return (port_in(c012_base + C012_ERROR_OFFSET) & 1) ? 0 : 1;
}
