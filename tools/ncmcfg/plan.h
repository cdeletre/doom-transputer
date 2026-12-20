/* Du fichier .dsc aux commandes du NCM : connexions (11) et processeurs
 * a reserver (17). Licence MIT (voir LICENSE). */
#ifndef NCMCFG_PLAN_H
#define NCMCFG_PLAN_H

#include <stdio.h>
#include "dsc.h"
#include "ncm.h"
#include "route.h"
#include "pont.h"

typedef struct {
    int nconn; ncm_conn conn[DSC_MAXLINK + PONT_MAX];  /* + 1 par pont */
    int nalloc; int alloc[DSC_MAXPROC];   /* processeurs 0..31 reserves */
    int nspecial; int special[8];         /* speciaux 1100..1800, jamais envoyes */
    route_edge edge[DSC_MAXLINK]; int nedge;
    pont_set ponts;                       /* ponts declares (-p) */
} ncm_plan;

/* ponts : NULL ou ponts declares par -p (voir pont.h). Une liaison qui
 * passe par le pont k donne deux connexions : NCU 0, canal pair <> e[k] ;
 * NCU 1, o[k] <> canal impair. Un canal de pont pris par une extremite du
 * fichier est refuse, que le pont serve ou non.
 * 0 = ok, -1 = erreur (message dans err) */
int plan_build(const dsc_net *n, int user, int exact, const pont_set *ponts,
               ncm_plan *p, char *err, int errlen);
/* renumerotation, NCU 0, NCU 1, reserves */
void plan_print(FILE *f, const dsc_net *n, const ncm_plan *p);

#endif
