/* Tests du faux MC2 : programmes d'ispy (type32, routeur check32, sondes).
 * Le test joue le role du PC, comme load(), setroute() et sendid() de
 * cklib.c / check.c.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../fakemc2.h"
#include "../checklib.h"
#include "../boot.h"
#include "../type32.h"
#include "../check32.h"

#define DOOM   "dsc=tests/data/doom3x10-20261216.dsc"
#define PETIT  "dsc=tests/data/petit.dsc"
#define BOUCLE "dsc=tests/data/boucle.dsc,x"

/* BOOTSTRING de findtype() (check.c) */
static const unsigned char BOOTSTRING[24] = {
    23, 0xB1, 0xD1, 0x24, 0xF2, 0x21, 0xFC, 0x24, 0xF2, 0x21, 0xF8,
    0xF0, 0x60, 0x5C, 0x2A, 0x2A, 0x2A, 0x4A, 0xFF, 0x21, 0x2F, 0xFF,
    0x02, 0x00 };

static void ecrit(fake_mc2 *f, const unsigned char *b, int n)
{
    fake_host_write(f, b, n);
}

static void iserver(fake_mc2 *f, const unsigned char *b, int n)
{
    unsigned char h[2];
    h[0] = (unsigned char)(n & 0xFF);
    h[1] = (unsigned char)(n >> 8);
    ecrit(f, h, 2);
    if (n > 0) ecrit(f, b, n);
}

static void echap(fake_mc2 *f, unsigned char tag)
{
    unsigned char e[3];
    e[0] = 0xFF; e[1] = 0xFF; e[2] = tag;
    ecrit(f, e, 3);
}

/* setroute() : $FF $FF 0 puis le chemin en paquet iserver */
static void chemin(fake_mc2 *f, const unsigned char *p, int n)
{
    echap(f, TAG_SETPATH);
    iserver(f, p, n);
}

/* load() : route = chemin complet (liens depuis la racine, n = 0 pour la
 * racine) ; mode brut, chargeur, 4 mots de parametres, code. */
static void charge(fake_mc2 *f, const unsigned char *route, int n,
                   const unsigned char *code, long taille, long ws,
                   long vs, long off)
{
    unsigned char par[16];
    long v[4], i;
    int k, j;
    v[0] = ws; v[1] = vs; v[2] = taille; v[3] = off;
    for (k = 0; k < 4; k++)
        for (j = 0; j < 4; j++)
            par[4 * k + j] = (unsigned char)(v[k] >> (8 * j));
    if (n == 0) {
        ecrit(f, boot, (int)sizeof boot);
        ecrit(f, par, 16);
        ecrit(f, code, (int)taille);
        return;
    }
    chemin(f, route, n);
    echap(f, TAG_BOOT);
    iserver(f, boot, (int)sizeof boot);
    iserver(f, par, 16);
    for (i = 0; i < taille; i += 511)
        iserver(f, code + i, taille - i > 511 ? 511 : (int)(taille - i));
}

#define CHARGE(f, r, n, c) charge(f, r, n, (c).Code, (c).CodeSize, \
    (c).WorkSpace, (c).VectorSpace, (c).Offset)

/* lit un paquet iserver rendu au PC ; longueur, ou < 0 */
static int paquet(fake_mc2 *f, unsigned char *b, int max)
{
    unsigned char h[2];
    int n;
    if (fake_host_read(f, h, 2) != 2) return -1;
    n = h[0] | (h[1] << 8);
    if (n > max) return -2;
    if (n > 0 && fake_host_read(f, b, n) != n) return -3;
    return n;
}

static int attend(fake_mc2 *f, const unsigned char *a, int n)
{
    unsigned char b[16];
    int k = paquet(f, b, (int)sizeof b);
    if (k != n || memcmp(b, a, (size_t)n) != 0) {
        int i;
        printf("  paquet recu (%d) :", k);
        for (i = 0; i < k && i < 16; i++) printf(" %d", b[i]);
        printf("\n");
        return 0;
    }
    return 1;
}

static int rien_a_lire(fake_mc2 *f)
{
    unsigned char b[4];
    return fake_host_read(f, b, 4) == 0;
}

/* type32, vitesse du lien, check32, numero : comme check() */
static void demarre(fake_mc2 *f, const unsigned char *route, int n, int id,
                    const unsigned char *stats)
{
    static unsigned char vit[257];
    unsigned char idb[2];
    CHARGE(f, route, n, type32_code);
    if (n == 0) ecrit(f, vit, 257);
    else { chemin(f, route, n); echap(f, TAG_LSPEED); }
    CHECK(attend(f, stats, 6));
    CHARGE(f, route, n, check32_code);
    idb[0] = (unsigned char)(id & 0xFF);
    idb[1] = (unsigned char)(id >> 8);
    if (n > 0) chemin(f, route, n);
    iserver(f, idb, 2);
}

/* T800D (-7 = F9 FF), MHz, lien de boot, compteur */
static const unsigned char ST_RACINE[6] = { 0xF9, 0xFF, 20, 0, 147, 0 };
static const unsigned char ST_N0[6]     = { 0xF9, 0xFF, 25, 0, 142, 0 };
static const unsigned char ST_N2[6]     = { 0xF9, 0xFF, 25, 1, 142, 0 };

void t_fake_findtype(void)
{
    unsigned char r[8];
    fake_mc2 *f = fake_new(DOOM, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_host_write(f, BOOTSTRING, 24) == 24);
    CHECK(fake_host_read(f, r, 8) == 4);
    CHECK(r[0] == 0xAA && r[1] == 0xAA && r[2] == 0 && r[3] == 0);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    /* deux fois : la racine reste en attente */
    fake_host_write(f, BOOTSTRING, 24);
    CHECK(fake_host_read(f, r, 8) == 4);
    fake_free(f);
}

void t_fake_type32(void)
{
    static unsigned char vit[257];
    static const unsigned char r2[1] = { 2 };
    char err[200];
    fake_mc2 *f = fake_new(PETIT, err, sizeof err);
    CHECK(f != NULL);
    if (!f) return;
    CHARGE(f, r2, 0, type32_code);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_TYPE);
    ecrit(f, vit, 256);
    CHECK(rien_a_lire(f));
    ecrit(f, vit, 1);
    CHECK(attend(f, ST_RACINE, 6));
    /* type32 finit par START : la racine attend un boot */
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    /* un code inconnu : FAKE_AUTRE */
    {
        static const unsigned char autre[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        charge(f, r2, 0, autre, 8, 10, 0, 0);
        CHECK(fake_state(f, FAKE_RACINE) == FAKE_AUTRE);
    }
    fake_free(f);
    /* T805 sur 1100 (DOOM3X10 : lien 2 de la racine -> lien 0 de 1100) */
    f = fake_new(DOOM, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    demarre(f, r2, 0, 0, ST_RACINE);
    {
        /* racine : liens 1 et 3 vides, lien 2 vers 1100 en attente */
        static const unsigned char p1[2] = { qTXXX, 1 };
        static const unsigned char p2[2] = { qT32, 2 };
        static const unsigned char p3[2] = { qTXXX, 3 };
        static const unsigned char st[6] = { 10, 0, 25, 0, 142, 0 };
        CHECK(attend(f, p1, 2));
        CHECK(attend(f, p2, 2));
        CHECK(attend(f, p3, 2));
        CHARGE(f, r2, 1, type32_code);
        CHECK(fake_state(f, 1100) == FAKE_TYPE);
        chemin(f, r2, 1);
        echap(f, TAG_LSPEED);
        CHECK(attend(f, st, 6));
        CHECK(fake_state(f, 1100) == FAKE_ATTENTE);
    }
    fake_free(f);
}

void t_fake_routeur_sondes(void)
{
    static const unsigned char r0[1] = { 2 };
    static const unsigned char r1[2] = { 2, 2 };
    static const unsigned char r2[2] = { 2, 1 };
    static const unsigned char h2[3] = { 2, 1, TAG_HALT };
    static const unsigned char a[][2] = {
        { qTXXX, 1 }, { qT32, 2 }, { qTXXX, 3 },     /* racine */
        { qT32, 1 }, { qT32, 2 }, { qTXXX, 3 },      /* 0 */
        { qTXXX, 1 }, { qT32, 2 }, { qT32, 3 },      /* 1 */
        { qT32, 2 }, { qTXXX, 3 } };                 /* 2 */
    /* 2 sonde son lien 0 : lien 2 du routeur 1 (id 2) */
    static const unsigned char rout[5] = { qTXXX, 2, 0, 2, 0 };
    char err[200];
    unsigned char vit[257];
    fake_mc2 *f = fake_new(PETIT, err, sizeof err);
    CHECK(f != NULL);
    if (!f) return;
    memset(vit, 0, sizeof vit);
    demarre(f, r0, 0, 0, ST_RACINE);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ROUTEUR);
    CHECK(fake_id(f, FAKE_RACINE) == 0);
    CHECK(attend(f, a[0], 2));
    CHECK(attend(f, a[1], 2));
    CHECK(attend(f, a[2], 2));
    CHECK(rien_a_lire(f));
    demarre(f, r0, 1, 1, ST_N0);
    CHECK(fake_state(f, 0) == FAKE_ROUTEUR && fake_id(f, 0) == 1);
    CHECK(attend(f, a[3], 2));
    CHECK(attend(f, a[4], 2));
    CHECK(attend(f, a[5], 2));
    demarre(f, r1, 2, 2, ST_N0);
    CHECK(fake_state(f, 1) == FAKE_ROUTEUR && fake_id(f, 1) == 2);
    CHECK(attend(f, a[6], 2));
    CHECK(attend(f, a[7], 2));
    CHECK(attend(f, a[8], 2));
    demarre(f, r2, 2, 3, ST_N2);
    CHECK(fake_state(f, 2) == FAKE_ROUTEUR && fake_id(f, 2) == 3);
    CHECK(attend(f, a[9], 2));
    CHECK(attend(f, a[10], 2));
    CHECK(attend(f, rout, 5));
    CHECK(rien_a_lire(f));
    CHECK(fake_state(f, 1100) == FAKE_ATTENTE);
    /* arret de 2 (stop() : chemin vers 2 puis TAG_HALT) */
    chemin(f, h2, 3);
    CHECK(fake_state(f, 2) == FAKE_ATTENTE);
    CHECK(fake_id(f, 2) == -1);
    CHECK(fake_state(f, 1) == FAKE_ROUTEUR);
    CHECK(rien_a_lire(f));
    /* rechargement par le meme lien : memes sondes */
    demarre(f, r2, 2, 3, ST_N2);
    CHECK(attend(f, a[9], 2));
    CHECK(attend(f, a[10], 2));
    CHECK(attend(f, rout, 5));
    /* arret de la racine elle-meme (chemin [255]) */
    {
        static const unsigned char hr[1] = { TAG_HALT };
        chemin(f, hr, 1);
        CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    }
    fake_free(f);
}

void t_fake_routeur_perime(void)
{
    static const unsigned char r0[1] = { 2 };
    static const unsigned char r2[2] = { 2, 1 };
    static const unsigned char p[][2] = {
        { qTXXX, 1 }, { qT32, 2 }, { qTXXX, 3 },
        { qT32, 1 }, { qTXXX, 3 } };
    /* 1 a ete demarre par 2 (lien de boot 2) dans un appel precedent :
     * il repond a la sonde de 0 (son lien 0) avec son ancien numero 9 */
    static const unsigned char per[5] = { qTXXX, 9, 0, 0, 2 };
    static const unsigned char per2[5] = { qTXXX, 9, 0, 2, 0 };
    fake_mc2 *f;
    FILE *fp = fopen("build/t_per.etat", "w");
    CHECK(fp != NULL);
    if (!fp) return;
    fputs("1 2 9 2\n", fp);
    fclose(fp);
    f = fake_new(PETIT ",etat=build/t_per.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    demarre(f, r0, 0, 0, ST_RACINE);
    CHECK(attend(f, p[0], 2));
    CHECK(attend(f, p[1], 2));
    CHECK(attend(f, p[2], 2));
    demarre(f, r0, 1, 1, ST_N0);
    CHECK(attend(f, p[3], 2));
    CHECK(attend(f, per, 5));
    CHECK(attend(f, p[4], 2));
    CHECK(fake_id(f, 1) == 9);
    fake_free(f);

    /* 1 a ete demarre par 0 (lien de boot 0) ; son dernier chemin va
     * vers son lien 1, vide. La sonde de 0 arrive sur son lien de boot :
     * le routeur la lit comme une commande, la fait suivre vers le lien
     * 1 et s'y bloque. 0 ne recoit rien (qTXXX). Les autres liens de 1
     * repondent toujours avec son ancien numero. */
    fp = fopen("build/t_per.etat", "w");
    CHECK(fp != NULL);
    if (!fp) return;
    fputs("1 2 9 0 0 1 0 0\n", fp);
    fclose(fp);
    f = fake_new(PETIT ",etat=build/t_per.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    demarre(f, r0, 0, 0, ST_RACINE);
    CHECK(attend(f, p[0], 2));
    CHECK(attend(f, p[1], 2));
    CHECK(attend(f, p[2], 2));
    demarre(f, r0, 1, 1, ST_N0);
    {
        static const unsigned char vide2[2] = { qTXXX, 2 };
        CHECK(attend(f, p[3], 2));
        CHECK(attend(f, vide2, 2));
        CHECK(attend(f, p[4], 2));
    }
    demarre(f, r2, 2, 3, ST_N2);
    {
        static const unsigned char a2[2] = { qT32, 2 };
        static const unsigned char a3[2] = { qTXXX, 3 };
        CHECK(attend(f, a2, 2));
        CHECK(attend(f, a3, 2));
        CHECK(attend(f, per2, 5));
    }
    fake_free(f);
}

void t_fake_routeur_soi(void)
{
    static const unsigned char r0[1] = { 2 };
    static const unsigned char a[][3] = {
        { qTXXX, 1, 0 }, { qT32, 2, 0 }, { qTXXX, 3, 0 } };
    /* lien 1 relie au lien 3 du meme noeud : "count = 24" */
    static const unsigned char s1[3] = { qTXXX, 3, 1 };
    static const unsigned char s2[2] = { qTXXX, 2 };
    static const unsigned char s3[3] = { qTXXX, 1, 3 };
    char err[200];
    fake_mc2 *f = fake_new(BOUCLE, err, sizeof err);
    CHECK(f != NULL);
    if (!f) { printf("  %s\n", err); return; }
    demarre(f, r0, 0, 0, ST_RACINE);
    CHECK(attend(f, a[0], 2));
    CHECK(attend(f, a[1], 2));
    CHECK(attend(f, a[2], 2));
    demarre(f, r0, 1, 1, ST_N0);
    CHECK(attend(f, s1, 3));
    CHECK(attend(f, s2, 2));
    CHECK(attend(f, s3, 3));
    CHECK(rien_a_lire(f));
    fake_free(f);
}

void t_fake_etat_routeur(void)
{
    static const unsigned char r0[1] = { 2 };
    unsigned char b[16];
    fake_mc2 *f;
    remove("build/t_er.etat");
    f = fake_new(PETIT ",etat=build/t_er.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    demarre(f, r0, 0, 0, ST_RACINE);
    while (paquet(f, b, 16) >= 0) ;
    demarre(f, r0, 1, 0x0105, ST_N0);
    while (paquet(f, b, 16) >= 0) ;
    fake_free(f);
    f = fake_new(PETIT ",etat=build/t_er.etat", NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fake_state(f, 0) == FAKE_ROUTEUR);
    CHECK(fake_id(f, 0) == 0x0105);
    /* le reset du C012 remet la racine en attente */
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ROUTEUR);
    fake_reset_root(f);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    CHECK(fake_id(f, FAKE_RACINE) == -1);
    fake_free(f);
}

void t_fake_racine_c0_routeur(void)
{
    static const unsigned char r0[1] = { 2 };
    static const unsigned char r20[2] = { 2, 0 };
    static const unsigned char hr[1] = { TAG_HALT };
    unsigned char p[9] = { 0, 0xC0, 0, 0, 0, 1, 0, 0, 0 };
    unsigned char b[16];
    fake_mc2 *f = fake_new(PETIT, NULL, 0);
    CHECK(f != NULL);
    if (!f) return;
    demarre(f, r0, 0, 0, ST_RACINE);
    while (paquet(f, b, 16) >= 0) ;
    demarre(f, r0, 1, 1, ST_N0);
    while (paquet(f, b, 16) >= 0) ;
    /* mode brut a travers 0, retour vers la racine par son lien 2 : la
     * racine, qui route, n'execute pas de poke */
    chemin(f, r20, 2);
    echap(f, TAG_BOOT);
    iserver(f, p, 9);
    CHECK(fake_root_c0_writes(f) == 0);
    /* la racine route : ces octets sont une commande, pas un poke */
    ecrit(f, p, 9);
    CHECK(fake_root_c0_writes(f) == 0);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ROUTEUR);
    /* arretee (chemin [255]) : elle attend, le poke compte */
    fake_reset_root(f);
    demarre(f, r0, 0, 0, ST_RACINE);
    while (paquet(f, b, 16) >= 0) ;
    chemin(f, hr, 1);
    CHECK(fake_state(f, FAKE_RACINE) == FAKE_ATTENTE);
    ecrit(f, p, 9);
    CHECK(fake_root_c0_writes(f) == 1);
    /* un poke qui arrive par un autre lien de la racine compte aussi */
    CHECK(fake_node_write(f, FAKE_RACINE, 2, p, 9) == 9);
    CHECK(fake_root_c0_writes(f) == 2);
    CHECK(fake_state(f, 0) == FAKE_ROUTEUR);
    fake_free(f);
}

void t_fake_options_invalides(void)
{
    char err[200];
    err[0] = 0;
    CHECK(fake_new(PETIT ",coupe=999:1", err, sizeof err) == NULL);
    CHECK(strstr(err, "999") != NULL);
    err[0] = 0;
    CHECK(fake_new(PETIT ",coupe=0:4", err, sizeof err) == NULL);
    CHECK(strstr(err, "4") != NULL);
    err[0] = 0;
    CHECK(fake_new(PETIT ",coupe=0:-1", err, sizeof err) == NULL);
    CHECK(err[0] != 0);
    err[0] = 0;
    CHECK(fake_new(PETIT ",sansreg=999", err, sizeof err) == NULL);
    CHECK(strstr(err, "999") != NULL);
    /* plus de 32 options coupe ou sansreg : message explicite */
    {
        char o[600];
        int k;
        strcpy(o, PETIT);
        for (k = 0; k < 33; k++) strcat(o, ",sansreg=0");
        err[0] = 0;
        CHECK(fake_new(o, err, sizeof err) == NULL);
        CHECK(strstr(err, "trop d'options sansreg") != NULL);
        CHECK(strstr(err, "inconnue") == NULL);
        strcpy(o, PETIT);
        for (k = 0; k < 33; k++) strcat(o, ",coupe=0:0");
        err[0] = 0;
        CHECK(fake_new(o, err, sizeof err) == NULL);
        CHECK(strstr(err, "trop d'options coupe") != NULL);
    }
}
