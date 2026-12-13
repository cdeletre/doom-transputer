/* Renumerotation pair / impair des liens physiques.
 * Sur le MC2/32, les liens 0 et 2 vont au NCU 0, les liens 1 et 3 au
 * NCU 1 (manuel MultiCluster-2, fig. 4.2 ; voir chan.c) : un lien pair ne
 * peut donc jamais etre relie a un lien impair.
 * Licence MIT (voir LICENSE). */
#ifndef ROUTE_H
#define ROUTE_H

#include "dsc.h"

/* liens PHYSIQUES ; pha = -1 si pa == DSC_HOST (idem pb) */
typedef struct { int pa, pha, pb, phb; } route_edge;

/* exact = 1 : garder les liens du fichier et seulement verifier.
 * out recoit n->nlink aretes, dans l'ordre du fichier.
 * 0 = ok, -1 = impossible (err nomme le processeur). */
int route_assign(const dsc_net *n, int exact, route_edge *out,
                 char *err, int errlen);

#endif
