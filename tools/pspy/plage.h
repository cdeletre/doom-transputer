/* pspy /t : test d'une plage d'adresses d'un noeud, depuis le PC.
 * Le noeud est arrete (attente de boot) ; son parent passe en mode brut
 * vers lui (comme pour le reset /pa) et lui envoie des poke et des peek du
 * protocole de boot. Un noeud arrete repond a un peek par le mot lu, sans
 * longueur ; le routeur du parent (check32.occ, "return packets") lit les
 * 2 premiers octets venus de ce lien comme la longueur d'un paquet
 * iserver. pspy ecrit donc d'abord un mot d'en-tete (PT_TETE) dont les
 * 2 octets bas valent 2 + 4n et les 2 octets hauts PT_MARQUE, puis lit cet
 * en-tete et les n mots voulus : le parent les renvoie au PC dans un seul
 * paquet (deduit des sources, a confirmer sur le materiel).
 * A inclure apres linkio.h, inmos.h, checklib.h et cklib.h.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef PLAGE_H
#define PLAGE_H

#include <stdio.h>

#define PT_TETE    0x80000070UL     /* mot d'en-tete (MemStart, deduit) */
#define PT_BAS     0x80000074UL     /* premiere adresse permise */
#define PT_MARQUE  0xA55AUL         /* 2 octets hauts de l'en-tete */
#define PT_LOT     60               /* mots par paquet de lecture */
#define PT_LOT_EC  28               /* mots par paquet d'ecriture */
#define PT_PAQUET_MAX 320           /* 9 + 5 x 61 = 314 ; 9 x 28 = 252 */
#define PT_FAUX_MAX 16              /* lignes "memoire faux" affichees */

/* Lit l'adresse et la taille de /t (hexadecimal, prefixe #, $ ou 0x
 * permis), multiples de 4, taille > 0, plage dans [PT_BAS, FFFFFFFF] :
 * les adresses positives sont des registres (0xC0 : reset des voisins),
 * le bas de la RAM interne tient les mots des liens et l'en-tete.
 * Rend 0, ou -1 avec un message dans err (100 caracteres au plus). */
int pt_args(const char *adr, const char *taille, unsigned long *a,
            unsigned long *t, char *err);
/* Valeur ecrite a l'adresse a : passe 0 = (a x 9E3779B1) ^ 5A5A5A5A
 * modulo 2^32 (brouille : un bit faux ne donne pas le motif d'une autre
 * adresse), passe 1 = son complement. */
unsigned long pt_motif(unsigned long a, int passe);
/* Repliement : adresse z de [a, a+t), qui differe de y d'une seule
 * puissance de 2, dont le motif est la valeur v lue en y ; 0 sinon. */
unsigned long pt_repli(unsigned long v, unsigned long y, unsigned long a,
                       unsigned long t, int passe);
/* Paquet de lecture de n mots (1..PT_LOT) a partir de a : poke de
 * l'en-tete, peek de l'en-tete, n peek. Rend sa longueur. */
int pt_paquet_lire(unsigned long a, int n, unsigned char *buf);
/* Paquet d'ecriture de n mots (1..PT_LOT_EC) du motif de la passe, a
 * partir de a. Rend sa longueur. */
int pt_paquet_ecrire(unsigned long a, int passe, int n, unsigned char *buf);
/* Reponse a pt_paquet_lire : marque puis n mots. 0, ou -1 si la longueur
 * ou la marque ne vont pas. */
int pt_reponse(const unsigned char *b, unsigned len, int n, unsigned long *v);
/* Arrete p, met son parent en mode brut, puis teste [a, a+t) en deux
 * passes (ecriture de toute la plage, relecture). Lignes "# memoire" sur
 * la sortie standard et dans journal (si non NULL), un point par 64 Ko
 * sur la sortie d'erreur. Le noeud reste arrete. Rend 0 (bon), 1 (mots
 * faux) ou 2 (pas de reponse, echec du lien). p->routelen > 0 exige. */
int pt_teste(LINK l, struct tpstats *p, unsigned long a, unsigned long t,
             FILE *journal);

#endif
