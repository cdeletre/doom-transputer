/* Interface "lien" a octets : le coeur du protocole NCM n'en connait pas
 * d'autre (couches simulee, DOS, Helios). */
#ifndef NCMCFG_LINK_H
#define NCMCFG_LINK_H

typedef struct ncm_link ncm_link;
struct ncm_link {
    /* envoie n octets ; 0 ou -1 */
    int (*out)(ncm_link *l, const unsigned char *b, int n);
    /* lit n octets ; 0, -1 erreur, -2 delai ecoule */
    int (*in)(ncm_link *l, unsigned char *b, int n, long timeout_ms);
    void *priv;
};

#endif
