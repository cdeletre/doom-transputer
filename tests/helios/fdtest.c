/* fdtest.c -- run under Helios (tests/helios-opt.sh does not): checks the
 * ldiv FixedDiv2 of src/m_fixed.c (__TRAN) against the double version,
 * bit for bit. Its FD_LDIV must stay identical to the one in m_fixed.c. */
#include <stdio.h>
extern int _operate (int op, ...);

typedef int fixed_t;
#define FD_LDIV(hi, lo, d)	_operate (0x1a, (d), (lo), (hi))

/* the double version; 0 if it would stop with I_Error */
static int ref (fixed_t a, fixed_t b, fixed_t* r)
{
    double c;
    if (b == 0)
	return 0;
    c = ((double) a) / ((double) b) * 65536.0;
    if (c >= 2147483648.0 || c < -2147483648.0)
	return 0;
    *r = (fixed_t) c;
    return 1;
}

/* the ldiv path; 0 when FixedDiv2 falls back to the double version */
static int fd (fixed_t a, fixed_t b, fixed_t* r)
{
    unsigned ua = a < 0 ? -(unsigned) a : (unsigned) a;
    unsigned ub = b < 0 ? -(unsigned) b : (unsigned) b;
    unsigned hi = ua >> 16, q;
    if (hi >= ub)
	return 0;
    q = (unsigned) FD_LDIV (hi, ua << 16, ub);
    if (q > 0x7fffffffu)
	return 0;
    *r = (a ^ b) < 0 ? -(fixed_t) q : (fixed_t) q;
    return 1;
}

static unsigned long n, bad, fallback;

static void one (fixed_t a, fixed_t b)
{
    fixed_t x, y;
    int okx = fd (a, b, &x), oky = ref (a, b, &y);
    n++;
    if (!okx)
    {
	fallback++;
	return;
    }
    if (!oky || x != y)
	if (bad++ < 10)
	    printf ("diff %d %d : ldiv %d, double %s %d\n", a, b, x,
		    oky ? "" : "(error)", oky ? y : 0);
}

int main (void)
{
    unsigned long s = 12345;
    static const fixed_t e[] = { 0, 1, -1, 2, -2, 65535, 65536, -65536, 65537,
	-65537, 0x7fffffff, -0x7fffffff, (fixed_t) 0x80000000UL, 0x12345678,
	-0x12345678, 3, -3, 0x7fff, 0x8000, -0x8000, 0x3fffffff, 0x40000000 };
    int i, j, k = sizeof e / sizeof e[0];
    for (i = 0; i < k; i++)
	for (j = 0; j < k; j++)
	    one (e[i], e[j]);
    for (i = 0; i < 300000; i++)
    {
	fixed_t a, b;
	s = s * 1103515245UL + 12345UL; a = (fixed_t) s >> ((s >> 12) & 31);
	s = s * 1103515245UL + 12345UL; b = (fixed_t) s >> ((s >> 12) & 31);
	one (a, b);
	one (a, a + 1);
	one (b << 14, b + 1);
    }
    printf ("FixedDiv2 ldiv: %lu tests, %lu by the double version, %lu "
	    "differences\n", n, fallback, bad);
    return bad != 0;
}
