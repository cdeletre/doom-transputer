/* Tests du journal du trafic et du lien de rejeu.
 * Licence MIT (voir LICENSE). */
#include <string.h>
#include <stdio.h>
#include "test_main.h"
#include "../ncmlink.h"
#include "../fakencm.h"
#include "../journal.h"
#include "../replay.h"

#define JFILE "build/t_journal.txt"

static int lire(char *buf, int max)
{
    FILE *f = fopen(JFILE, "r");
    int n;
    if (!f) return -1;
    n = (int)fread(buf, 1, (size_t)(max - 1), f);
    buf[n] = '\0';
    fclose(f);
    return n;
}

/* fin de la ligne numero k (0 = premiere) : 1 si elle se termine par s */
static int ligne_finit(const char *txt, int k, const char *s)
{
    const char *p = txt, *e;
    size_t ls = strlen(s), n;
    while (k-- > 0) {
        p = strchr(p, '\n');
        if (!p) return 0;
        p++;
    }
    e = strchr(p, '\n');
    if (!e) return 0;
    n = (size_t)(e - p);
    return n >= ls && memcmp(e - ls, s, ls) == 0;
}

static int nlignes(const char *txt)
{
    int n = 0;
    for (; *txt; txt++) if (*txt == '\n') n++;
    return n;
}

static int ecrire_ouverture(unsigned char *rep)
{
    static fakencm f;
    static ncm_link inner, outer;
    static const unsigned char w[4] = { 0x49, 0x4E, 0x49, 0x54 };
    int r;
    fakencm_init(&f);
    link_sim_init(&inner, &f);
    if (jn_open(JFILE) != 0) return -1;
    jn_wrap(&outer, &inner);
    r = outer.out(&outer, w, 4);
    if (r == 0) r = outer.in(&outer, rep, 8, 100);
    jn_close();
    return r;
}

void t_journal_ecrit(void)
{
    static char txt[512];
    unsigned char rep[8];
    CHECK(ecrire_ouverture(rep) == 0);
    CHECK(lire(txt, (int)sizeof txt) > 0);
    CHECK(nlignes(txt) == 2);
    CHECK(ligne_finit(txt, 0, " > 1414090313"));
    CHECK(ligne_finit(txt, 1, " 03 00 00 00 00 00 00 00"));
    remove(JFILE);
}

/* lien bouchon : rend n octets valant 0..39 */
static int stub_out(ncm_link *l, const unsigned char *b, int n)
{
    (void)l; (void)b; (void)n;
    return 0;
}

static int stub_in(ncm_link *l, unsigned char *b, int n, long t)
{
    int i;
    (void)l; (void)t;
    for (i = 0; i < n; i++) b[i] = (unsigned char)i;
    return 0;
}

void t_journal_16(void)
{
    static char txt[1024];
    static ncm_link inner, outer;
    unsigned char buf[40];
    inner.out = stub_out;
    inner.in = stub_in;
    inner.priv = NULL;
    CHECK(jn_open(JFILE) == 0);
    jn_wrap(&outer, &inner);
    CHECK(outer.in(&outer, buf, 40, 10) == 0);
    jn_close();
    CHECK(lire(txt, (int)sizeof txt) > 0);
    CHECK(nlignes(txt) == 3);
    CHECK(ligne_finit(txt, 0, " 0E 0F"));
    CHECK(ligne_finit(txt, 1, " 1E 1F"));
    CHECK(ligne_finit(txt, 2, " 20 21 22 23 24 25 26 27"));
    remove(JFILE);
}

static void ecrire_fichier(const char *s)
{
    FILE *f = fopen(JFILE, "w");
    if (f) { fputs(s, f); fclose(f); }
}

void t_journal_rejoue(void)
{
    static ncm_link l;
    static const unsigned char w13[4] = { 13, 0, 0, 0 };
    static const unsigned char w81[4] = { 81, 0, 0, 0 };
    static const unsigned char w83[4] = { 83, 0, 0, 0 };
    static const unsigned char att[7] = { 8, 2, 0, 0, 0, 0x4F, 0x4B };
    unsigned char b[8];
    char err[80];
    ecrire_fichier("0 > 13\n5 < 08 02 00 00 00 4F 4B\n9 > 81\n");
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == 0);
    CHECK(l.out(&l, w13, 4) == 0);
    CHECK(l.in(&l, b, 7, 100) == 0);
    CHECK(memcmp(b, att, 7) == 0);
    CHECK(l.in(&l, b, 1, 100) == -2);
    CHECK(l.out(&l, w81, 4) == 0);
    CHECK(l.out(&l, w83, 4) == -1);
    CHECK(strcmp(replay_error(), "divergence avec le journal (ligne 4)") == 0);
    remove(JFILE);
}

void t_journal_aller_retour(void)
{
    static ncm_link l;
    unsigned char rep[8], b[8];
    static const unsigned char w[4] = { 0x49, 0x4E, 0x49, 0x54 };
    char err[80];
    CHECK(ecrire_ouverture(rep) == 0);
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == 0);
    CHECK(l.out(&l, w, 4) == 0);
    CHECK(l.in(&l, b, 8, 100) == 0);
    CHECK(memcmp(b, rep, 8) == 0);
    CHECK(b[0] == 3);
    remove(JFILE);
}

void t_journal_malforme(void)
{
    static ncm_link l;
    char err[80];
    ecrire_fichier("0 > 13\n5 < 08 02\nzzz\n9 > 81\n");
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == -1);
    CHECK(strstr(err, "ligne 3") != NULL);
    ecrire_fichier("0 > 13\n5 < 0G\n");
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == -1);
    CHECK(strstr(err, "ligne 2") != NULL);
    remove(JFILE);
}

void t_journal_lignes_vides(void)
{
    static ncm_link l;
    static const unsigned char w13[4] = { 13, 0, 0, 0 };
    static const unsigned char w81[4] = { 81, 0, 0, 0 };
    static const unsigned char att[3] = { 1, 2, 3 };
    unsigned char b[3];
    char err[80];
    ecrire_fichier("\r\n0 > 13\r\n\n5 < 01 02 03\r\n\r\n9 > 81\r\n\n");
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == 0);
    CHECK(l.out(&l, w13, 4) == 0);
    CHECK(l.in(&l, b, 3, 100) == 0);
    CHECK(memcmp(b, att, 3) == 0);
    CHECK(l.out(&l, w81, 4) == 0);
    remove(JFILE);
}

void t_journal_mot_negatif_et_x(void)
{
    static ncm_link inner, outer, l;
    static fakencm f;
    static char txt[256];
    static const unsigned char neg[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    static const unsigned char trois[3] = { 0x01, 0xAB, 0xFF };
    char err[80];
    fakencm_init(&f);
    link_sim_init(&inner, &f);
    CHECK(jn_open(JFILE) == 0);
    jn_wrap(&outer, &inner);
    CHECK(outer.out(&outer, neg, 4) == 0);
    CHECK(outer.out(&outer, trois, 3) == 0);
    jn_close();
    CHECK(lire(txt, (int)sizeof txt) > 0);
    CHECK(nlignes(txt) == 2);
    CHECK(ligne_finit(txt, 0, " > -1"));
    CHECK(ligne_finit(txt, 1, " > x 01 AB FF"));
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == 0);
    CHECK(l.out(&l, neg, 4) == 0);
    CHECK(l.out(&l, trois, 3) == 0);
    remove(JFILE);
}

void t_journal_epuise(void)
{
    static ncm_link l;
    static const unsigned char w13[4] = { 13, 0, 0, 0 };
    unsigned char b[1];
    char err[80];
    ecrire_fichier("0 > 13\n5 < 41\n");
    CHECK(replay_open(&l, JFILE, err, (int)sizeof err) == 0);
    CHECK(l.out(&l, w13, 4) == 0);
    CHECK(l.in(&l, b, 1, 100) == 0);
    CHECK(l.in(&l, b, 1, 100) == -2);
    CHECK(l.out(&l, w13, 4) == -1);
    CHECK(strcmp(replay_error(), "divergence avec le journal (ligne 3)") == 0);
    remove(JFILE);
}
