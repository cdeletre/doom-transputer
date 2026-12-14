/* Tests de rm.c : dsc_net vers carte de ressources Helios.
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dsc.h"
#include "../rm.h"
#include "test_main.h"

#ifndef DATA_DIR
#define DATA_DIR "tests/data"
#endif

#define EN_TETE "# ligne 1\n# ligne 2\n"

static const char BLOC4[] =
    "PROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\nPROCESSOR 3 2\n"
    "PROCESSOR 4 3\n"
    "LINK 10000 0, 0 0\nLINK 0 1, 1 2\nLINK 0 2, 2 3\nLINK 0 3, 3 1\n"
    "LINK 1 1, 2 2\nLINK 1 3, 3 3\nLINK 2 1, 3 2\n";

static const char GOLD4[] =
    "network /Cluster {\r\n"
    "\treset { driver; ~00; tram_ra.d }\r\n"
    "\tprocessor 00\t{ ~IO, , , ~01; }\r\n"
    "\tprocessor IO\t{ ~00 ; IO; }\r\n"
    "\t{\r\n"
    "\t\tReset     { driver; ; pa_ra.d }\r\n"
    "\t\tConfigure { driver; inmos MC2/32-2; pa_c.d }\r\n"
    "\t\t# processeur 0 du .dsc\r\n"
    "\t\tprocessor 01\t{ ~00, ~02, ~03, ~04; }\r\n"
    "\t\t# processeur 1 du .dsc\r\n"
    "\t\tprocessor 02\t{ , ~03, ~01, ~04; }\r\n"
    "\t\t# processeur 2 du .dsc\r\n"
    "\t\tprocessor 03\t{ , ~04, ~02, ~01; }\r\n"
    "\t\t# processeur 3 du .dsc\r\n"
    "\t\tprocessor 04\t{ , ~01, ~03, ~02; }\r\n"
    "\t}\r\n"
    "}\r\n";

static int lire_chaine(const char *s, dsc_net *n)
{
    FILE *f = tmpfile();
    char err[100];
    int r;
    if (f == NULL) return -2;
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    r = dsc_read(f, n, err, (int)sizeof err);
    fclose(f);
    return r;
}

/* Ecrit dans un tmpfile, renvoie le texte dans buf ; renvoie rm_write. */
static int ecrire(const dsc_net *n, const char *root, int rl, const char *tmpl,
                  char *buf, int cap, char *err)
{
    FILE *o = tmpfile(), *t = NULL;
    int r;
    size_t k;
    buf[0] = '\0';
    if (o == NULL) return -2;
    if (tmpl != NULL) {
        t = tmpfile();
        fwrite(tmpl, 1, strlen(tmpl), t);
        rewind(t);
    }
    r = rm_write(o, n, root, rl, "inmos MC2/32-2", t, err, 200);
    rewind(o);
    k = fread(buf, 1, (size_t)(cap - 1), o);
    buf[k] = '\0';
    fclose(o);
    if (t != NULL) fclose(t);
    return r;
}

void t_rm_bloc4(void)
{
    static dsc_net n;
    static char buf[4000];
    char err[200];
    {
        static char src[1000];
        strcpy(src, EN_TETE);
        strcat(src, BLOC4);
        CHECK(lire_chaine(src, &n) == 0);
    }
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    CHECK(strcmp(buf, GOLD4) == 0);
}

void t_rm_hote_3e(void)
{
    static dsc_net n;
    static char buf[4000];
    char err[200];
    CHECK(lire_chaine(EN_TETE "PROCESSOR 0 10000\nPROCESSOR 1 0\n"
                      "PROCESSOR 2 1\nPROCESSOR 3 2\n"
                      "LINK 10000 0, 2 1\nLINK 0 2, 1 0\nLINK 1 2, 2 0\n",
                      &n) == 0);
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    CHECK(strstr(buf, "processor 00\t{ ~IO, , , ~03; }") != NULL);
    CHECK(strstr(buf, "processor 03\t{ ~02, ~00") != NULL);
}

/* Cherche la ligne "processor X" ; copie les 4 champs. 0 si absente. */
static int champs(const char *txt, const char *nom, char f[4][16])
{
    char pat[40];
    const char *p;
    int i, k;
    sprintf(pat, "processor %s\t{", nom);
    p = strstr(txt, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    for (i = 0; i < 4; i++) {
        while (*p == ' ') p++;
        k = 0;
        while (*p != ',' && *p != ';' && *p != ' ' && k < 15) f[i][k++] = *p++;
        f[i][k] = '\0';
        while (*p == ' ') p++;
        if (*p == ',' || *p == ';') p++;
    }
    return 1;
}

void t_rm_symetrie(void)
{
    static dsc_net n;
    static char src[3000], buf[20000], tmp[80];
    char err[200];
    char fa[4][16], fb[4][16];
    int i, j, vus = 0;
    strcpy(src, EN_TETE "PROCESSOR 0 10000\n");
    for (i = 1; i <= 16; i++) {
        sprintf(tmp, "PROCESSOR %d %d\n", i, i - 1);
        strcat(src, tmp);
    }
    strcat(src, "LINK 10000 0, 0 0\n");
    for (i = 0; i < 15; i++) {
        sprintf(tmp, "LINK %d 2, %d 0\n", i, i + 1);
        strcat(src, tmp);
    }
    CHECK(lire_chaine(src, &n) == 0);
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    for (i = 1; i <= 16; i++) {
        char a[16];
        sprintf(a, "%02d", i);
        CHECK(champs(buf, a, fa));
        for (j = 0; j < 4; j++) {
            if (fa[j][0] == '~' && strcmp(fa[j], "~00") != 0) {
                CHECK(champs(buf, fa[j] + 1, fb));
                {
                    int m, trouve = 0;
                    char back[20];
                    sprintf(back, "~%s", a);
                    for (m = 0; m < 4; m++)
                        if (strcmp(fb[m], back) == 0) trouve = 1;
                    CHECK(trouve);
                }
                vus++;
            }
        }
    }
    CHECK(vus == 30);
}

void t_rm_special(void)
{
    static dsc_net n;
    static char buf[4000];
    char err[200];
    FILE *f = fopen(DATA_DIR "/special.dsc", "r");
    CHECK(f != NULL);
    if (f == NULL) return;
    CHECK(dsc_read(f, &n, err, 200) == 0);
    fclose(f);
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    CHECK(strstr(buf, "processor 1200\t{") != NULL);
    CHECK(strstr(buf, "processor 1300\t{") != NULL);
    CHECK(strstr(buf, "processor 01\t{") != NULL);
    CHECK(strstr(buf, "processor 02\t{") != NULL);
}

void t_rm_gabarit(void)
{
    static dsc_net n;
    static char src[1000], buf[4000], att[4000], bloc[2000];
    char err[200];
    const char *debut = "network /X {\r\n  reset { ~00 }\r\n\t#NCMCFG \r\n";
    const char *fin = "  tail\r\n}";   /* sans fin de ligne finale */
    char tm[500];
    const char *b, *e;
    size_t lb;
    strcpy(src, EN_TETE);
    strcat(src, BLOC4);
    CHECK(lire_chaine(src, &n) == 0);
    /* le bloc seul : de "\t{" a "\t}" dans la sortie minimale */
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    b = strstr(buf, "\t{\r\n");
    e = strstr(buf, "\t}\r\n");
    CHECK(b != NULL && e != NULL);
    if (b == NULL || e == NULL) return;
    lb = (size_t)(e + 4 - b);
    memcpy(bloc, b, lb);
    bloc[lb] = '\0';
    /* ligne marque avec blancs : remplacee ; le reste identique */
    sprintf(tm, "%s%s", debut, fin);
    CHECK(ecrire(&n, "00", 3, tm, buf, (int)sizeof buf, err) == 0);
    sprintf(att, "network /X {\r\n  reset { ~00 }\r\n%s%s", bloc, fin);
    CHECK(strcmp(buf, att) == 0);
    /* 0 marque, 2 marques */
    CHECK(ecrire(&n, "00", 3, "a\r\nb\r\n", buf, (int)sizeof buf, err) == -1);
    CHECK(strstr(err, "une seule ligne #NCMCFG") != NULL);
    CHECK(ecrire(&n, "00", 3, "#NCMCFG\r\nx\r\n  #NCMCFG\r\n", buf,
                 (int)sizeof buf, err) == -1);
    /* "#NCMCFG suite" n'est pas la marque */
    CHECK(ecrire(&n, "00", 3, "#NCMCFG suite\r\n", buf, (int)sizeof buf, err)
          == -1);
}

void t_rm_crlf(void)
{
    static dsc_net n;
    static char src[1000], buf[4000];
    char err[200];
    size_t i, nl = 0;
    strcpy(src, EN_TETE);
    strcat(src, BLOC4);
    CHECK(lire_chaine(src, &n) == 0);
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    for (i = 0; buf[i] != '\0'; i++)
        if (buf[i] == '\n') {
            nl++;
            CHECK(i > 0 && buf[i - 1] == '\r');
        }
    CHECK(nl > 10);
    CHECK(ecrire(&n, "00", 3, "a\r\n#NCMCFG\r\nb\r\n", buf, (int)sizeof buf,
                 err) == 0);
    for (i = 0; buf[i] != '\0'; i++)
        if (buf[i] == '\n') CHECK(i > 0 && buf[i - 1] == '\r');
}

void t_rm_sans_hote(void)
{
    static dsc_net n;
    static char buf[4000];
    char err[200];
    CHECK(lire_chaine(EN_TETE "PROCESSOR 0 10000\nPROCESSOR 1 0\n"
                      "PROCESSOR 2 1\nLINK 0 1, 1 0\n", &n) == 0);
    err[0] = '\0';
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == -1);
    CHECK(strstr(err, "aucune liaison avec l'hote 10000") != NULL);
}

/* Gabarit de plus de 64 Ko (limite d'un segment DOS), dont une ligne de
 * 70000 caracteres sans fin de ligne avant la marque. */
void t_rm_gabarit_gros(void)
{
    static dsc_net n;
    static char src[1000], buf[4000], res[200000];
    static char pre[80000], post[1000];
    char err[200];
    const char *b, *e;
    size_t lb, lp, lq, k;
    FILE *o, *t;
    strcpy(src, EN_TETE);
    strcat(src, BLOC4);
    CHECK(lire_chaine(src, &n) == 0);
    CHECK(ecrire(&n, "00", 3, NULL, buf, (int)sizeof buf, err) == 0);
    b = strstr(buf, "\t{\r\n");
    e = strstr(buf, "\t}\r\n");
    CHECK(b != NULL && e != NULL);
    if (b == NULL || e == NULL) return;
    lb = (size_t)(e + 4 - b);
    memset(pre, 'x', 70000);
    memcpy(pre + 70000, "\r\n\tavant ~01\r\n", 14);
    lp = 70014;
    strcpy(post, "apres\r\n\xff\x00z");
    lq = 11;
    t = tmpfile();
    o = tmpfile();
    CHECK(t != NULL && o != NULL);
    if (t == NULL || o == NULL) return;
    fwrite(pre, 1, lp, t);
    fwrite("  #NCMCFG\t\r\n", 1, 12, t);
    fwrite(post, 1, lq, t);
    rewind(t);
    CHECK(rm_check(&n, "00", 3, "inmos MC2/32-2", t, err, 200) == 0);
    CHECK(rm_write(o, &n, "00", 3, "inmos MC2/32-2", t, err, 200) == 0);
    rewind(o);
    k = fread(res, 1, sizeof res, o);
    fclose(o);
    fclose(t);
    CHECK(k == lp + lb + lq);
    CHECK(memcmp(res, pre, lp) == 0);
    CHECK(memcmp(res + lp, b, lb) == 0);
    CHECK(memcmp(res + lp + lb, post, lq) == 0);
}
