/* Relais lien 0 <-> lien n pour le transputer de la carte hote (B004, B008).
 * Licence MIT (voir LICENSE).
 *
 * Sur une B004 cablee comme pour "boot_ncm -l 3", ConfigIn est relie au
 * lien 3 du transputer de la carte ; l'adaptateur du PC (C002/C012) n'atteint
 * que son lien 0. ncmcfg reinitialise donc ce transputer et lui envoie, par
 * le lien 0, ce petit programme qui recopie les octets dans les deux sens.
 *
 * Demarrage par lien (annexe du jeu d'instructions, transputer.net ; TN34) :
 * premier octet n > 1 = longueur, code charge a MemStart puis execute avec
 * Wptr = premier mot libre apres le code, en priorite basse. Le programme
 * est independant de sa position (MemStart differe entre T4 et T8) et de la
 * taille du mot (mint, ldnlp).
 *
 * Programme (W = Wptr) :
 *   ajw 8                  descripteurs (W-1, W-2) hors du code
 *   mint ; sthf            files de processus vides (comme TN34)
 *   mint ; stlf
 *   mint ; stl 1           mots des liens et de l'evenement = NotProcess
 *   9 x (ldl 1 ; ldl 1 ; stnl k), k = 0..8
 *   ldc lenA ; ldlp 8 ; startp     processus B, espace de travail W+8
 * A: ldlp 0 ; mint ; ldnlp 4 ; ldc 1 ; in     lien 0 -> tampon
 *    ldlp 0 ; mint ; ldnlp n ; ldc 1 ; out    tampon -> lien n
 *    j A
 * B: ldlp 0 ; mint ; ldnlp 4+n ; ldc 1 ; in   lien n -> tampon
 *    ldlp 0 ; mint ; ldc 1 ; out              tampon -> lien 0
 *    j B
 * Mots des liens (MOSTNEG + mot k) : sorties 0..3, entrees 4..7, evenement 8. */
#include "relay.h"

/* codes de fonction et d'operation du transputer */
#define F_J      0x0
#define F_LDLP   0x1
#define F_PFIX   0x2
#define F_LDC    0x4
#define F_LDNLP  0x5
#define F_NFIX   0x6
#define F_LDL    0x7
#define F_AJW    0xB
#define F_STL    0xD
#define F_STNL   0xE
#define F_OPR    0xF
#define O_IN     0x07
#define O_OUT    0x0B
#define O_STARTP 0x0D
#define O_STHF   0x18
#define O_STLF   0x1C
#define O_MINT   0x42

typedef struct {
    unsigned char b[64];
    int n;
    int err;
} code;

static void put(code *c, int byte)
{
    if (c->n >= (int)sizeof c->b) { c->err = 1; return; }
    c->b[c->n++] = (unsigned char)byte;
}

/* instruction avec operande, prefixes pfix / nfix si besoin */
static void ins(code *c, int fn, long v)
{
    unsigned long low = ((unsigned long)v) & 15UL;
    if (v >= 16) ins(c, F_PFIX, v >> 4);
    else if (v < 0) ins(c, F_NFIX, (~v) >> 4);
    put(c, (fn << 4) | (int)low);
}

static void opr(code *c, int o) { ins(c, F_OPR, (long)o); }

/* longueur de l'encodage d'une instruction d'operande v */
static int len_of(long v)
{
    code t;
    t.n = 0; t.err = 0;
    ins(&t, F_J, v);
    return t.n;
}

/* boucle : entree d'un octet sur le mot de lien kin, sortie sur kout */
static void loop(code *c, int kin, int kout)
{
    int body, jl;
    c->n = 0; c->err = 0;
    ins(c, F_LDLP, 0); opr(c, O_MINT); ins(c, F_LDNLP, kin); ins(c, F_LDC, 1); opr(c, O_IN);
    ins(c, F_LDLP, 0); opr(c, O_MINT);
    if (kout != 0) ins(c, F_LDNLP, kout);
    ins(c, F_LDC, 1); opr(c, O_OUT);
    body = c->n;
    /* j relatif a l'instruction suivante : -(corps + longueur du j) */
    for (jl = 1; jl <= 3; jl++)
        if (len_of(-(long)(body + jl)) == jl) break;
    ins(c, F_J, -(long)(body + jl));
}

int relay_boot(int link, unsigned char *buf, int max)
{
    code a, b, m;
    int k, i, n;
    if (link < 1 || link > 3 || buf == 0) return -1;
    loop(&a, 4, link);          /* A : lien 0 -> lien n */
    loop(&b, 4 + link, 0);      /* B : lien n -> lien 0 */
    m.n = 0; m.err = 0;
    ins(&m, F_AJW, 8);
    opr(&m, O_MINT); opr(&m, O_STHF);
    opr(&m, O_MINT); opr(&m, O_STLF);
    opr(&m, O_MINT); ins(&m, F_STL, 1);
    for (k = 0; k <= 8; k++) {
        ins(&m, F_LDL, 1); ins(&m, F_LDL, 1); ins(&m, F_STNL, k);
    }
    ins(&m, F_LDC, a.n);        /* startp : decalage de B apres startp = taille de A */
    ins(&m, F_LDLP, 8);
    opr(&m, O_STARTP);
    if (a.err || b.err || m.err) return -1;
    n = m.n + a.n + b.n;
    if (n < 2 || n > 255 || n + 1 > max) return -1;
    buf[0] = (unsigned char)n;
    for (i = 0; i < m.n; i++) buf[1 + i] = m.b[i];
    for (i = 0; i < a.n; i++) buf[1 + m.n + i] = a.b[i];
    for (i = 0; i < b.n; i++) buf[1 + m.n + a.n + i] = b.b[i];
    return n + 1;
}
