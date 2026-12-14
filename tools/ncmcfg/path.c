/* Comparaison de chemins. Licence MIT (voir LICENSE). C89 strict. */
#include "path.h"

#if defined(__DOS__) || defined(__NT__)
static int fold(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
    if (c == '\\') return '/';
    return c;
}
#else
static int fold(int c)
{
    return c;
}
#endif

int path_same(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0'
           && fold((unsigned char)*a) == fold((unsigned char)*b)) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}
