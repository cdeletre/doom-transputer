/* Tests de la lecture des fichiers .dsc. */
#include <stdio.h>
#include <string.h>
#include "../dsc.h"
#include "test_main.h"

#ifndef DATA_DIR
#define DATA_DIR "tests/data"
#endif

/* Lit une chaine via tmpfile() ; renvoie le code de dsc_read. */
static int lire_chaine(const char *s, dsc_net *n, char *err, int errlen)
{
    FILE *f = tmpfile();
    int r;
    if (f == NULL) return -2;
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    r = dsc_read(f, n, err, errlen);
    fclose(f);
    return r;
}

static int lire_fichier(const char *nom, dsc_net *n, char *err, int errlen)
{
    FILE *f = fopen(nom, "r");
    int r;
    if (f == NULL) return -2;
    r = dsc_read(f, n, err, errlen);
    fclose(f);
    return r;
}

static void verif_pipe3(const dsc_net *n, int r)
{
    CHECK(r == 0);
    CHECK(n->nproc == 4);
    CHECK(n->nlink == 3);
    CHECK(n->proc[0].internal == 0 && n->proc[0].logical == DSC_HOST);
    CHECK(n->proc[3].internal == 3 && n->proc[3].logical == 2);
    CHECK(n->link[0].pa == DSC_HOST && n->link[0].la == 2
          && n->link[0].pb == 0 && n->link[0].lb == 0);
    CHECK(n->link[1].pa == 0 && n->link[1].la == 2
          && n->link[1].pb == 1 && n->link[1].lb == 0);
}

void t_dsc_pipe3(void)
{
    dsc_net n;
    char err[100];
    int r = lire_fichier(DATA_DIR "/pipe3.dsc", &n, err, sizeof err);
    verif_pipe3(&n, r);
}

void t_dsc_special(void)
{
    dsc_net n;
    char err[100];
    int r = lire_fichier(DATA_DIR "/special.dsc", &n, err, sizeof err);
    CHECK(r == 0);
    CHECK(n.nproc == 5);
    CHECK(n.nlink == 5);
    CHECK(n.proc[3].logical == 1200 && n.proc[4].logical == 1300);
    CHECK(n.link[2].pa == 0 && n.link[2].la == 3
          && n.link[2].pb == 1200 && n.link[2].lb == 0);
    CHECK(n.link[4].pa == 1200 && n.link[4].la == 2
          && n.link[4].pb == 1300 && n.link[4].lb == 0);
}

void t_dsc_crlf(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "# c1\r\n# c2\r\n"
        "proc\t0   10000\r\nProcessor 1\t\t0\r\nPROC 2 1\r\nPROCESSOR 3  2\r\n"
        "\r\n"
        "link  10000\t2,\t0 0\r\nLINK 0 2 , 1 0\r\nLink 1 2, 2 0\r\n\r\n",
        &n, err, sizeof err);
    verif_pipe3(&n, r);
}

/* Huit des dix .dsc de Duncan (MYPIPE32.DSC...) commencent par une ligne
 * vide : les 2 lignes de commentaire sont les 2 premieres lignes non vides.
 * Les numeros de ligne des erreurs restent ceux du fichier. */
void t_dsc_ligne_vide_en_tete(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "\r\nstandalone config  version 1.1\r\nCopyright (C) 1991, 1992 Parsytec\r\n"
        "PROCESSOR 0 10000\r\nPROCESSOR 1 0\r\nPROCESSOR 2 1\r\nPROCESSOR 3 2\r\n"
        "LINK 10000 2, 0 0\r\nLINK 0 2, 1 0\r\nLINK 1 2, 2 0\r\n",
        &n, err, sizeof err);
    verif_pipe3(&n, r);
    r = lire_chaine("\n\n# c1\n# c2\nPROCESSOR 0 10000\nFOO 1\n", &n, err, sizeof err);
    CHECK(r == 6);
}

void t_dsc_lien_double(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "# c1\n# c2\n"
        "PROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
        "LINK 0 2, 1 0\n"
        "LINK 0 2, 2 0\n", &n, err, sizeof err);
    CHECK(r == 7);
    CHECK(strstr(err, "0") != NULL);
}

void t_dsc_proc_inconnu(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "# c1\n# c2\n"
        "PROCESSOR 0 10000\nPROCESSOR 1 0\n"
        "LINK 0 2, 7 0\n", &n, err, sizeof err);
    CHECK(r == 5);
    CHECK(strstr(err, "7") != NULL);
}

void t_dsc_trop_grand(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "# c1\n# c2\n"
        "PROCESSOR 0 10000\nPROCESSOR 5 40000\n", &n, err, sizeof err);
    CHECK(r == 4);
    CHECK(err[0] != '\0');
}

void t_dsc_lien_4(void)
{
    dsc_net n;
    char err[100];
    int r = lire_chaine(
        "# c1\n# c2\n"
        "PROCESSOR 0 10000\nPROCESSOR 1 0\n"
        "LINK 0 4, 1 0\n", &n, err, sizeof err);
    CHECK(r == 5);
    CHECK(err[0] != '\0');
}

void t_dsc_commentaire(void)
{
    dsc_net n;
    char err[128];
    CHECK(lire_chaine("# a\n# b\nPROCESSOR 0 10000\n-- x\n  -- PROC LINK\n"
                      "PROCESSOR 1 0\nLINK 10000 0, 0 0\n", &n, err,
                      (int)sizeof err) == 0);
    CHECK(n.nproc == 2 && n.nlink == 1);
    /* les deux premieres lignes non vides restent des commentaires */
    CHECK(lire_chaine("x\ny\nPROCESSOR 0 10000\n", &n, err,
                      (int)sizeof err) == 0);
    CHECK(n.nproc == 1);
}

/* Hotes 10001..10008 : entree utilisateur 1..8 explicite (2026-12-16). */
void t_dsc_hotes_users(void)
{
    dsc_net n;
    char err[128];
    CHECK(lire_fichier(DATA_DIR "/deux_hotes.dsc", &n, err, sizeof err) == 0);
    CHECK(n.nproc == 4 && n.nlink == 3);
    CHECK(DSC_IS_HOST(10000) && DSC_IS_HOST(10008));
    CHECK(!DSC_IS_HOST(9999) && !DSC_IS_HOST(10009) && !DSC_IS_HOST(0));
    CHECK(dsc_host_user(10000, 3) == 3);
    CHECK(dsc_host_user(10002, 1) == 2);
    CHECK(dsc_host_user(10008, 1) == 8);
    CHECK(dsc_host_user(5, 1) == 0);
    err[0] = '\0';
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10002\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                      "LINK 10002 0, 0 0\nLINK 10002 1, 1 0\n",
                      &n, err, sizeof err) == 7);
    CHECK(strstr(err, "10002") != NULL);
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10009\n", &n, err, sizeof err) == 3);
}
