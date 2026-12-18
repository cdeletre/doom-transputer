/* Tests de parsytec.c : marque de session, programme temoin, liens a
 * remettre a zero.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_main.h"
#include "../linkio.h"
#include "../inmos.h"
#include "../checklib.h"
#include "../cklib.h"
#include "../parsytec.h"

void t_pa_id(void)
{
    unsigned id = pa_id(0x5A, 7);
    CHECK(id == 0x5A07);
    CHECK(pa_id_session(id) == 0x5A);
    CHECK(pa_id_tpid(id) == 7);
    CHECK(pa_id(1, PA_TEMOIN) == 0x01FF);
    CHECK(pa_id_session(pa_id(255, 254)) == 255);
    CHECK(pa_id_tpid(pa_id(255, 254)) == 254);
    CHECK(pa_id_session(3) == 0);       /* numero d'ispy sans marque */
    CHECK(pa_id_tpid(3) == 3);
    /* reponse d'un routeur : octets poids faible, poids fort ; session
     * >= 128 sans passer par un int signe (16 bits sous DOS) */
    CHECK(pa_id_octets(0x05, 0xC8) == 0xC805U);
    CHECK(pa_id_session(pa_id_octets(0x05, 0xC8)) == 200);
    CHECK(pa_id_tpid(pa_id_octets(0x05, 0xC8)) == 5);
    CHECK(pa_id_octets(0xFF, 0xFF) == 0xFFFFU);
    CHECK(pa_id_session(pa_id_octets(0xFF, 0xFF)) == 255);
    CHECK(pa_id_octets(0x07, 0x00) == 7U);
}

void t_pa_temoin_code(void)
{
    static const unsigned char attendu[33] = {
        0x20, 0x21, 0xB0, 0xD1, 0x24, 0xF2, 0x21, 0xF8, 0x24, 0xF2, 0x21,
        0xFC, 0xF0, 0xD2, 0x14, 0x72, 0x21, 0x48, 0xF7, 0x25, 0x2A, 0x2F,
        0x4F, 0xDA, 0x1A, 0x72, 0x60, 0x5C, 0x43, 0xFB, 0x21, 0x2F, 0xFF };
    static const unsigned char s1[4] = { 0x20, 0x21, 0x2F, 0x4F };
    unsigned char buf[40];
    memset(buf, 0xEE, sizeof buf);
    CHECK(pa_temoin_code(0x5A, buf) == 33);
    CHECK(memcmp(buf, attendu, 33) == 0);
    CHECK(buf[33] == 0xEE);
    CHECK(pa_temoin_code(0x01, buf) == 33);
    CHECK(memcmp(buf + 19, s1, 4) == 0);
    CHECK(memcmp(buf, attendu, 19) == 0);
    CHECK(memcmp(buf + 23, attendu + 23, 10) == 0);
}

void t_pa_session(void)
{
    int s = pa_session_new();
    CHECK(s >= 1 && s <= 255);
}

void t_pa_must_reset(void)
{
    int l;
    CHECK(pa_must_reset(TXXX));
    CHECK(pa_must_reset(PERIME));
    CHECK(pa_must_reset(T32));      /* regle revisee : relais */
    CHECK(pa_must_reset(T16));
    CHECK(!pa_must_reset(C4));
    CHECK(!pa_must_reset(HALF));
    CHECK(!pa_must_reset(HOST_TAG));
    CHECK(!pa_must_reset(UNKNOWN));
    for (l = 0; l < 4; l++) CHECK(!pa_must_reset(l));
}

/* pa_reset_links refuse la racine sans rien ecrire (faux MC2 par le lien). */
void t_pa_reset_racine(void)
{
    struct tpstats r;
    LINK l;
    FILE *fp;
    char ligne[100], dern[100] = "";
    memset(&r, 0, sizeof r);
    r.routelen = 0;
    remove("build/t_pr.etat");
    setenv("PSPY_FAKE", "dsc=tests/data/petit.dsc,etat=build/t_pr.etat", 1);
    l = OpenLink("");
    CHECK(l >= 0);
    if (l < 0) return;
    CHECK(pa_reset_links(l, &r, 0xF) == -1);
    CHECK(TestError(l) == 1);           /* pas d'erreur, comme link_b004.c */
    CHECK(CloseLink(l) == SUCCEEDED);
    fp = fopen("build/t_pr.etat", "r");
    CHECK(fp != NULL);
    if (!fp) return;
    while (fgets(ligne, sizeof ligne, fp)) strcpy(dern, ligne);
    fclose(fp);
    CHECK(strcmp(dern, "racinec0 0\n") == 0);
}

/* Paquet de reset du lien l (un seul envoi iserver) : le routeur parent le
 * passe par segments de 32 octets (pass.packet de check32.occ, mode brut).
 * Les poke a 0xC0 sont 0, 1, 2, 3, 1<<l ; ceux qui ecrivent une valeur
 * non nulle se terminent dans le meme segment, pour qu'aucune valeur
 * intermediaire ne reste dans le registre pendant que le routeur attend
 * la suite du paquet ; les autres poke visent la RAM interne. */
void t_pa_reset_paquet(void)
{
    unsigned char b[PA_PAQUET_MAX];
    int l, n, k, nc0, seg;
    for (l = 0; l < 4; l++) {
        unsigned long attendu[5];
        attendu[0] = 0; attendu[1] = 1; attendu[2] = 2; attendu[3] = 3;
        attendu[4] = 1UL << l;
        memset(b, 0xEE, sizeof b);
        n = pa_reset_paquet(l, b);
        CHECK(n > 0 && n <= PA_PAQUET_MAX && n % 9 == 0);
        CHECK(n <= 64);                 /* deux segments au plus */
        nc0 = 0; seg = -1;
        for (k = 0; k + 9 <= n; k += 9) {
            unsigned long a = 0, v = 0;
            int j;
            CHECK(b[k] == 0);           /* poke */
            for (j = 3; j >= 0; j--) {
                a = (a << 8) | b[k + 1 + j];
                v = (v << 8) | b[k + 5 + j];
            }
            if (a == PA_REG) {
                CHECK(nc0 < 5 && v == attendu[nc0]);
                if (v != 0) {
                    if (seg < 0) seg = (k + 8) / 32;
                    CHECK((k + 8) / 32 == seg);
                }
                nc0++;
            } else {
                CHECK(nc0 == 0);        /* bourrage avant la sequence */
                CHECK(a >= 0x80000070UL && a < 0x80001000UL);
            }
        }
        CHECK(nc0 == 5);
    }
}
