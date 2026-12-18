/* Couche lien B004 sous DOS : C012 en ports d'E/S, par scrutation.
 * Meme comportement que b004link.dos d'ispy 3.23 : nom vide = 0x150, sinon
 * "#hex" ou "hex" ; registres base+0 entree, +1 sortie, +2 etat d'entree,
 * +3 etat de sortie, +0x10 reset et erreur (lecture, bit 0), +0x11 analyse ;
 * delais en dixiemes de seconde ; memes codes de retour (linkio.h).
 * ResetLink suit doReset de link_c012_relay (analyse 0, reset 1, reset 0,
 * 100 ms entre chaque).
 * Sous DOS clock() ne change que toutes les 55 ms : delai.c attend d'abord
 * un changement de clock() puis la duree demandee, donc toute attente vaut
 * au moins la duree (jusqu'a ~55 ms de plus). Les delais de lecture et
 * d'ecriture ne partent qu'apres SCRUTE tours de suite sans octet pret, et
 * clock() (qui peut couter un int 21h) n'est lu qu'une fois par SCRUTE
 * tours : le debit PC -> C012 et la vitesse mesuree du lien de la racine
 * n'en souffrent pas, et le delai ne peut que s'allonger.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <time.h>
#include "inmos.h"
#include "linkio.h"
#include "cklib.h"
#include "parsytec.h"
#include "delai.h"
#include "port.h"

#define C012_DEFAULT_BASE 0x150
#define C012_IDR_OFFSET   0
#define C012_ODR_OFFSET   1
#define C012_ISR_OFFSET   2
#define C012_OSR_OFFSET   3
#define C012_RESET_OFFSET 0x10
#define C012_ERROR_OFFSET 0x10
#define C012_ANALYSE_OFFSET 0x11
#define SCRUTE 256              /* tours de scrutation par lecture de clock() */

static int ActiveLink = NULL_LINK;
static unsigned c012_base;

static void delai_depart(delai *d, long ms)
{
    delai_init(d, ms, (long)CLOCKS_PER_SEC);
    (void)delai_fini(d, (long)clock());
}

static int delai_ecoule(delai *d)
{
    return delai_fini(d, (long)clock());
}

void link_wait_ms(long ms)
{
    delai d;
    delai_depart(&d, ms);
    while (!delai_ecoule(&d))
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
    int parti = 0, tours = 0;
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    if (Count < 1)
        return ER_LINK_CANT;
    while (Count) {
        if (port_in(c012_base + C012_ISR_OFFSET) & 1) {
            *Buffer++ = (unsigned char)(port_in(c012_base + C012_IDR_OFFSET) & 0xff);
            Count--;
            n++;
            tours = 0;
        } else if (++tours < SCRUTE)
            ;                   /* scrutation sans lire l'horloge */
        else {
            tours = 0;
            if (!parti) {
                delai_depart(&d, 100L * Timeout);
                parti = 1;
            } else if (delai_ecoule(&d))
                return n;
        }
    }
    return n;
}

int WriteLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{
    int n = 0;
    delai d;
    int parti = 0, tours = 0;
    if (LinkId != ActiveLink)
        return ER_LINK_BAD;
    if (Count < 1)
        return ER_LINK_CANT;
    while (Count) {
        if (port_in(c012_base + C012_OSR_OFFSET) & 1) {
            port_out(c012_base + C012_ODR_OFFSET, *Buffer++);
            Count--;
            n++;
            tours = 0;
        } else if (++tours < SCRUTE)
            ;                   /* scrutation sans lire l'horloge */
        else {
            tours = 0;
            if (!parti) {
                delai_depart(&d, 100L * Timeout);
                parti = 1;
            } else if (delai_ecoule(&d))
                return n;
        }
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
