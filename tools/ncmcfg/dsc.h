/* Lecture des fichiers de topologie Parsytec (.dsc).
 * Format deduit des fichiers .dsc de Duncan (notes §17) : 2 lignes de
 * commentaire (les lignes vides avant ne comptent pas), puis
 * "PROCESSOR interne logique" et "LINK pa la, pb lb".
 * Licence MIT (voir LICENSE). */
#ifndef DSC_H
#define DSC_H

#include <stdio.h>

#define DSC_HOST     10000  /* numero logique de l'hote dans les .dsc */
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

#endif
