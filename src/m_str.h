/* m_str.h : portable string helpers (C89, no strcasecmp in ISO C). */
#ifndef __M_STR__
#define __M_STR__

int M_StrCaseCmp(const char *a, const char *b);
int M_StrNCaseCmp(const char *a, const char *b, int n);

#endif
