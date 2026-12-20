/* Renumerotation pair / impair des liens physiques.
 * Sur le MC2/32, les liens 0 et 2 vont au NCU 0, les liens 1 et 3 au
 * NCU 1 (manuel MultiCluster-2, fig. 4.2 ; voir chan.c) : un lien pair ne
 * peut donc jamais etre relie a un lien impair.
 * Licence MIT (voir LICENSE). */
#ifndef ROUTE_H
#define ROUTE_H

#include "dsc.h"

/* liens PHYSIQUES ; pha = -1 si pa est un hote (idem pb).
 * pont : -1, ou rang du pont (0, 1, 2... dans l'ordre du fichier) pour
 * une arete pair - impair, ou hote - lien impair (voir pont.h). */
typedef struct { int pa, pha, pb, phb, pont; } route_edge;

/* exact = 1 : garder les liens du fichier et seulement verifier ; une
 * arete pair - impair (ou hote - impair) prend un pont, s'il en reste
 * (nponts = nombre de ponts declares par -p).
 * exact = 0 : un fichier deja compatible est garde tel quel ; sinon les
 * liens sont renumerotes, et seule une arete d'hote restee impaire prend
 * un pont.
 * out recoit n->nlink aretes, dans l'ordre du fichier.
 * 0 = ok, -1 = impossible (err nomme le processeur). */
int route_assign(const dsc_net *n, int exact, int nponts, route_edge *out,
                 char *err, int errlen);

#endif
