/* m_str.c : portable string helpers (C89, no strcasecmp in ISO C). */
#include <ctype.h>
#include "m_str.h"

int M_StrCaseCmp(const char *a, const char *b)
{
    int ca, cb;
    do {
	ca = toupper((unsigned char) *a++);
	cb = toupper((unsigned char) *b++);
	if (ca != cb)
	    return ca - cb;
    } while (ca);
    return 0;
}

int M_StrNCaseCmp(const char *a, const char *b, int n)
{
    int ca, cb;
    while (n-- > 0) {
	ca = toupper((unsigned char) *a++);
	cb = toupper((unsigned char) *b++);
	if (ca != cb)
	    return ca - cb;
	if (!ca)
	    break;
    }
    return 0;
}
