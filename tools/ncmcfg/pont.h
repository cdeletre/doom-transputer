/* Ponts entre le NCU pair (0) et le NCU impair (1) : option -p.
 *
 * Un pont est un cable entre un canal libre du NCU 0 et un canal libre du
 * NCU 1 (par exemple StExE4 <-> StExO4, canaux 88-95 des deux NCU, notes
 * §18.32). Une liaison entre un lien pair (NCU 0) et un lien impair
 * (NCU 1) devient possible : NCU 0 relie le canal du lien pair au canal
 * pair du pont, NCU 1 relie le canal impair du pont au canal du lien
 * impair. Le NCM ne connait pas ces cables : ncmcfg les decrit lui-meme.
 *
 * Syntaxe : elements separes par des virgules, chacun "e[-e2][:o[-o2]]".
 * e..e2 = canaux du NCU 0, o..o2 = canaux du NCU 1 (memes longueurs ;
 * plage descendante permise). Sans ":o", o = e. Exemples : 88-95,
 * 88-95:95-88, 66:64,67:65.
 * Licence MIT (voir LICENSE). */
#ifndef NCMCFG_PONT_H
#define NCMCFG_PONT_H

#define PONT_MAX   16
#define PONT_TEXTE (PONT_MAX * 6 + 1)   /* "95:95," x 16 */

typedef struct {
    int n;
    int e[PONT_MAX];    /* canal du NCU 0 */
    int o[PONT_MAX];    /* canal du NCU 1 */
} pont_set;

/* 0 = ok ; -1 = erreur (message dans err). Refuse un canal hors de
 * 0..95, un canal d'un processeur 0..31 (toujours cable), un canal pris
 * deux fois, plus de PONT_MAX ponts. */
int pont_parse(const char *s, pont_set *p, char *err, int errlen);

/* Forme developpee "e:o,e:o,..." (vide si aucun pont). buf : PONT_TEXTE. */
void pont_texte(const pont_set *p, char *buf);

/* Indice du pont dont le canal (ncu, chan) est un bout, ou -1. */
int pont_de(const pont_set *p, int ncu, int chan);

#endif
