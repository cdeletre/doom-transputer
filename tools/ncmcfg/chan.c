/* Table des canaux du NCM : (processeur, lien physique) -> (NCU, canal).
 * Licence MIT (voir LICENSE). */
#include "chan.h"

/* Processeur N = 4*slot + p (p = 0..3), slot 0..7.
 * Source : notes §17.3 (fig. 4.2 manuel MC2) -- g(1..6) deduits :
 * seuls g(0) = 0 et g(7) = 13 sont lus sur la figure ; le reste suit
 * la regle +1, +3 en alternance (0,1,4,5,8,9,12,13), DEDUIT. */
static const int g[8] = { 0, 1, 4, 5, 8, 9, 12, 13 };

#define SPECIAL_BASE 1100 /* 1100, 1200 .. 1800 : 8 processeurs speciaux */
#define SPECIAL_PAS   100
#define SPECIAL_NB      8

int chan_of(int proc, int plink, int *ncu, int *chan)
{
    if (plink < 0 || plink > 3) return -1;
    if (proc >= 0 && proc <= 31) {
        /* NCU = parite du lien physique ; canal = 16*p + g[slot]
         * + 2*(plink/2) (notes §17.3) */
        *ncu = plink % 2;
        *chan = 16 * (proc % 4) + g[proc / 4] + 2 * (plink / 2);
        return 0;
    }
    if (proc >= SPECIAL_BASE && proc <= SPECIAL_BASE + SPECIAL_PAS * (SPECIAL_NB - 1)
        && (proc - SPECIAL_BASE) % SPECIAL_PAS == 0) {
        /* Processeurs speciaux S = 1100 + 100*k : canal 72 + 2*k
         * + plink/2. Source : notes §18.5 (par-ncm p. 128) -- en
         * desaccord avec §17.3 pour la GDS-II ; on suit §18.5. */
        *ncu = plink % 2;
        *chan = 72 + 2 * ((proc - SPECIAL_BASE) / SPECIAL_PAS) + plink / 2;
        return 0;
    }
    return -1;
}

/* Utilisateurs 1..8 : NCU 0, canal 63 + user (par-ncm p. 133). */
int chan_user(int user, int *ncu, int *chan)
{
    if (user < 1 || user > 8) return -1;
    *ncu = 0;
    *chan = 63 + user;
    return 0;
}

/* Recherche exhaustive : la table est petite (160 canaux). */
int chan_inv(int ncu, int chan, int *proc, int *plink)
{
    int i, l, u, n, c;
    for (u = 1; u <= 8; u++)
        if (chan_user(u, &n, &c) == 0 && n == ncu && c == chan) {
            *proc = u;
            *plink = 0;
            return 1;
        }
    for (i = 0; i < 40; i++) {
        int p = i < 32 ? i : SPECIAL_BASE + SPECIAL_PAS * (i - 32);
        for (l = 0; l < 4; l++)
            if (chan_of(p, l, &n, &c) == 0 && n == ncu && c == chan) {
                *proc = p;
                *plink = l;
                return 0;
            }
    }
    return -1;
}
