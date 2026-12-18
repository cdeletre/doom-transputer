/* Tests du faux MC2 (niveau boot).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../fakemc2.h"

#define DOOM "dsc=../ncmcfg/exemples/doom3x10.dsc"
#define PETIT "dsc=tests/data/petit.dsc"

static void ecrit_etat(const char *nom, const char *texte)
{
    FILE *f = fopen(nom, "w");
    if (f) { fputs(texte, f); fclose(f); }
}

static void poke(fake_mc2 *f, int logical, int link, unsigned a, unsigned v)
{
    unsigned char b[9];
    int i;
    b[0] = 0;
    for (i = 0; i < 4; i++) {
        b[1 + i] = (unsigned char)(a >> (8 * i));
        b[5 + i] = (unsigned char)(v >> (8 * i));
    }
    fake_node_write(f, logical, link, b, 9);
}

void t_fake_charge_doom3x10(void)
{
    char err[200];
    fake_mc2 *f = fake_new(DOOM, err, sizeof err);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 0) == FAKE_ATTENTE);
    CHECK(fake_state(f, 1400) == FAKE_ATTENTE);
    CHECK(fake_state(f, 10000) == -1);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    fake_free(f);
    CHECK(fake_new("dsc=inexistant.dsc", err, sizeof err) == NULL);
    CHECK(err[0] != 0);
}

void t_fake_peek_poke_racine(void)
{
    static const unsigned char w[] = {
        0, 0, 0, 0, 0x80, 0x78, 0x56, 0x34, 0x12,
        1, 0, 0, 0, 0x80 };
    static const unsigned char code[] = { 2, 0x11, 0x22 };
    unsigned char r[8];
    fake_mc2 *f = fake_new(DOOM, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_host_write(f, w, (int)sizeof w) == (int)sizeof w);
    CHECK(fake_host_read(f, r, 8) == 4);
    CHECK(r[0] == 0x78 && r[1] == 0x56 && r[2] == 0x34 && r[3] == 0x12);
    CHECK(fake_host_read(f, r, 8) == 0);
    /* code de 2 octets : la racine sort de l'attente */
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    fake_host_write(f, code, 3);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_AUTRE);
    fake_free(f);
}

void t_fake_reset_sous_systeme(void)
{
    static const unsigned char p1[] = { 0, 0,0,0,0, 1,0,0,0 };
    static const unsigned char p0[] = { 0, 0,0,0,0, 0,0,0,0 };
    fake_mc2 *f;
    ecrit_etat("build/t_ss.etat", "1100 3 5 0\n");
    f = fake_new(DOOM ",etat=build/t_ss.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 1100) == FAKE_AUTRE);
    fake_host_write(f, p0, 9);
    fake_host_write(f, p1, 9);
    CHECK(fake_state(f, 1100) == FAKE_AUTRE);   /* pas encore */
    fake_host_write(f, p0, 9);
    CHECK(fake_state(f, 1100) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 1100) == 1);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 0) == 0);
    fake_free(f);
}

void t_fake_reg_c0_h3(void)
{
    char err[200];
    fake_mc2 *f;
    unsigned v;
    ecrit_etat("build/t_c0.etat", "1 3 7 0\n");
    /* le noeud 0 (qui recoit les poke) est en attente, 1 tourne */
    f = fake_new(PETIT ",etat=build/t_c0.etat", err, sizeof err);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 1) == FAKE_AUTRE);
    /* sequence 0,1,2,3 seule : rien */
    for (v = 0; v < 4; v++) poke(f, 0, 0, 0xC0, v);
    fake_wait_ms(f, 50);
    CHECK(fake_state(f, 1) == FAKE_AUTRE);
    CHECK(fake_reset_count(f, 1) == 0);
    /* le lien 2 de 0 mene a 1 ; le 0 arrive trop tot : rien */
    poke(f, 0, 0, 0xC0, 4);
    fake_wait_ms(f, 9);
    poke(f, 0, 0, 0xC0, 0);
    CHECK(fake_state(f, 1) == FAKE_AUTRE);
    CHECK(fake_reset_count(f, 1) == 0);
    /* sequence complete */
    for (v = 0; v < 4; v++) poke(f, 0, 0, 0xC0, v);
    poke(f, 0, 0, 0xC0, 4);
    fake_wait_ms(f, 10);
    poke(f, 0, 0, 0xC0, 0);
    CHECK(fake_state(f, 1) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 1) == 1);
    CHECK(fake_id(f, 1) == -1);
    CHECK(fake_reset_count(f, 2) == 0);
    fake_free(f);
    /* liens 0 et 1 : le noeud 2 (en attente) recoit les poke ; son lien 0
     * mene a 1, son lien 1 a 0. La sequence 0,1,2,3 passe par 1 et 2
     * sans rien remettre a zero (H3). */
    ecrit_etat("build/t_c0.etat", "0 3 4 0\n1 3 7 0\n");
    f = fake_new(PETIT ",etat=build/t_c0.etat", err, sizeof err);
    CHECK(f != NULL);
    if (!f) return;
    for (v = 0; v < 4; v++) poke(f, 2, 2, 0xC0, v);
    poke(f, 2, 2, 0xC0, 1);
    fake_wait_ms(f, 10);
    poke(f, 2, 2, 0xC0, 0);
    CHECK(fake_state(f, 1) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 1) == 1);
    CHECK(fake_state(f, 0) == FAKE_AUTRE);
    CHECK(fake_reset_count(f, 0) == 0);
    for (v = 0; v < 4; v++) poke(f, 2, 2, 0xC0, v);
    poke(f, 2, 2, 0xC0, 2);
    fake_wait_ms(f, 10);
    poke(f, 2, 2, 0xC0, 0);
    CHECK(fake_state(f, 0) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 0) == 1);
    CHECK(fake_reset_count(f, 1) == 1);
    fake_free(f);
}

void t_fake_racine_c0(void)
{
    fake_mc2 *f = fake_new(DOOM, NULL, 0);
    unsigned char p[9] = { 0, 0xC0, 0, 0, 0, 1, 0, 0, 0 };
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_root_c0_writes(f) == 0);
    fake_host_write(f, p, 9);
    CHECK(fake_root_c0_writes(f) == 1);
    CHECK(fake_state(f, 1100) == FAKE_ATTENTE);
    fake_free(f);
}

void t_fake_etat_persiste(void)
{
    char ligne[100], dern[100] = "";
    int i, trouve = 0;
    FILE *fp;
    fake_mc2 *f;
    ecrit_etat("build/t_pe.etat", "0 3 4 1\n1 2 9 0\n");
    f = fake_new(PETIT ",etat=build/t_pe.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 0) == FAKE_AUTRE);
    CHECK(fake_id(f, 0) == 4);
    CHECK(fake_state(f, 1) == FAKE_ROUTEUR);
    CHECK(fake_id(f, 1) == 9);
    CHECK(fake_state(f, 2) == FAKE_ATTENTE);
    fake_free(f);
    /* relecture du fichier ecrit par fake_free : memes etats */
    f = fake_new(PETIT ",etat=build/t_pe.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 0) == FAKE_AUTRE && fake_id(f, 0) == 4);
    CHECK(fake_state(f, 1) == FAKE_ROUTEUR && fake_id(f, 1) == 9);
    CHECK(fake_state(f, 2) == FAKE_ATTENTE);
    fake_free(f);
    /* reset du noeud 1 (sans routeur) par le noeud 0 en attente */
    ecrit_etat("build/t_pe.etat", "0 0 -1 -1\n1 3 -1 0\n");
    f = fake_new(PETIT ",etat=build/t_pe.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    for (i = 0; i < 4; i++) poke(f, 0, 0, 0xC0, (unsigned)i);
    poke(f, 0, 0, 0xC0, 4);
    fake_wait_ms(f, 10);
    poke(f, 0, 0, 0xC0, 0);
    CHECK(fake_reset_count(f, 1) == 1);
    fake_free(f);
    fp = fopen("build/t_pe.etat", "r");
    CHECK(fp != NULL);
    if (!fp) return;
    while (fgets(ligne, sizeof ligne, fp)) {
        if (strncmp(ligne, "reset 1 -1\n", 11) == 0) trouve = 1;
        strcpy(dern, ligne);
    }
    fclose(fp);
    CHECK(trouve);
    CHECK(strcmp(dern, "racinec0 0\n") == 0);
    /* relecture : memes etats, lignes reset/racinec0 ignorees */
    f = fake_new(PETIT ",etat=build/t_pe.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 1) == FAKE_ATTENTE);
    CHECK(fake_state(f, 0) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 1) == 0);
    fake_free(f);
}
