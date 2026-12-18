/* Comparaison du reseau trouve par pspy au plan d'un fichier .dsc (/d).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef DSCCMP_H
#define DSCCMP_H

#include <stdio.h>
#include "dsc.h"
#include "route.h"

struct tpstats;

/* Compare l'arbre trouve (racine root = T800 de la B004) au plan.
 * Ecrit les lignes "# dsc ..." sur out. Rend le nombre de differences
 * (0 = conforme), ou -1 si le plan est inutilisable (message ecrit). */
int dsccmp(const struct tpstats *root, const dsc_net *n,
           const route_edge *e, int user, FILE *out);

#endif
