/* Table des canaux du NCM : (processeur, lien physique) -> (NCU, canal).
 * Licence MIT (voir LICENSE). */
#ifndef CHAN_H
#define CHAN_H

/* proc = numero logique (0..31, ou 1100..1800 par pas de 100),
 * plink = lien PHYSIQUE 0..3.
 * 0 = ok ; -1 = processeur inconnu sur un MC2/32 (ou lien invalide). */
int chan_of(int proc, int plink, int *ncu, int *chan);

/* utilisateur 1..8 -> NCU 0, canal 63 + user (par-ncm p. 133). 0 / -1. */
int chan_user(int user, int *ncu, int *chan);

/* inverse de chan_of / chan_user. 0 : processeur (0..31 ou 1100..1800)
 * et lien physique ; 1 : entree utilisateur, *proc = 1..8 (*plink = 0) ;
 * -1 : canal inconnu. */
int chan_inv(int ncu, int chan, int *proc, int *plink);

#endif
