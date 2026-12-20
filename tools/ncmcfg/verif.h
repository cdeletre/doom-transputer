/* Lecture des ecrans S du moniteur du NCM et comparaison au plan.
 * Licence MIT (voir LICENSE). */
#ifndef NCMCFG_VERIF_H
#define NCMCFG_VERIF_H

#include <stdio.h>
#include "ncmlink.h"
#include "vscr.h"
#include "plan.h"

#define VF_OK 0
#define VF_ETIMEOUT (-1)
#define VF_EIO (-3)
#define VF_EPAGE (-4)
#define VF_EINT (-5)

/* level 0 lien, 1 reset ; kind '=' (<>), '>' (->), '!' (== ; b = -1 si
 * non numerique) */
typedef struct { int ncu, level, a, b; char kind; } vf_pair;
typedef struct {
    int npair; vf_pair pair[512]; int npage;
    int nncu_pages; int ncu_pages[64];   /* NCU distincts des en-tetes lus */
} vf_state;
typedef struct { int missing, extra, oneway, error;      /* niveau lien */
                 int rmissing, rextra, roneway, rerror;  /* niveau reset */
                 int npairs, nncu; } vf_diff;

/* Ajoute les paires de la page affichee : VF_OK ou VF_EPAGE. */
int  vf_parse_page(const vscr *v, vf_state *s);
/* Envoie 13, 'S', 'Q' seulement. Silences comptes sans horloge. */
int  vf_read(ncm_link *l, vscr *v, long timeout_ms, vf_state *s);
/* Rend missing + extra + oneway + error (niveau lien). */
int  vf_compare(FILE *f, const vf_state *s, const ncm_plan *p, vf_diff *d);

/* Ecrit les paires <> du niveau lien en .dsc (liens physiques, a rejouer
 * avec -x). ponts (NULL ou -p) : une paire du NCU 0 qui touche e[k] et une
 * paire du NCU 1 qui touche o[k] redonnent une seule liaison ; les
 * liaisons pontees sont ecrites en dernier, dans l'ordre des ponts, pour
 * qu'un renvoi avec -x -p reprenne les memes ponts. *untranslated compte
 * les paires mises en commentaire (une moitie de pont seule comprise).
 * 0 / -1 (erreur d'ecriture). */
int  vf_write_dsc(FILE *f, const vf_state *s, const pont_set *ponts,
                  int *untranslated);

#endif
