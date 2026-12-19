/* Tests de plage.c (pspy /t : test d'une plage d'adresses).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../linkio.h"
#include "../inmos.h"
#include "../checklib.h"
#include "../cklib.h"
#include "../plage.h"

void t_pt_args(void)
{
    unsigned long a = 0, t = 0;
    char err[120];
    CHECK(pt_args("90000000", "200000", &a, &t, err) == 0);
    CHECK(a == 0x90000000UL && t == 0x200000UL);
    CHECK(pt_args("#90000000", "0x1000", &a, &t, err) == 0);
    CHECK(a == 0x90000000UL && t == 0x1000UL);
    CHECK(pt_args("$80001000", "$100", &a, &t, err) == 0);
    CHECK(a == 0x80001000UL && t == 0x100UL);
    CHECK(pt_args("FFFFFFFC", "4", &a, &t, err) == 0);      /* dernier mot */
    err[0] = 0;
    CHECK(pt_args("9000000G", "100", &a, &t, err) != 0 && err[0]);
    CHECK(pt_args("", "100", &a, &t, err) != 0);
    CHECK(pt_args("90000002", "100", &a, &t, err) != 0);    /* pas un mot */
    CHECK(pt_args("90000000", "102", &a, &t, err) != 0);
    CHECK(pt_args("90000000", "0", &a, &t, err) != 0);
    CHECK(pt_args("FFFFFFF0", "20", &a, &t, err) != 0);     /* depasse */
    CHECK(pt_args("100000000", "4", &a, &t, err) != 0);     /* 33 bits */
    /* registres (adresses positives) et en-tete de pspy : refuses */
    err[0] = 0;
    CHECK(pt_args("000000C0", "4", &a, &t, err) != 0);
    CHECK(strstr(err, "80000074") != NULL);
    CHECK(pt_args("80000000", "100", &a, &t, err) != 0);
    CHECK(pt_args("80000070", "4", &a, &t, err) != 0);
    CHECK(pt_args("80000074", "4", &a, &t, err) == 0);
}

void t_pt_motif(void)
{
    unsigned long a = 0x90000000UL;
    CHECK(pt_motif(a, 1) == (pt_motif(a, 0) ^ 0xFFFFFFFFUL));
    CHECK(pt_motif(a, 0) != pt_motif(a + 4, 0));
    CHECK(pt_motif(a, 0) <= 0xFFFFFFFFUL && pt_motif(a, 1) <= 0xFFFFFFFFUL);
    /* repliement : 90001010 lu en 90000010 ; pas un bit colle */
    CHECK(pt_repli(pt_motif(a + 0x1010, 0), a + 0x10, a, 0x2000, 0) == a + 0x1010);
    CHECK(pt_repli(pt_motif(a + 0x1010, 1), a + 0x10, a, 0x2000, 1) == a + 0x1010);
    CHECK(pt_repli(pt_motif(a + 0x1010, 0), a + 0x10, a, 0x1000, 0) == 0);
    {
        int b, bon = 1;
        unsigned long y;
        for (y = a; y < a + 0x2000; y += 4)
            for (b = 0; b < 32; b++)
                if (pt_repli(pt_motif(y, 0) ^ (1UL << b), y, a, 0x2000, 0) != 0)
                    bon = 0;
        CHECK(bon);
    }
}

void t_pt_paquets(void)
{
    static const unsigned char lire[] = {
        0, 0x70, 0, 0, 0x80, 0x0A, 0, 0x5A, 0xA5,   /* en-tete : 2 + 4 x 2 */
        1, 0x70, 0, 0, 0x80,                         /* peek en-tete */
        1, 0, 0, 0, 0x90,
        1, 4, 0, 0, 0x90 };
    unsigned char b[PT_PAQUET_MAX];
    unsigned long v[2];
    unsigned long m;
    int n = pt_paquet_lire(0x90000000UL, 2, b);
    CHECK(n == (int)sizeof lire && memcmp(b, lire, sizeof lire) == 0);
    CHECK(pt_paquet_lire(0x90000000UL, PT_LOT, b) <= PT_PAQUET_MAX);
    n = pt_paquet_ecrire(0x90000010UL, 1, 2, b);
    CHECK(n == 18 && b[0] == 0 && b[9] == 0);
    m = pt_motif(0x90000014UL, 1);
    CHECK(b[10] == 0x14 && b[13] == 0x90 && b[14] == (unsigned char)m
          && b[17] == (unsigned char)(m >> 24));
    CHECK(pt_paquet_ecrire(0x90000000UL, 0, PT_LOT_EC, b) <= PT_PAQUET_MAX);
    /* reponse : 5A A5 puis les mots, poids faible d'abord */
    {
        unsigned char r[10] = { 0x5A, 0xA5, 0x78, 0x56, 0x34, 0x12,
                                0xEF, 0xBE, 0xAD, 0xDE };
        CHECK(pt_reponse(r, 10, 2, v) == 0);
        CHECK(v[0] == 0x12345678UL && v[1] == 0xDEADBEEFUL);
        CHECK(pt_reponse(r, 6, 2, v) != 0);         /* longueur */
        r[0] = 0;
        CHECK(pt_reponse(r, 10, 2, v) != 0);        /* marque */
    }
}
