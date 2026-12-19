/* Faux MC2 au niveau du protocole, pour tester pspy sous Linux.
 * Topologie du .dsc, boot par lien (peek, poke, sonde, chargeur), registre
 * de reset 0xC0 des noeuds Parsytec, programmes d'ispy reconnus a leur
 * code : type32 (FAKE_TYPE), routeur check32 (FAKE_ROUTEUR) et programme
 * temoin de pspy /pa (FAKE_TEMOIN).
 * Fichier etat=F : "logique etat id lienboot [tag1 tag2 tag3 bloques]",
 * puis (ignorees a la relecture) "reset logique id", le journal 0xC0
 * "c0 logique date valeur paquet segment suivant" (date en ms virtuelles ;
 * paquet iserver passe en mode brut par le routeur parent, -1 sinon ;
 * segment de 32 octets de ce paquet ; date de l'octet suivant recu par le
 * noeud, -1 s'il n'y en a pas eu), "horloge ms" et "racinec0 n".
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef FAKEMC2_H
#define FAKEMC2_H

#define FAKE_RACINE 20000            /* numero logique du T800 de la B004 */
enum { FAKE_ATTENTE, FAKE_TYPE, FAKE_ROUTEUR, FAKE_AUTRE, FAKE_TEMOIN };

typedef struct fake_mc2 fake_mc2;

/* opts : "dsc=F[,u=N][,racine=L][,coupe=P:L]...[,sansreg=P]...[,etat=F][,x]"
 * plus, pour le test d'une plage d'adresses (pspy /t), des zones de
 * memoire par processeur P (numero du .dsc, ou FAKE_RACINE), adresses et
 * tailles en hexadecimal, multiples de 4 :
 *   mem=P:A:T[:R]  RAM de A a A+T, reelle sur R octets (repliement) ;
 *   bloque=P:A:T   un peek ou un poke dans la zone arrete le noeud (bus
 *                  qui ne repond pas) ;
 *   colle=P:M      bits de M colles a 0 dans les zones mem de P.
 * Hors zone, la memoire reste la petite table de 16 mots.
 * NULL et err=NULL/errlen=0 autorises pour err. */
fake_mc2 *fake_new(const char *opts, char *err, int errlen);
void fake_free(fake_mc2 *f);                 /* ecrit l'etat si etat=F */
int  fake_host_write(fake_mc2 *f, const unsigned char *b, int n); /* n */
int  fake_host_read(fake_mc2 *f, unsigned char *b, int n); /* 0..n dispo */
void fake_reset_root(fake_mc2 *f);           /* reset C012 (ResetLink) */
void fake_analyse_root(fake_mc2 *f);
void fake_wait_ms(fake_mc2 *f, long ms);     /* horloge virtuelle */
int  fake_state(const fake_mc2 *f, int logical);  /* FAKE_* ou -1 */
int  fake_id(const fake_mc2 *f, int logical);     /* id du routeur, -1 */
int  fake_reset_count(const fake_mc2 *f, int logical);
int  fake_root_c0_writes(const fake_mc2 *f);      /* doit rester 0 */

/* Reserve aux tests : injecte des octets sur le lien link du noeud
 * logical, comme s'ils venaient du voisin. Rend n, ou -1 si inconnu. */
int  fake_node_write(fake_mc2 *f, int logical, int link,
                     const unsigned char *b, int n);

#endif
