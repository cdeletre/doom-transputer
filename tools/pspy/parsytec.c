/* Mode Parsytec de pspy (/pa) : voir parsytec.h.
 *
 * Reset Parsytec (pa_reset.c, netagent.c, rboot.c d'Helios-NG) : un noeud
 * remet a zero le voisin de son lien l en ecrivant 0, 1, 2, 3 puis 1 << l
 * dans son registre 0xC0, coup sur coup, puis 0 au moins 10 ms plus tard.
 * pspy le fait a sa place, le noeud etant arrete : poke de boot (octet 0,
 * adresse, valeur) envoyes par son parent en mode brut. Les 5 premieres
 * ecritures partent dans un seul paquet ; le routeur parent le passe par
 * segments de 32 octets (check32.occ, pass.packet) et attend la suite du
 * paquet entre deux segments. Deux poke de bourrage en RAM interne placent
 * cette attente avant l'ecriture de 1, quand le registre vaut 0
 * (hypothese H3 de la spec, deduite, a confirmer).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <time.h>
#include "linkio.h"
#include "inmos.h"
#include "checklib.h"
#include "cklib.h"
#include "parsytec.h"

#define PA_TIMEOUT 10           /* dixiemes de seconde, TIMEOUT d'iserver.h */

/* Programme temoin (spec, "Programme temoin"), session 0x00 : octets
 * 19 et 20 = 2h 2l, chiffres hexadecimaux de la session. */
static const unsigned char TEMOIN[33] = {
    0x20,                       /* longueur : boot primaire de 32 octets */
    0x21, 0xB0,                 /* ajw 16 */
    0xD1,                       /* stl 1 */
    0x24, 0xF2, 0x21, 0xF8,     /* mint ; sthf */
    0x24, 0xF2, 0x21, 0xFC,     /* mint ; stlf */
    0xF0,                       /* rev : canal d'entree du lien de boot */
    0xD2,                       /* stl 2 */
    0x14, 0x72, 0x21, 0x48, 0xF7,   /* ldlp 4 ; ldl 2 ; ldc 24 ; in */
    0x20, 0x20, 0x2F, 0x4F,     /* ldc #hlFF */
    0xDA, 0x1A, 0x72, 0x60, 0x5C, 0x43, 0xFB,
                                /* stl 10 ; ldlp 10 ; ldl 2 ; ldnlp -4 ;
                                 * ldc 3 ; out : FF, session, 00 */
    0x21, 0x2F, 0xFF            /* start : retour en attente de boot */
};
#define TEMOIN_H 19
#define TEMOIN_L 20

static unsigned char TPBOOT[] = { 0xFF, 0xFF, TAG_BOOT };

int pa_session_new(void)
{
    return (int)((unsigned long)time(NULL) % 255UL) + 1;
}

unsigned pa_id(int session, int tpid)
{
    return ((unsigned)(session & 0xFF) << 8) | (unsigned)(tpid & 0xFF);
}

int pa_id_session(unsigned id)
{
    return (int)((id >> 8) & 0xFF);
}

int pa_id_tpid(unsigned id)
{
    return (int)(id & 0xFF);
}

unsigned pa_id_octets(unsigned char lo, unsigned char hi)
{
    return ((unsigned)hi << 8) | (unsigned)lo;
}

int pa_must_reset(int linkno)
{
    return linkno == TXXX || linkno == PERIME || linkno == T32 || linkno == T16;
}

int pa_temoin_code(int session, unsigned char *buf)
{
    int k;
    for (k = 0; k < 33; k++) buf[k] = TEMOIN[k];
    buf[TEMOIN_H] = (unsigned char)(0x20 | ((session >> 4) & 0x0F));
    buf[TEMOIN_L] = (unsigned char)(0x20 | (session & 0x0F));
    return 33;
}

static int ecrit(LINK l, unsigned char *b, unsigned n)
{
    unsigned fait = 0;
    while (fait < n) {
        int w = WriteLink(l, b + fait, n - fait, PA_TIMEOUT);
        if (w <= 0 || (unsigned)w > n - fait) return 0;
        fait += (unsigned)w;
    }
    return 1;
}

/* Route vers p, puis mode brut sur son lien link (bootroute de cklib.c). */
static int brut(LINK l, struct tpstats *p, int link)
{
    return tryroute(l, p, link) && ecrit(l, TPBOOT, sizeof TPBOOT);
}

int pa_brut(LINK l, struct tpstats *p, int link)
{
    return brut(l, p, link);
}

int pa_temoin_boot(LINK l, struct tpstats *p, int link, int session)
{
    unsigned char code[33];
    if (p == NULL || link < 0 || link > 3) return -1;
    pa_temoin_code(session, code);
    if (!brut(l, p, link)) return -1;
    return sendiserver(l, 33, code) ? 0 : -1;
}

/* Poke de boot dans b[0..8] : octet 0, adresse puis valeur sur 4 octets
 * (poids faible d'abord), recu par le noeud arrete en mode brut. */
static void poke_mot(unsigned char *b, unsigned long adr, unsigned long v)
{
    int k;
    b[0] = 0;
    for (k = 0; k < 4; k++) {
        b[1 + k] = (unsigned char)((adr >> (8 * k)) & 0xFF);
        b[5 + k] = (unsigned char)((v >> (8 * k)) & 0xFF);
    }
}

int pa_reset_paquet(int l, unsigned char *buf)
{
    int n = 0;
    unsigned long v;
    poke_mot(buf + n, PA_RAM, 0); n += 9;           /* octets 0 a 8 */
    poke_mot(buf + n, PA_RAM, 0); n += 9;           /* 9 a 17 */
    for (v = 0; v < 4; v++) {                       /* 0 : 18 a 26 ; 1 : 27 */
        poke_mot(buf + n, PA_REG, v); n += 9;       /* a 35, apres la coupure */
    }                                               /* 31 | 32 du routeur */
    poke_mot(buf + n, PA_REG, 1UL << l); n += 9;    /* 54 a 62 */
    return n;
}

int pa_reset_links(LINK l, struct tpstats *p, unsigned mask)
{
    int k, n;
    unsigned char b[PA_PAQUET_MAX];
    if (p == NULL || p->routelen == 0 || p->parent == NULL) return -1;
    if (!tryroute(l, p, TAG_HALT)) return -1;       /* stop(p) */
    if (!brut(l, p->parent, p->route)) return -1;
    for (k = 0; k < 4; k++) {
        if (!(mask & (1U << k))) continue;
        n = pa_reset_paquet(k, b);
        if (!sendiserver(l, (unsigned)n, b)) return -1;
        link_wait_ms(PA_ATTENTE_MS);
        poke_mot(b, PA_REG, 0);
        if (!sendiserver(l, 9, b)) return -1;
        link_wait_ms(PA_ATTENTE_MS);
    }
    return 0;
}
