/* dsc2rm : convertit un .dsc Parsytec en carte de ressources Helios (.rm)
 * dont le bloc interieur porte la ligne Configure pour pa_c.d.
 * Licence MIT (voir LICENSE). C89 strict. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"
#include "rm.h"
#include "path.h"

static int usage(void)
{
    fprintf(stderr,
        "usage : dsc2rm [-h nom:lien] [-o options] [-t gabarit.rm] "
        "fichier.dsc sortie.rm\n");
    return 1;
}

static int nom_valide(const char *s)
{
    size_t i, k = strlen(s);
    if (k < 1 || k > 8) return 0;
    for (i = 0; i < k; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')
              || (c >= 'A' && c <= 'Z'))) return 0;
    }
    return 1;
}

/* Liaisons pair - impair (ou hote - lien impair) : seul un pont entre
 * les NCU (ncmcfg -p) les permet ; le NCM, donc pa_c.d, ne les connait
 * pas (README, ponts). Avertissement seulement. */
static void croisees(const dsc_net *n)
{
    int i, k = 0, ex = -1;
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        int c;
        if (DSC_IS_HOST(l->pa)) c = l->lb % 2;
        else if (DSC_IS_HOST(l->pb)) c = l->la % 2;
        else c = l->la % 2 != l->lb % 2;
        if (c) { if (ex < 0) ex = i; k++; }
    }
    if (k == 0) return;
    fprintf(stderr, "dsc2rm : attention, %d liaison(s) pair - impair"
            " (la 1re : %d L%d - %d L%d) : pa_c.d ne sait pas les commuter ;"
            " configurer avec ncmcfg -x -p (README, ponts)\n", k,
            n->link[ex].pa, n->link[ex].la, n->link[ex].pb, n->link[ex].lb);
}

int main(int argc, char **argv)
{
    static dsc_net net;
    static char root[16] = "00";
    const char *opts = "inmos MC2/32-2", *tname = NULL;
    const char *files[2];
    int nf = 0, rootlink = 3, i, r, existed = 0;
    char err[200];
    FILE *fi, *fo, *ft = NULL;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-' && a[1] != '\0') {
            if (a[2] != '\0' || i + 1 >= argc) return usage();
            if (a[1] == 'h') {
                const char *v = argv[++i];
                const char *c = strrchr(v, ':');
                size_t k;
                if (c == NULL) return usage();
                k = (size_t)(c - v);
                if (k == 0 || k > 8) k = 9;
                if (k > 8) {
                    fprintf(stderr, "dsc2rm : nom de racine invalide "
                            "(1 a 8 caracteres alphanumeriques)\n");
                    return 1;
                }
                memcpy(root, v, k);
                root[k] = '\0';
                if (!nom_valide(root)) {
                    fprintf(stderr, "dsc2rm : nom de racine invalide "
                            "(1 a 8 caracteres alphanumeriques)\n");
                    return 1;
                }
                if (c[1] < '0' || c[1] > '9' || c[2] != '\0') {
                    fprintf(stderr, "dsc2rm : lien de racine invalide "
                            "(1 a 3)\n");
                    return 1;
                }
                rootlink = c[1] - '0';
                if (rootlink == 0) {
                    fprintf(stderr, "dsc2rm : le lien 0 de la racine va au "
                            "serveur d'E/S\n");
                    return 1;
                }
                if (rootlink > 3) {
                    fprintf(stderr, "dsc2rm : lien de racine invalide "
                            "(1 a 3)\n");
                    return 1;
                }
            } else if (a[1] == 'o') {
                opts = argv[++i];
            } else if (a[1] == 't') {
                tname = argv[++i];
            } else {
                fprintf(stderr, "dsc2rm : option inconnue %s\n", a);
                return usage();
            }
        } else {
            if (nf >= 2) return usage();
            files[nf++] = a;
        }
    }
    if (nf != 2) return usage();
    if (tname != NULL && path_same(files[1], tname)) {
        fprintf(stderr, "dsc2rm : la sortie ne doit pas etre %s\n", tname);
        return 1;
    }
    if (path_same(files[1], files[0])) {
        fprintf(stderr, "dsc2rm : la sortie ne doit pas etre %s\n", files[0]);
        return 1;
    }

    fi = fopen(files[0], "r");
    if (fi == NULL) {
        fprintf(stderr, "dsc2rm : impossible d'ouvrir %s\n", files[0]);
        return 1;
    }
    err[0] = '\0';
    r = dsc_read(fi, &net, err, (int)sizeof err);
    fclose(fi);
    if (r != 0) {
        if (r > 0)
            fprintf(stderr, "dsc2rm : %s, ligne %d : %s\n", files[0], r, err);
        else
            fprintf(stderr, "dsc2rm : %s : %s\n", files[0], err);
        return 1;
    }
    if (tname != NULL) {
        ft = fopen(tname, "rb");
        if (ft == NULL) {
            fprintf(stderr, "dsc2rm : impossible d'ouvrir le gabarit %s\n",
                    tname);
            return 1;
        }
    }
    err[0] = '\0';
    if (rm_check(&net, root, rootlink, opts, ft, err, (int)sizeof err) != 0) {
        fprintf(stderr, "dsc2rm : %s\n", err);
        if (ft != NULL) fclose(ft);
        return 1;
    }
    fo = fopen(files[1], "rb");
    if (fo != NULL) { existed = 1; fclose(fo); }
    fo = fopen(files[1], "wb");
    if (fo == NULL) {
        fprintf(stderr, "dsc2rm : impossible de creer %s\n", files[1]);
        if (ft != NULL) fclose(ft);
        return 1;
    }
    err[0] = '\0';
    r = rm_write(fo, &net, root, rootlink, opts, ft, err, (int)sizeof err);
    if (ft != NULL) fclose(ft);
    if (fclose(fo) != 0 && r == 0) {
        strcpy(err, "erreur d'ecriture");
        r = -1;
    }
    if (r != 0) {
        fprintf(stderr, "dsc2rm : %s\n", err);
        if (!existed) remove(files[1]);   /* un fichier ancien reste */
        return 1;
    }
    croisees(&net);
    return 0;
}
