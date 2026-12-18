/* link_b004.c sous Linux, avec un C012 et une horloge simules : clock()
 * a pas de 55 ms comme sous DOS, chaque lecture de port coute 2 us.
 * - debit : quand le C012 n'est pas pret pendant quelques tours avant
 *   chaque octet, ReadLink et WriteLink ne consultent presque jamais
 *   clock() (sous DOS, un appel peut couter un int 21h) ;
 * - delai : C012 jamais pret, le delai demande est tenu (au moins).
 * Programme a part : link_b004.c definit OpenLink etc., comme link_fake.c.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#define clock test_clock
#include <time.h>
#include <stdio.h>
#include "test_main.h"
#include "../link_b004.c"

int t_checks = 0;
int t_fails = 0;

static long t_us;               /* temps simule, microsecondes */
static long appels;             /* appels a clock() */
static int pret_tous;           /* etat pret un tour sur pret_tous, 0 : jamais */
static long tours;

clock_t test_clock(void)
{
    appels++;
    return (clock_t)(((t_us / 55000L) * 55000L) / 1000L
                     * ((long)CLOCKS_PER_SEC / 1000L));
}

int port_init(void) { return 0; }

unsigned port_in(unsigned addr)
{
    t_us += 2;
    if (addr == c012_base + C012_ISR_OFFSET || addr == c012_base + C012_OSR_OFFSET) {
        tours++;
        return pret_tous > 0 && tours % pret_tous == 0;
    }
    return 0x5A;
}

void port_out(unsigned addr, unsigned val) { (void)addr; (void)val; t_us += 2; }

static void depart(int p)
{
    t_us = 12345; appels = 0; tours = 0; pret_tous = p;
}

int main(void)
{
    static unsigned char b[1000];
    LINK l = OpenLink("");
    long t0;
    CHECK(l >= 0);
    /* debit : pret un tour sur 5 */
    depart(5);
    CHECK(WriteLink(l, b, sizeof b, 10) == (int)sizeof b);
    CHECK(appels < 10);
    depart(5);
    CHECK(ReadLink(l, b, sizeof b, 10) == (int)sizeof b);
    CHECK(appels < 10);
    CHECK(b[0] == 0x5A && b[999] == 0x5A);
    /* delai garanti : jamais pret, Timeout 1 = 100 ms */
    depart(0); t0 = t_us;
    CHECK(WriteLink(l, b, 5, 1) == 0);
    CHECK(t_us - t0 >= 100000L);
    CHECK(t_us - t0 <= 100000L + 2L * 55000L + 10000L);
    depart(0); t0 = t_us;
    CHECK(ReadLink(l, b, 5, 1) == 0);
    CHECK(t_us - t0 >= 100000L);
    CHECK(t_us - t0 <= 100000L + 2L * 55000L + 10000L);
    CHECK(CloseLink(l) == SUCCEEDED);
    printf("test_b004 : %d verifications, %d echec(s)\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}
