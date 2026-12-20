/* Tests de l'option -p (ponts entre le NCU pair et le NCU impair). */
#include <string.h>
#include "../pont.h"
#include "test_main.h"

static int lit(const char *s, pont_set *p)
{
    char err[160];
    err[0] = '\0';
    return pont_parse(s, p, err, (int)sizeof err);
}

static int refus(const char *s, const char *motif)
{
    char err[160];
    pont_set p;
    err[0] = '\0';
    if (pont_parse(s, &p, err, (int)sizeof err) != -1) return 0;
    return strstr(err, motif) != NULL;
}

void t_pont_plage(void)
{
    pont_set p;
    int k, bon = 1;
    CHECK(lit("88-95", &p) == 0);
    CHECK(p.n == 8);
    for (k = 0; k < 8; k++)
        if (p.e[k] != 88 + k || p.o[k] != 88 + k) bon = 0;
    CHECK(bon);
}

void t_pont_croise(void)
{
    pont_set p;
    CHECK(lit("88-95:95-88", &p) == 0);
    CHECK(p.n == 8);
    CHECK(p.e[0] == 88 && p.o[0] == 95);
    CHECK(p.e[7] == 95 && p.o[7] == 88);
}

void t_pont_liste(void)
{
    pont_set p;
    CHECK(lit("88:64,89:70,90", &p) == 0);
    CHECK(p.n == 3);
    CHECK(p.e[0] == 88 && p.o[0] == 64);
    CHECK(p.e[1] == 89 && p.o[1] == 70);
    CHECK(p.e[2] == 90 && p.o[2] == 90);
    CHECK(lit("66-67:64-65", &p) == 0);
    CHECK(p.n == 2 && p.e[1] == 67 && p.o[1] == 65);
}

void t_pont_refus(void)
{
    CHECK(refus("", "vide"));
    CHECK(refus("88-", "syntaxe"));
    CHECK(refus("88:", "syntaxe"));
    CHECK(refus("88,,89", "syntaxe"));
    CHECK(refus("8x", "syntaxe"));
    CHECK(refus("96", "hors de 0..95"));
    CHECK(refus("60", "processeur"));         /* canal d'un processeur 0..31 */
    CHECK(refus("88:12", "processeur"));
    CHECK(refus("88-95:88-90", "longueurs"));
    CHECK(refus("88,88", "deux fois"));
    CHECK(refus("88:90,89:90", "deux fois"));
    CHECK(refus("72-87,88-95,64", "plus de 16"));
}

void t_pont_texte(void)
{
    pont_set p;
    char buf[PONT_TEXTE];
    CHECK(lit("88-90:95-93,64", &p) == 0);
    pont_texte(&p, buf);
    CHECK(strcmp(buf, "88:95,89:94,90:93,64:64") == 0);
    CHECK(lit("88-95", &p) == 0);
    pont_texte(&p, buf);
    CHECK(strcmp(buf, "88:88,89:89,90:90,91:91,92:92,93:93,94:94,95:95") == 0);
}

/* ---- plan : les ponts dans les commandes 11 ---- */
#include <stdio.h>
#include "../dsc.h"
#include "../plan.h"

static int net_de(const char *s, dsc_net *n)
{
    char err[128];
    FILE *f = tmpfile();
    int r;
    if (f == NULL) return -2;
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    r = dsc_read(f, n, err, sizeof err);
    fclose(f);
    return r;
}

static int a_paire(const ncm_plan *p, int ncu, int a, int b)
{
    int i;
    for (i = 0; i < p->nconn; i++)
        if (p->conn[i].ncu == ncu && ((p->conn[i].a == a && p->conn[i].b == b)
                                      || (p->conn[i].a == b && p->conn[i].b == a)))
            return 1;
    return 0;
}

/* 0 L2 (NCU 0, canal 2) - 1 L1 (NCU 1, canal 16) par le pont 88:90 :
 * NCU 0 relie 2 a 88, NCU 1 relie 90 a 16. */
void t_pont_plan(void)
{
    static dsc_net n;
    static ncm_plan p;
    pont_set ps;
    char err[200];
    CHECK(net_de("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                 "LINK 10000 0, 0 0\nLINK 0 2, 1 1\n", &n) == 0);
    CHECK(pont_parse("88:90,89", &ps, err, (int)sizeof err) == 0);
    CHECK(plan_build(&n, 1, 1, &ps, &p, err, (int)sizeof err) == 0);
    CHECK(p.nconn == 3);
    CHECK(a_paire(&p, 0, 64, 0));
    CHECK(a_paire(&p, 0, 2, 88));
    CHECK(a_paire(&p, 1, 90, 16));
    CHECK(p.edge[1].pont == 0);
    /* sans -p : refus */
    err[0] = '\0';
    CHECK(plan_build(&n, 1, 1, NULL, &p, err, (int)sizeof err) == -1);
    CHECK(strstr(err, "pont") != NULL);
}

/* Hote sur un lien impair : NCU 0 relie l'entree utilisateur au pont. */
void t_pont_plan_hote(void)
{
    static dsc_net n;
    static ncm_plan p;
    pont_set ps;
    char err[200];
    CHECK(net_de("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\n"
                 "LINK 10000 0, 0 1\n", &n) == 0);
    CHECK(pont_parse("95:88", &ps, err, (int)sizeof err) == 0);
    CHECK(plan_build(&n, 2, 1, &ps, &p, err, (int)sizeof err) == 0);
    CHECK(p.nconn == 2);
    CHECK(a_paire(&p, 0, 65, 95));
    CHECK(a_paire(&p, 1, 88, 0));
}

/* Un canal de pont ne doit servir a rien d'autre dans le fichier :
 * entree utilisateur, processeur special. */
void t_pont_plan_conflit(void)
{
    static dsc_net n;
    static ncm_plan p;
    pont_set ps;
    char err[200];
    CHECK(net_de("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\n"
                 "LINK 10000 0, 0 0\n", &n) == 0);
    CHECK(pont_parse("64:64", &ps, err, (int)sizeof err) == 0);
    err[0] = '\0';
    CHECK(plan_build(&n, 1, 1, &ps, &p, err, (int)sizeof err) == -1);
    CHECK(strstr(err, "64") != NULL && strstr(err, "entree utilisateur 1") != NULL);
    printf("    (message : %s)\n", err);
    CHECK(plan_build(&n, 2, 1, &ps, &p, err, (int)sizeof err) == 0);
    CHECK(net_de("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1100\n"
                 "LINK 10000 0, 0 0\nLINK 0 2, 1100 0\nLINK 0 1, 1100 3\n",
                 &n) == 0);
    CHECK(pont_parse("88:73", &ps, err, (int)sizeof err) == 0);
    err[0] = '\0';
    CHECK(plan_build(&n, 1, 1, &ps, &p, err, (int)sizeof err) == -1);
    CHECK(strstr(err, "1100") != NULL);
    CHECK(pont_parse("72:88", &ps, err, (int)sizeof err) == 0);
    CHECK(plan_build(&n, 1, 1, &ps, &p, err, (int)sizeof err) == -1);
}

/* Le plan affiche (-n) nomme les ponts utilises. */
void t_pont_plan_affiche(void)
{
    static dsc_net n;
    static ncm_plan p;
    pont_set ps;
    char err[200], buf[2048];
    FILE *f = tmpfile();
    size_t k;
    CHECK(net_de("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                 "LINK 10000 0, 0 0\nLINK 0 2, 1 1\n", &n) == 0);
    CHECK(pont_parse("88-95", &ps, err, (int)sizeof err) == 0);
    CHECK(plan_build(&n, 1, 1, &ps, &p, err, (int)sizeof err) == 0);
    if (f == NULL) { CHECK(0); return; }
    plan_print(f, &n, &p);
    rewind(f);
    k = fread(buf, 1, sizeof buf - 1, f);
    buf[k] = '\0';
    fclose(f);
    CHECK(strstr(buf, "ponts (1 sur 8) : 0 L2 - 1 L1 par 88:88") != NULL);
    CHECK(strstr(buf, "NCU 0 :  64 <> 0  2 <> 88") != NULL);
    CHECK(strstr(buf, "NCU 1 :  88 <> 16") != NULL);
}
