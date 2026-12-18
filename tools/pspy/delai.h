/* Delai minimal garanti avec une horloge a gros pas (clock() sous DOS :
 * le compteur BIOS ne bouge que toutes les 55 ms). Fonction pure : l'appelant
 * fournit la valeur de clock() ; testable sous Linux avec une horloge simulee.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef PSPY_DELAI_H
#define PSPY_DELAI_H

typedef struct {
    long cps;     /* unites de clock() par seconde (CLOCKS_PER_SEC) */
    long ticks;   /* duree a attendre, en unites de clock() */
    long t0;      /* valeur de clock() au front de synchronisation */
    int  synchro; /* 1 une fois le front vu */
} delai;

/* ms >= 0 millisecondes a attendre au moins */
void delai_init(delai *d, long ms, long cps);
/* 1 quand au moins ms millisecondes reelles se sont ecoulees depuis
 * delai_init. now = clock(). Le premier appel doit suivre delai_init de
 * pres. On attend d'abord un changement de clock() (front : t0 est alors
 * l'heure exacte de l'horloge), puis ms ; la garantie ne depend donc pas du
 * pas de l'horloge. Si now recule (minuit), on resynchronise. */
int delai_fini(delai *d, long now);
#endif
