/* Tests du faux MC2 (niveau boot).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../fakemc2.h"

#define DOOM "dsc=tests/data/doom3x10-20261216.dsc"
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

/* Programme temoin de pspy (spec, "Programme temoin") : lit 24 octets
 * sur son lien de boot, repond FF, session, 00, puis attend un boot. */
static const unsigned char TEMOIN_5A[33] = {
    0x20, 0x21, 0xB0, 0xD1, 0x24, 0xF2, 0x21, 0xF8, 0x24, 0xF2, 0x21,
    0xFC, 0xF0, 0xD2, 0x14, 0x72, 0x21, 0x48, 0xF7, 0x25, 0x2A, 0x2F,
    0x4F, 0xDA, 0x1A, 0x72, 0x60, 0x5C, 0x43, 0xFB, 0x21, 0x2F, 0xFF };

void t_fake_temoin(void)
{
    unsigned char c[33], sonde[24], r[8];
    fake_mc2 *f;
    int k;
    for (k = 0; k < 24; k++) sonde[k] = (unsigned char)(0x40 + k);
    /* la racine recoit le temoin de l'hote (lien 0) */
    f = fake_new(PETIT, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_host_write(f, TEMOIN_5A, 33) == 33);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_TEMOIN);
    CHECK(fake_id(f, FAKE_RACINE) == 0x5AFF);
    CHECK(fake_host_write(f, sonde, 23) == 23);
    CHECK(fake_host_read(f, r, 8) == 0);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_TEMOIN);
    CHECK(fake_host_write(f, sonde + 23, 1) == 1);
    CHECK(fake_host_read(f, r, 8) == 3);
    CHECK(r[0] == 0xFF && r[1] == 0x5A && r[2] == 0x00);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    CHECK(fake_id(f, FAKE_RACINE) == -1);
    /* autre session (octets 19-20) : toujours le temoin */
    memcpy(c, TEMOIN_5A, 33);
    c[19] = 0x20; c[20] = 0x21;
    CHECK(fake_host_write(f, c, 33) == 33);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_TEMOIN);
    CHECK(fake_id(f, FAKE_RACINE) == 0x01FF);
    fake_host_write(f, sonde, 24);
    CHECK(fake_host_read(f, r, 8) == 3);
    CHECK(r[0] == 0xFF && r[1] == 0x01 && r[2] == 0x00);
    /* un autre octet change : code inconnu */
    memcpy(c, TEMOIN_5A, 33);
    c[24] ^= 1;
    fake_host_write(f, c, 33);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_AUTRE);
    fake_free(f);
    /* temoin sur le noeud 1 (lien 0 vers 0) : remis a zero par le
     * registre du noeud 0 (lien 2), comme un autre programme ; il ne lit
     * pas ses autres liens */
    f = fake_new(PETIT, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    fake_node_write(f, 1, 0, TEMOIN_5A, 33);
    CHECK(fake_state(f, 1) == FAKE_TEMOIN);
    fake_node_write(f, 1, 2, sonde, 24);
    CHECK(fake_state(f, 1) == FAKE_TEMOIN);
    for (k = 0; k < 4; k++) poke(f, 0, 1, 0xC0, (unsigned)k);
    poke(f, 0, 1, 0xC0, 4);
    fake_wait_ms(f, 10);
    poke(f, 0, 1, 0xC0, 0);
    CHECK(fake_state(f, 1) == FAKE_ATTENTE);
    CHECK(fake_reset_count(f, 1) == 1);
    fake_free(f);
}

/* Zones de memoire du faux (option mem, bloque, colle), essayees sur la
 * racine en attente de boot : poke puis peek, reponse lue par l'hote. */
static void poke_hote(fake_mc2 *f, unsigned long a, unsigned long v)
{
    unsigned char b[9];
    int i;
    b[0] = 0;
    for (i = 0; i < 4; i++) {
        b[1 + i] = (unsigned char)(a >> (8 * i));
        b[5 + i] = (unsigned char)(v >> (8 * i));
    }
    fake_host_write(f, b, 9);
}

/* Rend la valeur lue, ou -1 si la racine ne repond pas. */
static long peek_hote(fake_mc2 *f, unsigned long a)
{
    unsigned char b[5], r[8];
    int i;
    b[0] = 1;
    for (i = 0; i < 4; i++) b[1 + i] = (unsigned char)(a >> (8 * i));
    fake_host_write(f, b, 5);
    if (fake_host_read(f, r, 8) != 4) return -1;
    return (long)((unsigned long)r[0] | ((unsigned long)r[1] << 8)
                  | ((unsigned long)r[2] << 16) | ((unsigned long)r[3] << 24));
}

void t_fake_memoire_zones(void)
{
    char err[200];
    fake_mc2 *f = fake_new(DOOM ",mem=20000:90000000:2000:1000"
                           ",colle=20000:00000100"
                           ",bloque=20000:A0000000:1000", err, sizeof err);
    CHECK(f != NULL);
    if (!f) { printf("%s\n", err); return; }
    /* zone de 8 Ko dont 4 Ko reels : 90001010 retombe sur 90000010 */
    poke_hote(f, 0x90000010UL, 0x12345678UL);
    CHECK(peek_hote(f, 0x90000010UL) == 0x12345678L);
    poke_hote(f, 0x90001010UL, 0x0BADCAFEUL);
    CHECK(peek_hote(f, 0x90000010UL) == 0x0BADCAFEL);
    /* bit 8 colle a 0 dans les zones, pas ailleurs */
    poke_hote(f, 0x90000020UL, 0xFFFFFFFFUL);
    CHECK(peek_hote(f, 0x90000020UL) == 0xFFFFFEFFL);
    poke_hote(f, 0x80001000UL, 0xFFFFFFFFUL);
    CHECK(peek_hote(f, 0x80001000UL) == 0xFFFFFFFFL);
    /* plus de 16 adresses dans une zone : pas de limite MAXMEM */
    {
        unsigned long a;
        int bon = 1;
        for (a = 0; a < 0x100; a += 4) poke_hote(f, 0x90000100UL + a, a ^ 0x55UL);
        for (a = 0; a < 0x100; a += 4)
            if (peek_hote(f, 0x90000100UL + a) != (long)((a ^ 0x55UL) & ~0x100UL)) bon = 0;
        CHECK(bon);
    }
    /* zone bloquante : pas de reponse, la racine ne lit plus rien */
    CHECK(peek_hote(f, 0xA0000800UL) == -1);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_AUTRE);
    fake_free(f);

    /* options invalides */
    err[0] = 0;
    CHECK(fake_new(PETIT ",mem=999:90000000:1000", err, sizeof err) == NULL);
    CHECK(strstr(err, "999") != NULL);
    err[0] = 0;
    CHECK(fake_new(PETIT ",mem=0:90000000:0", err, sizeof err) == NULL);
    CHECK(err[0] != 0);
    err[0] = 0;
    CHECK(fake_new(PETIT ",mem=0:90000002:1000", err, sizeof err) == NULL);
    CHECK(err[0] != 0);
    err[0] = 0;
    CHECK(fake_new(PETIT ",mem=0:90000000:1000:3000", err, sizeof err) == NULL);
    CHECK(err[0] != 0);
    err[0] = 0;
    CHECK(fake_new(PETIT ",colle=999:1", err, sizeof err) == NULL);
    CHECK(strstr(err, "999") != NULL);
}
