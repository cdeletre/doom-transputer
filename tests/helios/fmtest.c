/* fmtest.c -- run under Helios (tests/helios-opt.sh does not): checks the
 * lmul FixedMul of src/m_fixed.c (__TRAN) against the C89 version, bit for
 * bit. Its LMUL16 must stay identical to FM_LMUL16 in src/m_fixed.c. */
#include <stdio.h>
extern int _operate (int op, ...);

typedef int fixed_t;
#define FM_MASK32 0xFFFFFFFFUL
static fixed_t ref (fixed_t a, fixed_t b)
{
    unsigned long ua = ((unsigned long) a) & FM_MASK32;
    unsigned long ub = ((unsigned long) b) & FM_MASK32;
    unsigned long al = ua & 0xFFFFUL, ah = ua >> 16;
    unsigned long bl = ub & 0xFFFFUL, bh = ub >> 16;
    unsigned long ll, lh, hl, hh, mid, lo, hi, carry, res;
    ll = al * bl; lh = al * bh; hl = ah * bl; hh = ah * bh;
    mid = (lh & FM_MASK32) + (hl & FM_MASK32);
    carry = 0;
    if (mid > FM_MASK32 || mid < lh) carry = 1;
    mid &= FM_MASK32;
    lo = (ll + ((mid & 0xFFFFUL) << 16)) & FM_MASK32;
    hi = hh + (mid >> 16) + (carry << 16);
    if (lo < ll) hi++;
    if (a < 0) hi -= ub;
    if (b < 0) hi -= ua;
    hi &= FM_MASK32;
    res = ((lo >> 16) | (hi << 16)) & FM_MASK32;
    if (res & 0x80000000UL) return -(fixed_t)(FM_MASK32 - res) - 1;
    return (fixed_t) res;
}

/* (|a|*|b| + c) >> 16, low word: lmul leaves hi in B, ldc 16 pushes it to C */
#define LMUL16(ua, ub, c)	_operate (0x35, 16, _operate (0x31, (ua), (ub), (c)))

static fixed_t fm (fixed_t a, fixed_t b)
{
    unsigned ua = a < 0 ? -(unsigned) a : (unsigned) a;
    unsigned ub = b < 0 ? -(unsigned) b : (unsigned) b;
    if ((a ^ b) < 0)
	return -(fixed_t) (unsigned) LMUL16 (ua, ub, 65535);
    return LMUL16 (ua, ub, 0);
}

int main (void)
{
    unsigned long s = 12345, n = 0, bad = 0;
    static const fixed_t e[] = { 0, 1, -1, 2, -2, 65535, 65536, -65536, 65537, -65537,
	0x7fffffff, -0x7fffffff, (fixed_t) 0x80000000UL, 0x12345678, -0x12345678, 3, -3 };
    int i, j;
    for (i = 0; i < 17; i++)
	for (j = 0; j < 17; j++, n++)
	    if (fm (e[i], e[j]) != ref (e[i], e[j]))
	    {
		if (bad++ < 10) printf ("diff %d %d : %d %d\n", e[i], e[j], fm (e[i], e[j]), ref (e[i], e[j]));
	    }
    for (i = 0; i < 200000; i++, n++)
    {
	fixed_t a, b;
	s = s * 1103515245UL + 12345UL; a = (fixed_t) s;
	s = s * 1103515245UL + 12345UL; b = (fixed_t) s >> (s >> 27);
	if (i & 1) a >>= (int) (s & 15);
	if (fm (a, b) != ref (a, b) && bad++ < 10)
	    printf ("diff %d %d : %d %d\n", a, b, fm (a, b), ref (a, b));
    }
    printf ("fmtest: %lu tests, %lu differences\n", n, bad);
    return 0;
}
