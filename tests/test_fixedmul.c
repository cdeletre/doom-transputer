/* Checks that the C89 FixedMul is bit-exact with the original
   ((long long)a*b) >> 16 on edge cases and random values. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "m_fixed.h"

void I_Error (char* error, ...)
{
    va_list ap;
    va_start (ap, error);
    vfprintf (stderr, error, ap);
    va_end (ap);
    exit (1);
}

static int ref (int a, int b)
{
    return (int) (((long long) a * (long long) b) >> 16);
}

static unsigned long long rng = 88172645463325252ULL;
static unsigned int rnd (void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (unsigned int) rng;
}

int main (void)
{
    static const int edge[] = { 0, 1, -1, 2, -2, 65535, 65536, -65536, 65537,
	0x7fff, 0x8000, -0x8000, 0x7fffffff, -0x7fffffff, (int) 0x80000000,
	0x12345678, -0x12345678, 0x00010000, 0x0000ffff, (int) 0xffff0000 };
    int n = sizeof (edge) / sizeof (edge[0]);
    long i, errors = 0, tests = 0;
    int j, k, a, b;

    for (j = 0; j < n; j++)
	for (k = 0; k < n; k++, tests++)
	    if (FixedMul (edge[j], edge[k]) != ref (edge[j], edge[k]))
	    {
		if (errors++ < 10)
		    printf ("MISMATCH %d * %d: %d != %d\n", edge[j], edge[k],
			    FixedMul (edge[j], edge[k]), ref (edge[j], edge[k]));
	    }
    for (i = 0; i < 20000000L; i++, tests++)
    {
	a = (int) rnd ();
	b = (int) rnd ();
	if (i & 1) b >>= (rnd () & 31);	/* also small magnitudes */
	if (i & 2) a >>= (rnd () & 31);
	if (FixedMul (a, b) != ref (a, b))
	    if (errors++ < 10)
		printf ("MISMATCH %d * %d: %d != %d\n", a, b,
			FixedMul (a, b), ref (a, b));
    }
    printf ("FixedMul: %ld tests, %ld mismatches -> %s\n", tests, errors,
	    errors ? "FAIL" : "OK");
    return errors ? 1 : 0;
}
