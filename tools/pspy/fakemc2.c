/* Faux MC2 au niveau du protocole : voir fakemc2.h.
 *
 * Chaque noeud est un automate d'octets, sans emulation du jeu
 * d'instructions :
 * - en attente de boot : peek, poke, sonde (BOOTSTRING), chargeur boot.h ;
 * - type32 (occam/type32.occ de philpem/INMOS-ispy) : lit 1 + 256 octets
 *   sur son lien de boot, rend 6(INT16)::stats, puis START ;
 * - check32 (occam/check32.occ) : routeur de protocol.txt (chemin, mode
 *   brut, arret, LSPEED), sondes de ses 3 autres liens, retour des paquets
 *   vers son lien de boot, reponse a une sonde par son numero ;
 * - programme temoin de pspy (spec, "Programme temoin") : lit 24 octets
 *   sur son lien de boot, y repond FF, session, 00, puis START ;
 * - autre code : ne lit plus rien.
 * Une sortie d'octet qui n'est lue par personne (lien vide, coupe, voisin
 * qui ne lit pas ce lien) bloque le processus occam qui l'envoie : le faux
 * le note (cbloque, obloque, pbloque) au lieu de bloquer.
 * Journal 0xC0 (fichier d'etat, lignes "c0") : chaque ecriture dans le
 * registre d'un noeud, avec la date virtuelle, le paquet iserver qui l'a
 * apportee en mode brut et son segment de 32 octets (pass.packet de
 * check32.occ, size.segment), puis la date de l'octet suivant recu par ce
 * noeud.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"
#include "route.h"
#include "fakemc2.h"
#include "checklib.h"

/* Codes connus, compares octet par octet au code charge. Renommes pour
 * ne pas doubler les variables de check.c dans pspy_sim. */
#include "boot.h"
#define type32_code fake_type32_code
#include "type32.h"
#undef type32_code
#define check32_code fake_check32_code
#include "check32.h"
#undef check32_code

#define MAXN    (DSC_MAXPROC + 1)
#define MAXCUT  32
#define MAXMEM  16
#define MAXZONE 4               /* zones mem= / bloque= par noeud */
#define MAXRQ   65536
#define MAXLOG  256
#define MAXC0   8192            /* ecritures 0xC0 journalisees */
#define MAXPROF 1000            /* profondeur maxi d'un octet de proche en proche */
#define QMAX    1024            /* octets en attente sur un lien d'un routeur */
#define REG_C0  0x000000C0UL
#define REG_SS  0x00000000UL
#define RESET_MS 10             /* modele H3 : duree mini avant le 0 final */
#define LINK_TIMEOUT_MS 256     /* check32.occ : LINK.TIMEOUT = 4000 x 64 us */
#define NVITESSE 257            /* type32.occ : 1 octet puis [256]BYTE */
#define SPECIAL_LEN1 0xB117U    /* check32.occ : debut d'une sonde (17 B1) */
#define SEGMENT 32              /* check32.occ : size.segment de pass.packet */

#define PEER_NONE (-1)
#define PEER_HOST (-2)

/* check32.occ, tag[1] (mode) et tag[3] */
#define PASSING 0
#define BOOTING 1
#define SPECIAL 1

/* Sonde de check32.occ (lignes 166-179) : longueur 23, code jusqu'a START
 * (21 octets), puis 2 octets de donnees ($02, thischan). */
static const unsigned char SONDE[23] = {
    0x17, 0xB1, 0xD1, 0x24, 0xF2, 0x21, 0xFC, 0x24, 0xF2, 0x21, 0xF8,
    0xF0, 0x60, 0x5C, 0x2A, 0x2A, 0x2A, 0x4A, 0xFF, 0x21, 0x2F, 0xFF,
    0x02 };
#define SONDE_CODE 21

/* Programme temoin de pspy (spec, "Programme temoin"), sans l'octet de
 * longueur 0x20. Les octets TEMOIN_H et TEMOIN_L (2h 2l, chiffres de la
 * session) ne sont pas compares. */
static const unsigned char TEMOIN[32] = {
    0x21, 0xB0, 0xD1, 0x24, 0xF2, 0x21, 0xF8, 0x24, 0xF2, 0x21, 0xFC,
    0xF0, 0xD2, 0x14, 0x72, 0x21, 0x48, 0xF7, 0x20, 0x20, 0x2F, 0x4F,
    0xDA, 0x1A, 0x72, 0x60, 0x5C, 0x43, 0xFB, 0x21, 0x2F, 0xFF };
#define TEMOIN_H 18
#define TEMOIN_L 19
#define TEMOIN_IN 24            /* ldc 24 ; in : la sonde d'un routeur */

enum { I_SONDE, I_PAQUETS, I_MORT };            /* lien d'un routeur */
enum { P_ENTETE, P_AVALE, P_ATTEND, P_DONNEES }; /* paquet entrant */
enum { C_LEN, C_DONNEES, C_TAG, C_CHEMIN };      /* processus COMMAND */

/* Un lien autre que le lien de boot d'un routeur : handle.boot (sonde)
 * puis boucle des paquets de retour. */
typedef struct {
    int mode;
    int count;                  /* handle.boot : octets recus */
    unsigned char b[8];         /* handle.boot : buffer[(count+4)\8] */
    int ph, nh;
    unsigned char h[2];         /* longueur du paquet entrant */
    long reste;
    unsigned char q[QMAX];      /* octets recus pas encore traites */
    int qh, qt;
} lien_in;

typedef struct {
    int nid;
    unsigned char rid[4];       /* COMMAND ? myid; myid */
    int parti;                  /* numero recu : PAR lance */
    int cst, cn, cbloque;       /* processus COMMAND (lien de boot) */
    unsigned char cb[3];
    long creste;
    unsigned char tag[4];       /* 0 scratch, 1 mode, 2 chemin, 3 special */
    int cpaq;                   /* mode brut : numero du paquet en cours */
    long cpos;                  /* mode brut : octets deja passes */
    lien_in in[4];
    int pbloque[4];             /* processus de sonde bloque sur ce lien */
    int owner;                  /* lien qui tient la sortie vers le boot */
    int obloque;                /* sortie vers le lien de boot bloquee */
    int pompe;
} routeur;

typedef struct {
    int logical;
    int state, id, bootlink;
    int peer[4], peerlink[4];   /* noeud voisin et son lien ; PEER_* */
    int sansreg;
    int resets;
    int gen;                    /* change a chaque changement de programme */
    /* automate de boot */
    int cmd;                    /* -1 repos, 0 poke, 1 peek, n>=2 code */
    int have, need;
    unsigned char buf[256];
    /* chargeur boot.h : 4 mots de parametres puis CodeSize octets */
    int ld, ldn;
    unsigned char ldpar[16];
    unsigned long ldsize, ldpos;
    int mt, mc;                 /* le code suit encore type32 / check32 */
    /* type32 */
    int tvit;
    /* temoin : octets lus */
    int tlu;
    /* check32 */
    routeur r;
    /* registre 0xC0 / 0x0 : derniere valeur et date d'ecriture */
    unsigned long regv;
    long regt;
    int c0der;                  /* entree du journal 0xC0 sans suivant, -1 */
    struct { unsigned long a, v; } mem[MAXMEM];
    int nmem;
    /* zones de memoire (options mem= et bloque=) : [a, a+t), reelle sur
     * r octets (repliement), mots alloues ; bloque : un acces arrete le
     * noeud (bus qui ne repond pas) */
    struct { unsigned long a, t, r; unsigned long *mot; int bloque; }
        zone[MAXZONE];
    int nzone;
    unsigned long colle;        /* bits colles a 0 dans les zones */
} node;

struct fake_mc2 {
    int nn;                     /* noeuds ; le dernier est la racine */
    node n[MAXN];
    int root;                   /* indice de la racine */
    int ulink;                  /* lien racine vers l'entree u */
    long now;                   /* ms virtuelles */
    int c0writes;
    int prof;                   /* profondeur de l'octet en cours */
    unsigned char rq[MAXRQ];    /* sortie vers l'hote */
    int rqh, rqt;
    char etat[256];
    int nlog;
    struct { int logical, id; } log[MAXLOG];
    /* journal 0xC0 ; paquet et segment de l'octet en cours (-1 : venu
     * d'ailleurs que d'un routeur en mode brut) */
    int npaq, paquet, segment;
    int nc0;
    struct { int logical; long t; unsigned long v; int paquet, segment;
             long suivant; } c0[MAXC0];
};

static int deliver_byte(fake_mc2 *f, int i, int link, unsigned char b);

static void seterr(char *err, int len, const char *m)
{
    if (err && len > 0) { strncpy(err, m, (size_t)len - 1); err[len - 1] = 0; }
}

static int find(const fake_mc2 *f, int logical)
{
    int i;
    for (i = 0; i < f->nn; i++)
        if (f->n[i].logical == logical) return i;
    return -1;
}

static void idle(node *x)
{
    x->cmd = -1; x->have = 0; x->need = 0;
}

/* Fin du programme en cours (reset, arret, nouveau code). */
static void stop_prog(node *x)
{
    idle(x);
    x->ld = 0; x->ldn = 0;
    x->tvit = 0;
    x->tlu = 0;
    memset(&x->r, 0, sizeof x->r);
    x->r.owner = -1;
    x->gen++;
}

static void do_reset(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    if (f->nlog < MAXLOG) {
        f->log[f->nlog].logical = x->logical;
        f->log[f->nlog].id = x->id;
        f->nlog++;
    }
    x->resets++;
    stop_prog(x);
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    x->regv = 0;
    x->regt = f->now;
}

/* Ecriture d'un mot dans le registre de reset d'un noeud (modele H3 :
 * 1<<l puis 0 au moins 10 ms plus tard remet a zero le voisin du lien l).
 * Seul l'automate de boot (noeud en attente) y arrive : c'est la seule
 * facon d'ecrire en memoire par un lien ; un routeur n'execute pas de
 * poke. La racine ne fait que compter. */
static void reg_c0(fake_mc2 *f, int i, unsigned long v)
{
    node *x = &f->n[i];
    if (i == f->root) { f->c0writes++; return; }
    if (f->nc0 < MAXC0) {
        f->c0[f->nc0].logical = x->logical;
        f->c0[f->nc0].t = f->now;
        f->c0[f->nc0].v = v;
        f->c0[f->nc0].paquet = f->paquet;
        f->c0[f->nc0].segment = f->segment;
        f->c0[f->nc0].suivant = -1;
        x->c0der = f->nc0++;
    }
    if (x->sansreg) return;
    if (v == 0 && x->regv != 0 && f->now - x->regt >= RESET_MS) {
        int l;
        for (l = 0; l < 4; l++)
            if (x->regv == (1UL << l)) {
                int p = x->peer[l];
                if (p >= 0 && p != f->root) do_reset(f, p);
            }
    }
    x->regv = v;
    x->regt = f->now;
}

/* Reset du sous-systeme : poke 1 puis poke 0 a l'adresse 0 de la racine. */
static void reg_ss(fake_mc2 *f, unsigned long v)
{
    node *x = &f->n[f->root];
    if (v == 0 && x->regv == 1) {
        int p = x->peer[f->ulink];
        if (p >= 0) do_reset(f, p);
    }
    x->regv = v;
    x->regt = f->now;
}

/* Un octet sort du noeud i par son lien link. Rend 1 s'il est lu par le
 * voisin (ou par l'hote), 0 si personne ne le lit. */
static int out_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    int p;
    if (link < 0 || link > 3) return 0;
    p = f->n[i].peer[link];
    if (p == PEER_HOST) {
        if (f->rqt == MAXRQ && f->rqh > 0) {
            memmove(f->rq, f->rq + f->rqh, (size_t)(f->rqt - f->rqh));
            f->rqt -= f->rqh;
            f->rqh = 0;
        }
        if (f->rqt == MAXRQ) return 0;
        f->rq[f->rqt++] = b;
        return 1;
    }
    if (p < 0) return 0;                /* lien vide ou coupe */
    return deliver_byte(f, p, f->n[i].peerlink[link], b);
}

static unsigned long le32(const unsigned char *b)
{
    return (unsigned long)b[0] | ((unsigned long)b[1] << 8)
         | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}

/* Zone qui contient l'adresse a, ou -1. */
static int zone_de(const node *x, unsigned long a)
{
    int k;
    for (k = 0; k < x->nzone; k++)
        if (a >= x->zone[k].a && a - x->zone[k].a < x->zone[k].t) return k;
    return -1;
}

static unsigned long mem_get(const node *x, unsigned long a)
{
    int k = zone_de(x, a);
    if (k >= 0)
        return x->zone[k].mot[((a - x->zone[k].a) % x->zone[k].r) / 4];
    for (k = 0; k < x->nmem; k++)
        if (x->mem[k].a == a) return x->mem[k].v;
    return 0;
}

static void mem_put(node *x, unsigned long a, unsigned long v)
{
    int k = zone_de(x, a);
    if (k >= 0) {
        x->zone[k].mot[((a - x->zone[k].a) % x->zone[k].r) / 4] =
            v & 0xFFFFFFFFUL & ~x->colle;
        return;
    }
    for (k = 0; k < x->nmem; k++)
        if (x->mem[k].a == a) { x->mem[k].v = v; return; }
    if (x->nmem < MAXMEM) {
        x->mem[x->nmem].a = a;
        x->mem[x->nmem].v = v;
        x->nmem++;
    }
}

/* ---- type32 ---- */

/* Valeurs du faux : type (codes de checklib.occ), MHz, compteur de
 * vitesse du lien (256e6 / compteur octets/s). */
static void stats(const fake_mc2 *f, int i, int *type, int *mhz, int *cpt)
{
    int lg = f->n[i].logical;
    *type = T800D; *mhz = 25; *cpt = 142;
    if (i == f->root) { *mhz = 20; *cpt = 147; }
    else if (lg == 1100 || lg == 1200 || lg == 1300) *type = T_805;
    else if (lg == 1400) *mhz = 30;
}

/* type32.occ : in ? b ; in ? [256]BYTE ; out ! 6(INT16)::stats ; START */
static int type_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    node *x = &f->n[i];
    unsigned char s[8];
    int type, mhz, cpt, bl = x->bootlink, k, g = x->gen;
    (void)b;
    if (link != bl || x->tvit >= NVITESSE) return 0;
    if (++x->tvit < NVITESSE) return 1;
    stats(f, i, &type, &mhz, &cpt);
    s[0] = 6; s[1] = 0;
    s[2] = (unsigned char)(type & 0xFF);
    s[3] = (unsigned char)((type >> 8) & 0xFF);
    s[4] = (unsigned char)mhz;
    s[5] = (unsigned char)bl;
    s[6] = (unsigned char)(cpt & 0xFF);
    s[7] = (unsigned char)((cpt >> 8) & 0xFF);
    for (k = 0; k < 8; k++)
        if (!out_byte(f, i, bl, s[k]) || x->gen != g) return 1; /* bloque */
    stop_prog(x);                       /* OPR $1FF : attente de boot */
    x->state = FAKE_ATTENTE;
    return 1;
}

/* ---- temoin de pspy ---- */

/* ldlp 4 ; ldl 2 ; ldc 24 ; in sur le lien de boot (rev), puis out de 3
 * octets du mot #sessFF par ce meme lien, puis START. Une sortie que
 * personne ne lit bloque le temoin (il ne lit plus rien). */
static int temoin_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    node *x = &f->n[i];
    unsigned char s[3];
    int bl = x->bootlink, k, g = x->gen;
    (void)b;
    if (link != bl || x->tlu >= TEMOIN_IN) return 0;
    if (++x->tlu < TEMOIN_IN) return 1;
    s[0] = 0xFF;
    s[1] = (unsigned char)((x->id >> 8) & 0xFF);
    s[2] = 0;
    for (k = 0; k < 3; k++)
        if (!out_byte(f, i, bl, s[k]) || x->gen != g) return 1; /* bloque */
    stop_prog(x);                       /* START : attente de boot */
    x->state = FAKE_ATTENTE;
    x->id = -1;
    return 1;
}

/* ---- check32 ---- */

/* tag[] n'est pas initialise par check32.occ (sauf tag[1]) : sa valeur
 * avant le premier chemin depend de la memoire du transputer. Le faux
 * prend 0 : NEXT = lien 0. */
static void routeur_init(node *x)
{
    memset(&x->r, 0, sizeof x->r);
    x->r.owner = -1;
    x->r.tag[1] = PASSING;
    x->id = -1;
}

/* Sortie vers le lien de boot (processus "outgoing lines"). Rend 0 si
 * bloquee ou si le noeud a change de programme pendant l'envoi. */
static int ret_out(fake_mc2 *f, int i, unsigned char b)
{
    node *x = &f->n[i];
    int g = x->gen, ok;
    if (x->r.obloque) return 0;
    ok = out_byte(f, i, x->bootlink, b);
    if (x->gen != g) return 0;
    if (!ok) x->r.obloque = 1;
    return ok;
}

/* Sortie vers NEXT = OUTPUT[tag[2]] (processus COMMAND). */
static int cmd_out(fake_mc2 *f, int i, unsigned char b)
{
    node *x = &f->n[i];
    int g = x->gen, ok;
    if (x->r.cbloque) return 0;
    ok = out_byte(f, i, x->r.tag[2], b);
    if (x->gen != g) return 0;
    if (!ok) x->r.cbloque = 1;
    return ok;
}

/* link.reply ! qTXXX puis BOOT ! myid; (BYTE thischan) */
static void reponse_id(fake_mc2 *f, int i, int L)
{
    node *x = &f->n[i];
    unsigned char s[3];
    int k, g = x->gen;
    if (x->r.pbloque[L]) {              /* link.reply ! ne passe jamais */
        x->r.in[L].mode = I_MORT;
        return;
    }
    s[0] = (unsigned char)(x->id & 0xFF);
    s[1] = (unsigned char)((x->id >> 8) & 0xFF);
    s[2] = (unsigned char)L;
    for (k = 0; k < 3; k++) {
        int ok = out_byte(f, i, L, s[k]);
        if (x->gen != g) return;
        if (!ok) { x->r.pbloque[L] = 1; return; }
    }
}

/* Paquets de retour des 3 liens vers le lien de boot. Un lien qui attend
 * la sortie (tenue par un autre lien) garde ses octets dans sa file. */
static void pompe(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    routeur *r = &x->r;
    int g = x->gen, bl = x->bootlink, progres, k;
    if (r->pompe) return;
    r->pompe = 1;
    do {
        progres = 0;
        for (k = 1; k < 4 && x->gen == g; k++) {
            int L = (bl + k) % 4;
            lien_in *e = &r->in[L];
            while (x->gen == g && e->mode == I_PAQUETS) {
                unsigned char b;
                if (e->ph == P_ATTEND) {
                    unsigned len = e->h[0] | ((unsigned)e->h[1] << 8);
                    if (r->owner >= 0 && r->owner != L) break;
                    progres = 1;
                    r->owner = L;
                    e->reste = (long)len;
                    e->ph = len > 0 ? P_DONNEES : P_ENTETE;
                    if (len == 0) r->owner = -1;
                    if (!ret_out(f, i, e->h[0]) || !ret_out(f, i, e->h[1]))
                        if (x->gen != g) break;
                    continue;
                }
                if (e->qh == e->qt) break;
                b = e->q[e->qh++];
                if (e->qh == e->qt) e->qh = e->qt = 0;
                progres = 1;
                switch (e->ph) {
                case P_ENTETE:
                    e->h[e->nh++] = b;
                    if (e->nh == 2) {
                        e->nh = 0;
                        if ((e->h[0] | ((unsigned)e->h[1] << 8)) == SPECIAL_LEN1) {
                            e->ph = P_AVALE;
                            e->reste = 22;
                        } else e->ph = P_ATTEND;
                    }
                    break;
                case P_AVALE:           /* swallow bootstrap */
                    if (--e->reste == 0) {
                        e->ph = P_ENTETE;
                        reponse_id(f, i, L);
                    }
                    break;
                default:                /* P_DONNEES */
                    if (--e->reste == 0) { e->ph = P_ENTETE; r->owner = -1; }
                    ret_out(f, i, b);
                    break;
                }
            }
        }
    } while (progres && x->gen == g);
    if (x->gen == g) r->pompe = 0;
}

/* Octet sur un lien autre que le lien de boot d'un routeur demarre. */
static int in_byte(fake_mc2 *f, int i, int L, unsigned char b)
{
    lien_in *e = &f->n[i].r.in[L];
    if (e->mode == I_SONDE) {
        e->b[(e->count + 4) % 8] = b;
        e->count++;
        return 1;
    }
    if (e->mode != I_PAQUETS) return 0;
    if (e->qt == QMAX) {
        if (e->qh == 0) return 0;
        memmove(e->q, e->q + e->qh, (size_t)(e->qt - e->qh));
        e->qt -= e->qh;
        e->qh = 0;
    }
    e->q[e->qt++] = b;
    pompe(f, i);
    return 1;
}

/* Fin de handle.boot sur le lien L : resultat selon le nombre d'octets
 * recus pendant LINK.TIMEOUT (check32.occ, lignes 241-282). */
static void resultat_sonde(fake_mc2 *f, int i, int L)
{
    static const unsigned char q[5] = { qTXXX, qC4, qT16, qTXXX, qT32 };
    node *x = &f->n[i];
    lien_in *e = &x->r.in[L];
    unsigned char *bf = e->b, p[5];
    int c = e->count, n, k, g = x->gen;
    e->mode = I_PAQUETS;
    e->ph = P_ENTETE;
    e->nh = 0;
    if (c == 3) {                       /* routeur deja demarre */
        bf[3] = qTXXX;
        bf[7] = (unsigned char)L;
        memcpy(p, bf + 3, 5);
        n = 5;
    } else if (c == 24) {               /* moi-meme */
        bf[2] = qTXXX;
        bf[4] = (unsigned char)L;
        memcpy(p, bf + 2, 3);
        n = 3;
    } else if (c == 1) {                /* WHILE TRUE SKIP : plus rien */
        e->mode = I_MORT;
        return;
    } else {
        if (bf[4] != 0xAA || bf[5] != 0xAA) c = 0;
        if (c > 4) {                    /* indice hors de [5]BYTE : STOP */
            e->mode = I_MORT;
            return;
        }
        p[0] = q[c];
        p[1] = (unsigned char)L;
        n = 2;
    }
    if (!ret_out(f, i, (unsigned char)n) || !ret_out(f, i, 0)) return;
    for (k = 0; k < n && x->gen == g; k++)
        if (!ret_out(f, i, p[k])) return;
}

/* Numero recu : PAR des 3 liens (sonde puis paquets) et de COMMAND. */
static void routeur_demarre(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    int g = x->gen, bl = x->bootlink, k, j;
    x->r.parti = 1;
    for (k = 1; k < 4; k++) {
        lien_in *e = &x->r.in[(bl + k) % 4];
        memset(e, 0, sizeof *e);
        e->mode = I_SONDE;
    }
    for (k = 1; k < 4; k++) {           /* BOOT ! bootstring; thischan */
        int L = (bl + k) % 4;
        for (j = 0; j < 24; j++) {
            int ok = out_byte(f, i, L, j < 23 ? SONDE[j] : (unsigned char)L);
            if (x->gen != g) return;
            if (!ok) { x->r.pbloque[L] = 1; break; }
        }
    }
    f->now += LINK_TIMEOUT_MS;
    for (k = 1; k < 4; k++) {
        if (x->gen != g) return;
        resultat_sonde(f, i, (bl + k) % 4);
    }
    if (x->gen == g) pompe(f, i);
}

/* Arret : RESETCH des 3 autres liens puis OPR #1FF. Le noeud attend un
 * boot sur n'importe quel lien ; on garde son lien de boot. */
static void arret(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    (void)f;
    stop_prog(x);
    x->state = FAKE_ATTENTE;
    x->id = -1;
}

static long s16(const unsigned char *b)
{
    long v = (long)b[0] | ((long)b[1] << 8);
    return v >= 0x8000L ? v - 0x10000L : v;
}

/* Processus "stuff from root" de check32.occ : octet du lien de boot. */
static int cmd_byte(fake_mc2 *f, int i, unsigned char b)
{
    node *x = &f->n[i];
    routeur *r = &x->r;
    long v;
    int k;
    if (r->cbloque) return 0;
    switch (r->cst) {
    case C_LEN:
        r->cb[r->cn++] = b;
        if (r->cn < 2) return 1;
        r->cn = 0;
        v = s16(r->cb);
        if (v == -1) { r->cst = C_TAG; return 1; }  /* ESCAPE */
        /* pass.packet(COMMAND, NEXT, length, tag[1]) */
        if (v > 0) { r->cst = C_DONNEES; r->creste = v; }
        if (v > 0 && r->tag[1] == BOOTING) { r->cpaq = ++f->npaq; r->cpos = 0; }
        if (r->tag[1] == PASSING)
            if (cmd_out(f, i, r->cb[0])) cmd_out(f, i, r->cb[1]);
        return 1;
    case C_DONNEES:
        if (--r->creste == 0) r->cst = C_LEN;
        if (r->tag[1] == BOOTING) {     /* journal 0xC0 : paquet, segment */
            int pq = f->paquet, sg = f->segment;
            f->paquet = r->cpaq;
            f->segment = (int)(r->cpos++ / SEGMENT);
            cmd_out(f, i, b);
            f->paquet = pq;
            f->segment = sg;
        } else
            cmd_out(f, i, b);
        return 1;
    case C_TAG:
        r->tag[0] = b;
        r->cst = C_LEN;
        if (b == TAG_SETPATH) { r->cst = C_CHEMIN; r->cn = 0; return 1; }
        if (r->tag[3] != SPECIAL) {     /* NEXT ! ESCAPE; tag[0] */
            if (cmd_out(f, i, 0xFF) && cmd_out(f, i, 0xFF)) cmd_out(f, i, b);
            return 1;
        }
        if (b == TAG_BOOT) { r->tag[1] = BOOTING; return 1; }
        if (b == TAG_LSPEED) {          /* NEXT ! [257]BYTE */
            for (k = 0; k < NVITESSE; k++)
                if (!cmd_out(f, i, 0)) break;
            return 1;
        }
        r->cbloque = 1;                 /* IF sans branche vraie : STOP */
        return 1;
    default:                            /* C_CHEMIN : len; tag[2] */
        r->cb[r->cn++] = b;
        if (r->cn < 3) return 1;
        r->cn = 0;
        r->cst = C_LEN;
        v = s16(r->cb) - 1;
        r->tag[2] = r->cb[2];
        r->tag[1] = PASSING;
        if (v == 0) {
            if (r->tag[2] == TAG_HALT) { arret(f, i); return 1; }
            r->tag[3] = SPECIAL;
            if (r->tag[2] > 3) r->cbloque = 1;  /* OUTPUT[tag[2]] hors bornes */
            return 1;
        }
        r->tag[3] = 0;
        if (r->tag[2] > 3) { r->cbloque = 1; return 1; }
        if (v > 0) { r->cst = C_DONNEES; r->creste = v; }
        /* NEXT ! ESCAPE; TAG.SETPATH ; pass.packet(..., length, passing) */
        if (cmd_out(f, i, 0xFF) && cmd_out(f, i, 0xFF)
            && cmd_out(f, i, TAG_SETPATH) && cmd_out(f, i, (unsigned char)(v & 0xFF)))
            cmd_out(f, i, (unsigned char)((v >> 8) & 0xFF));
        return 1;
    }
}

static int rout_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    node *x = &f->n[i];
    routeur *r = &x->r;
    if (x->bootlink < 0 || x->bootlink > 3) return 0;
    if (!r->parti) {                    /* COMMAND ? myid; myid */
        if (link != x->bootlink) return 0;
        r->rid[r->nid++] = b;
        if (r->nid == 4) {
            x->id = r->rid[2] | (r->rid[3] << 8);
            routeur_demarre(f, i);
        }
        return 1;
    }
    if (link == x->bootlink) return cmd_byte(f, i, b);
    return in_byte(f, i, link, b);
}

/* ---- en attente de boot ---- */

/* Code charge (chargeur boot.h termine) : on reconnait le programme. */
static void code_charge(node *x)
{
    int mt = x->mt, mc = x->mc;
    stop_prog(x);
    x->id = -1;
    if (mt) x->state = FAKE_TYPE;
    else if (mc) { x->state = FAKE_ROUTEUR; routeur_init(x); }
    else x->state = FAKE_AUTRE;
}

/* Chargeur boot.h : WorkSpace, VectorSpace, CodeSize, Offset, puis code,
 * lus sur le lien de boot. */
static int load_byte(node *x, int link, unsigned char b)
{
    if (link != x->bootlink) return 0;
    if (x->ld == 1) {
        x->ldpar[x->ldn++] = b;
        if (x->ldn < 16) return 1;
        x->ldsize = le32(x->ldpar + 8);
        x->ldpos = 0;
        x->mt = (long)x->ldsize == fake_type32_code.CodeSize;
        x->mc = (long)x->ldsize == fake_check32_code.CodeSize;
        x->ld = 2;
        if (x->ldsize == 0) code_charge(x);
        return 1;
    }
    if (x->mt && b != fake_type32_code.Code[x->ldpos]) x->mt = 0;
    if (x->mc && b != fake_check32_code.Code[x->ldpos]) x->mc = 0;
    if (++x->ldpos == x->ldsize) code_charge(x);
    return 1;
}

/* Fin d'un code de boot par lien (premier octet = longueur). */
static void code_done(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    int bl = x->bootlink, g, k;
    if (x->cmd == 23 && memcmp(x->buf, SONDE + 1, SONDE_CODE) == 0) {
        /* sonde : LDC #AAAA ; OUTWORD sur le lien de boot ; START */
        static const unsigned char aa[4] = { 0xAA, 0xAA, 0, 0 };
        idle(x);
        g = x->gen;
        for (k = 0; k < 4 && x->gen == g; k++)
            if (!out_byte(f, i, bl, aa[k])) break;
        return;
    }
    if (x->cmd == (int)sizeof TEMOIN) {
        int k2, pareil = 1;
        for (k2 = 0; k2 < (int)sizeof TEMOIN; k2++)
            if (k2 != TEMOIN_H && k2 != TEMOIN_L && x->buf[k2] != TEMOIN[k2])
                pareil = 0;
        if (pareil) {
            stop_prog(x);
            x->state = FAKE_TEMOIN;
            /* numero du temoin : (session << 8) | 255 */
            x->id = (((x->buf[TEMOIN_H] & 0x0F) << 4
                      | (x->buf[TEMOIN_L] & 0x0F)) << 8) | 0xFF;
            return;
        }
    }
    if (x->cmd == boot[0] && memcmp(x->buf, boot + 1, boot[0]) == 0) {
        idle(x);
        x->ld = 1;
        x->ldn = 0;
        return;
    }
    stop_prog(x);
    x->state = FAKE_AUTRE;
    x->id = -1;
}

static int boot_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    node *x = &f->n[i];
    int k;
    if (x->ld) return load_byte(x, link, b);
    if (x->cmd < 0) {
        x->bootlink = link;
        x->cmd = b;
        x->have = 0;
        x->need = b == 0 ? 8 : b == 1 ? 4 : b;
        return 1;
    }
    if (link != x->bootlink) return 0;
    x->buf[x->have++] = b;
    if (x->have < x->need) return 1;
    if (x->cmd <= 1 && zone_de(x, le32(x->buf)) >= 0
        && x->zone[zone_de(x, le32(x->buf))].bloque) {
        stop_prog(x);                   /* le bus ne repond pas : arret */
        x->state = FAKE_AUTRE;
        return 1;
    }
    if (x->cmd == 0) {
        unsigned long a = le32(x->buf), v = le32(x->buf + 4);
        idle(x);
        if (a == REG_C0) reg_c0(f, i, v);
        else if (a == REG_SS && i == f->root) reg_ss(f, v);
        else mem_put(x, a, v);
    } else if (x->cmd == 1) {
        unsigned long v = mem_get(x, le32(x->buf));
        int bl = x->bootlink, g;
        idle(x);
        g = x->gen;
        for (k = 0; k < 4 && x->gen == g; k++)
            if (!out_byte(f, i, bl, (unsigned char)(v >> (8 * k)))) break;
    } else {
        code_done(f, i);
    }
    return 1;
}

/* Rend 1 si l'octet est lu par le noeud i sur son lien link. */
static int deliver_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    int r;
    if (f->prof >= MAXPROF) return 0;   /* boucle de routeurs perimes */
    if (f->n[i].c0der >= 0) {           /* journal 0xC0 : octet suivant */
        f->c0[f->n[i].c0der].suivant = f->now;
        f->n[i].c0der = -1;
    }
    f->prof++;
    switch (f->n[i].state) {
    case FAKE_ATTENTE: r = boot_byte(f, i, link, b); break;
    case FAKE_TYPE:    r = type_byte(f, i, link, b); break;
    case FAKE_ROUTEUR: r = rout_byte(f, i, link, b); break;
    case FAKE_TEMOIN:  r = temoin_byte(f, i, link, b); break;
    default:           r = 0;           /* code inconnu : ne lit rien */
    }
    f->prof--;
    return r;
}

/* ---- construction ---- */

static void unlink_pair(fake_mc2 *f, int i, int l)
{
    int p = f->n[i].peer[l], pl = f->n[i].peerlink[l];
    f->n[i].peer[l] = PEER_NONE;
    if (p >= 0) f->n[p].peer[pl] = PEER_NONE;
}

static void join(fake_mc2 *f, int a, int la, int b, int lb)
{
    f->n[a].peer[la] = b;  f->n[a].peerlink[la] = lb;
    f->n[b].peer[lb] = a;  f->n[b].peerlink[lb] = la;
}

static void init_node(node *x, int logical)
{
    int l;
    memset(x, 0, sizeof *x);
    x->logical = logical;
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    x->cmd = -1;
    x->r.owner = -1;
    x->c0der = -1;
    for (l = 0; l < 4; l++) x->peer[l] = PEER_NONE;
}

/* Routeur relu dans le fichier d'etat : il tourne depuis l'appel
 * precedent, ses sondes sont faites. */
static void routeur_etat(node *x, int t1, int t2, int t3, int m)
{
    int l;
    routeur_init(x);
    x->r.tag[1] = (unsigned char)t1;
    x->r.tag[2] = (unsigned char)t2;
    x->r.tag[3] = (unsigned char)t3;
    for (l = 0; l < 4; l++) {
        x->r.pbloque[l] = (m >> l) & 1;
        x->r.in[l].mode = I_PAQUETS;
    }
    x->r.cbloque = (m >> 4) & 1;
    x->r.parti = x->bootlink >= 0 && x->bootlink <= 3;
}

static void load_state(fake_mc2 *f)
{
    FILE *fp = fopen(f->etat, "r");
    char line[200];
    if (!fp) return;
    while (fgets(line, sizeof line, fp)) {
        int lg, st, id, bl, t1 = PASSING, t2 = 0, t3 = 0, m = 0, i, k;
        k = sscanf(line, "%d %d %d %d %d %d %d %d",
                   &lg, &st, &id, &bl, &t1, &t2, &t3, &m);
        if (k < 4) continue;
        if (k < 8) { t1 = PASSING; t2 = 0; t3 = 0; m = 0; }
        i = find(f, lg);
        if (i < 0 || st < FAKE_ATTENTE || st > FAKE_TEMOIN) continue;
        if (bl < -1 || bl > 3) bl = -1;
        f->n[i].state = st;
        f->n[i].bootlink = bl;
        if (st == FAKE_ROUTEUR) {
            routeur_etat(&f->n[i], t1, t2, t3, m);
            if (id < 0) f->n[i].r.parti = 0;
        }
        f->n[i].id = id;
    }
    fclose(fp);
}

static void fake_free_zones(fake_mc2 *f)
{
    int i, k;
    for (i = 0; i < f->nn; i++)
        for (k = 0; k < f->n[i].nzone; k++) free(f->n[i].zone[k].mot);
}

fake_mc2 *fake_new(const char *opts, char *err, int errlen)
{
    fake_mc2 *f;
    char o[1024], *tok, *save;
    char dsc[256] = "", etat[256] = "";
    int u = 1, racine = 2, exact = 0;
    int cut_p[MAXCUT], cut_l[MAXCUT], ncut = 0;
    int nsr[MAXCUT], nnsr = 0;
    struct { int p, bloque; unsigned long a, t, r; } zo[MAXCUT];
    int nzo = 0;
    struct { int p; unsigned long m; } co[MAXCUT];
    int nco = 0;
    dsc_net net;
    route_edge e[DSC_MAXLINK];
    char m[300];
    FILE *fp;
    int i, k;

    if (!opts || strlen(opts) >= sizeof o) {
        seterr(err, errlen, "options absentes ou trop longues");
        return NULL;
    }
    strcpy(o, opts);
    for (tok = strtok_r(o, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        int a, b;
        if (strncmp(tok, "dsc=", 4) == 0 && strlen(tok + 4) < sizeof dsc)
            strcpy(dsc, tok + 4);
        else if (sscanf(tok, "u=%d", &a) == 1) u = a;
        else if (sscanf(tok, "racine=%d", &a) == 1) racine = a;
        else if (sscanf(tok, "coupe=%d:%d", &a, &b) == 2) {
            if (ncut == MAXCUT) {
                seterr(err, errlen, "trop d'options coupe (32 au plus)");
                return NULL;
            }
            cut_p[ncut] = a; cut_l[ncut++] = b;
        } else if (sscanf(tok, "sansreg=%d", &a) == 1) {
            if (nnsr == MAXCUT) {
                seterr(err, errlen, "trop d'options sansreg (32 au plus)");
                return NULL;
            }
            nsr[nnsr++] = a;
        }
        else if (strncmp(tok, "mem=", 4) == 0 || strncmp(tok, "bloque=", 7) == 0) {
            /* mem=P:A:T[:R] ou bloque=P:A:T, nombres hexadecimaux */
            char *q = strchr(tok, '=') + 1, *fin;
            unsigned long v[4];
            int nv = 0;
            if (nzo == MAXCUT) {
                seterr(err, errlen, "trop d'options mem ou bloque (32 au plus)");
                return NULL;
            }
            zo[nzo].p = (int)strtol(q, &fin, 10);
            while (*fin == ':' && nv < 4) {
                q = fin + 1;
                v[nv++] = strtoul(q, &fin, 16);
                if (fin == q) break;
            }
            zo[nzo].bloque = tok[0] == 'b';
            if (*fin || nv < 2 || nv > (zo[nzo].bloque ? 2 : 3)
                || v[1] == 0 || (v[0] & 3) || (v[1] & 3)
                || v[0] > 0xFFFFFFFFUL || v[1] - 1 > 0xFFFFFFFFUL - v[0]
                || (nv == 3 && (v[2] == 0 || (v[2] & 3) || v[2] > v[1]))) {
                snprintf(m, sizeof m, "zone invalide : %s", tok);
                seterr(err, errlen, m);
                return NULL;
            }
            zo[nzo].a = v[0];
            zo[nzo].t = v[1];
            zo[nzo].r = nv == 3 ? v[2] : v[1];
            nzo++;
        } else if (strncmp(tok, "colle=", 6) == 0) {
            char *fin;
            if (nco == MAXCUT) {
                seterr(err, errlen, "trop d'options colle (32 au plus)");
                return NULL;
            }
            co[nco].p = (int)strtol(tok + 6, &fin, 10);
            if (*fin != ':') {
                snprintf(m, sizeof m, "option invalide : %s", tok);
                seterr(err, errlen, m);
                return NULL;
            }
            co[nco].m = strtoul(fin + 1, &fin, 16);
            if (*fin) {
                snprintf(m, sizeof m, "option invalide : %s", tok);
                seterr(err, errlen, m);
                return NULL;
            }
            nco++;
        }
        else if (strcmp(tok, "x") == 0) exact = 1;
        else if (strncmp(tok, "etat=", 5) == 0 && strlen(tok + 5) < sizeof etat)
            strcpy(etat, tok + 5);
        else {
            snprintf(m, sizeof m, "option inconnue : %s", tok);
            seterr(err, errlen, m);
            return NULL;
        }
    }
    if (!dsc[0] || u < 1 || u > 8 || racine < 1 || racine > 3) {
        seterr(err, errlen, "options invalides (dsc, u, racine)");
        return NULL;
    }
    fp = fopen(dsc, "r");
    if (!fp) {
        snprintf(m, sizeof m, "dsc illisible : %s", dsc);
        seterr(err, errlen, m);
        return NULL;
    }
    i = dsc_read(fp, &net, m, sizeof m);
    fclose(fp);
    if (i != 0) { seterr(err, errlen, m); return NULL; }
    if (route_assign(&net, exact, DSC_MAXLINK, e, m, sizeof m) != 0) {
        seterr(err, errlen, m);
        return NULL;
    }
    f = (fake_mc2 *)calloc(1, sizeof *f);
    if (!f) { seterr(err, errlen, "memoire"); return NULL; }
    for (i = 0; i < net.nproc; i++)
        if (!DSC_IS_HOST(net.proc[i].logical)) {
            init_node(&f->n[f->nn], net.proc[i].logical);
            f->nn++;
        }
    f->root = f->nn;
    init_node(&f->n[f->nn++], FAKE_RACINE);
    f->paquet = f->segment = -1;
    strcpy(f->etat, etat);
    f->ulink = racine;
    f->n[f->root].peer[0] = PEER_HOST;
    for (k = 0; k < net.nlink; k++) {
        int a = e[k].pa, b = e[k].pb, ia, ib;
        if (DSC_IS_HOST(a) || DSC_IS_HOST(b)) {
            int h = DSC_IS_HOST(a) ? a : b;
            int p = DSC_IS_HOST(a) ? b : a;
            int ph = DSC_IS_HOST(a) ? e[k].phb : e[k].pha;
            if (dsc_host_user(h, u) != u) continue;
            ia = find(f, p);
            if (ia >= 0 && ph >= 0 && ph < 4)
                join(f, f->root, racine, ia, ph);
            continue;
        }
        ia = find(f, a); ib = find(f, b);
        if (ia < 0 || ib < 0 || e[k].pha < 0 || e[k].phb < 0) continue;
        join(f, ia, e[k].pha, ib, e[k].phb);
    }
    for (k = 0; k < ncut; k++) {
        i = find(f, cut_p[k]);
        if (i < 0)
            snprintf(m, sizeof m, "coupe=%d:%d : processeur %d inconnu",
                     cut_p[k], cut_l[k], cut_p[k]);
        else if (cut_l[k] < 0 || cut_l[k] > 3)
            snprintf(m, sizeof m, "coupe=%d:%d : lien %d hors de 0..3",
                     cut_p[k], cut_l[k], cut_l[k]);
        else { unlink_pair(f, i, cut_l[k]); continue; }
        seterr(err, errlen, m);
        free(f);
        return NULL;
    }
    for (k = 0; k < nnsr; k++) {
        i = find(f, nsr[k]);
        if (i < 0) {
            snprintf(m, sizeof m, "sansreg=%d : processeur %d inconnu",
                     nsr[k], nsr[k]);
            seterr(err, errlen, m);
            free(f);
            return NULL;
        }
        f->n[i].sansreg = 1;
    }
    for (k = 0; k < nzo; k++) {
        node *x;
        i = find(f, zo[k].p);
        if (i < 0 || f->n[i].nzone == MAXZONE) {
            snprintf(m, sizeof m, i < 0 ? "zone : processeur %d inconnu"
                     : "zone : plus de 4 zones pour le processeur %d", zo[k].p);
            seterr(err, errlen, m);
            fake_free_zones(f);
            free(f);
            return NULL;
        }
        x = &f->n[i];
        x->zone[x->nzone].a = zo[k].a;
        x->zone[x->nzone].t = zo[k].t;
        x->zone[x->nzone].r = zo[k].r;
        x->zone[x->nzone].bloque = zo[k].bloque;
        x->zone[x->nzone].mot = zo[k].bloque ? NULL
            : (unsigned long *)calloc(zo[k].r / 4, sizeof(unsigned long));
        if (!zo[k].bloque && !x->zone[x->nzone].mot) {
            seterr(err, errlen, "memoire");
            fake_free_zones(f);
            free(f);
            return NULL;
        }
        x->nzone++;
    }
    for (k = 0; k < nco; k++) {
        i = find(f, co[k].p);
        if (i < 0) {
            snprintf(m, sizeof m, "colle : processeur %d inconnu", co[k].p);
            seterr(err, errlen, m);
            fake_free_zones(f);
            free(f);
            return NULL;
        }
        f->n[i].colle |= co[k].m;
    }
    if (f->etat[0]) load_state(f);
    return f;
}

void fake_free(fake_mc2 *f)
{
    if (!f) return;
    if (f->etat[0]) {
        FILE *fp = fopen(f->etat, "w");
        int i, l, m;
        if (fp) {
            for (i = 0; i < f->nn; i++) {
                node *x = &f->n[i];
                fprintf(fp, "%d %d %d %d", x->logical, x->state, x->id,
                        x->bootlink);
                if (x->state == FAKE_ROUTEUR) {
                    for (m = 0, l = 0; l < 4; l++)
                        if (x->r.pbloque[l]) m |= 1 << l;
                    if (x->r.cbloque) m |= 1 << 4;
                    fprintf(fp, " %d %d %d %d", x->r.tag[1], x->r.tag[2],
                            x->r.tag[3], m);
                }
                fputc('\n', fp);
            }
            for (i = 0; i < f->nlog; i++)
                fprintf(fp, "reset %d %d\n", f->log[i].logical, f->log[i].id);
            for (i = 0; i < f->nc0; i++)
                fprintf(fp, "c0 %d %ld %lu %d %d %ld\n", f->c0[i].logical,
                        f->c0[i].t, f->c0[i].v, f->c0[i].paquet,
                        f->c0[i].segment, f->c0[i].suivant);
            fprintf(fp, "horloge %ld\n", f->now);
            fprintf(fp, "racinec0 %d\n", f->c0writes);
            fclose(fp);
        }
    }
    fake_free_zones(f);
    free(f);
}

/* ---- interface hote ---- */

int fake_host_write(fake_mc2 *f, const unsigned char *b, int n)
{
    int k;
    for (k = 0; k < n; k++) {
        f->prof = 0;
        if (!deliver_byte(f, f->root, 0, b[k])) break;
    }
    return k;
}

int fake_host_read(fake_mc2 *f, unsigned char *b, int n)
{
    int k = 0;
    while (k < n && f->rqh < f->rqt) b[k++] = f->rq[f->rqh++];
    if (f->rqh == f->rqt) f->rqh = f->rqt = 0;
    return k;
}

/* Reset (ou analyse) du C012 : la racine attend un boot. Sa memoire et
 * son port de sous-systeme ne changent pas. */
static void racine_attente(fake_mc2 *f)
{
    node *x = &f->n[f->root];
    stop_prog(x);
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    f->rqh = f->rqt = 0;
}

void fake_reset_root(fake_mc2 *f)
{
    racine_attente(f);
}

void fake_analyse_root(fake_mc2 *f)
{
    racine_attente(f);
}

void fake_wait_ms(fake_mc2 *f, long ms)
{
    f->now += ms;
}

int fake_state(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].state;
}

int fake_id(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].id;
}

int fake_reset_count(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].resets;
}

int fake_root_c0_writes(const fake_mc2 *f)
{
    return f->c0writes;
}

int fake_node_write(fake_mc2 *f, int logical, int link,
                    const unsigned char *b, int n)
{
    int i = find(f, logical), k;
    if (i < 0 || link < 0 || link > 3) return -1;
    for (k = 0; k < n; k++) {
        f->prof = 0;
        deliver_byte(f, i, link, b[k]);
    }
    return n;
}
