/* Ecran virtuel 80 x 25 du moniteur du NCM : voir vscr.c. C89 strict.
 * Licence MIT (voir LICENSE). */
#ifndef VSCR_H
#define VSCR_H

#define VS_W 80
#define VS_H 25

typedef struct {
    char c[VS_H][VS_W];
    int x, y;
    unsigned char dirty[VS_H];
} vscr;

/* Espaces, curseur (0,0), toutes lignes sales. */
void vs_init(vscr *v);
/* 13 : colonne 0 ; 10 : ligne suivante, meme colonne (defile en bas) ;
 * 8 : recule ; 9 : tabulation de 8 ; autre : ecrit, avance, passe a la
 * ligne apres la colonne 79 (defile en bas). */
void vs_put(vscr *v, int ch);
void vs_goto(vscr *v, int x, int y);    /* borne a l'ecran */
void vs_move(vscr *v, int dx, int dy);  /* borne a l'ecran */
void vs_clear_eol(vscr *v);
void vs_clear_eos(vscr *v);
void vs_ins_line(vscr *v);
void vs_del_line(vscr *v);
void vs_ins_char(vscr *v, int ch);
void vs_del_char(vscr *v);
/* Premiere ligne contenant s (casse ignoree), ou -1. */
int  vs_find(const vscr *v, const char *s);
/* Ligne y sans blancs finaux, terminee par 0 ; out >= VS_W + 1 octets. */
void vs_row(const vscr *v, int y, char *out);

#endif
