/* Comparaison de chemins. Licence MIT (voir LICENSE). */
#ifndef NCMCFG_PATH_H
#define NCMCFG_PATH_H

/* 1 si a et b designent le meme nom de fichier (comparaison de texte :
 * sans casse et "/" = "\" sous DOS et Windows, exacte ailleurs), sinon 0. */
int path_same(const char *a, const char *b);

#endif
