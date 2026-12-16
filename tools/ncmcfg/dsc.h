/* Lecture des fichiers de topologie Parsytec (.dsc).
 * Format deduit des fichiers .dsc de Duncan (notes §17) : 2 lignes de
 * commentaire (les lignes vides avant ne comptent pas), puis
 * "PROCESSOR interne logique" et "LINK pa la, pb lb".
 * Licence MIT (voir LICENSE). */
#ifndef DSC_H
#define DSC_H

#include <stdio.h>

#define DSC_HOST     10000  /* numero logique de l'hote dans les .dsc */
/* 10001..10008 : hote relie a l'entree utilisateur 1..8 (ajout ncmcfg,
 * 2026-12-16) ; 10000 = l'entree donnee par -u */
#define DSC_HOST_MAX (DSC_HOST + 8)
#define DSC_IS_HOST(p) ((p) >= DSC_HOST && (p) <= DSC_HOST_MAX)
#define DSC_MAXPROC  48
#define DSC_MAXLINK  96

typedef struct { int internal, logical; } dsc_proc;
/* numeros LOGIQUES de processeur, liens 0..3 */
typedef struct { int pa, la, pb, lb; } dsc_link;
/* nproc compte aussi la ligne PROCESSOR de l'hote */
typedef struct {
    int nproc;
    dsc_proc proc[DSC_MAXPROC];
    int nlink;
    dsc_link link[DSC_MAXLINK];
} dsc_net;

/* 0 = ok ; sinon numero de ligne (>0) de l'erreur, ou -1 si erreur
 * globale ; err recoit le message (francais). */
int dsc_read(FILE *f, dsc_net *n, char *err, int errlen);

/* Entree utilisateur d'un hote : 10000 -> u, 1000k -> k ; 0 si p n'est
 * pas un hote. */
int dsc_host_user(int p, int u);

#endif
