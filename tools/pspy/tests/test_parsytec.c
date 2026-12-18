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
    CHECK(CloseLink(l) == SUCCEEDED);
    fp = fopen("build/t_pr.etat", "r");
    CHECK(fp != NULL);
    if (!fp) return;
    while (fgets(ligne, sizeof ligne, fp)) strcpy(dern, ligne);
    fclose(fp);
    CHECK(strcmp(dern, "racinec0 0\n") == 0);
}
