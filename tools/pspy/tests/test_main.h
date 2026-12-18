/* Mini-harnais de test de pspy : CHECK compte les verifications et les echecs.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef TEST_MAIN_H
#define TEST_MAIN_H

#include <stdio.h>

extern int t_checks;
extern int t_fails;

#define CHECK(cond) \
    do { \
        t_checks++; \
        if (!(cond)) { \
            t_fails++; \
            printf("ECHEC %s:%d : %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

#endif
