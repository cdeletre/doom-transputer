/* Du fichier .dsc aux commandes du NCM : connexions (11) et processeurs
 * a reserver (17). Licence MIT (voir LICENSE). */
#ifndef NCMCFG_PLAN_H
#define NCMCFG_PLAN_H

#include <stdio.h>
#include "dsc.h"
#include "ncm.h"
#include "route.h"

typedef struct {
    int nconn; ncm_conn conn[DSC_MAXLINK];
    int nalloc; int alloc[DSC_MAXPROC];   /* processeurs 0..31 reserves */
    int nspecial; int special[8];         /* speciaux 1100..1800, jamais envoyes */
    route_edge edge[DSC_MAXLINK]; int nedge;
} ncm_plan;

/* 0 = ok, -1 = erreur (message dans err) */
int plan_build(const dsc_net *n, int user, int exact, ncm_plan *p,
               char *err, int errlen);
/* renumerotation, NCU 0, NCU 1, reserves */
void plan_print(FILE *f, const dsc_net *n, const ncm_plan *p);

#endif
