/* test_findmark.c -- I_FindMark (platform/pc/i_mark.c) against a byte by
 * byte search: every start and end in rows of random bytes with a few
 * 247 (HOLEMARK) in them. Strict C89. Also built by Helios C with
 * -DDOOM_ASM, to check platform/helios/i_marka.s.
 */
#include <stdio.h>
#include <stdlib.h>

int I_FindMark (const unsigned char* row, int x, int xb);

static unsigned long	seed = 12345;

static int Rand (int n)
{
    seed = seed * 1103515245UL + 12345UL;
    return (int) ((seed >> 16) & 0x7fff) % n;
}

static int Naive (const unsigned char* row, int x, int xb)
{
    for (; x < xb; x++)
	if (row[x] == 247)
	    return x;
    return xb;
}

int main (void)
{
    static long		space[128];	/* 512 bytes, 4-aligned */
    unsigned char*	row = (unsigned char *) space;
    int			t, i, x, xb, marks, bad = 0;
    long		checks = 0;

    for (t = 0; t < 60; t++)
    {
	/* bytes near 247 too (246, 248, 119, 255), so the word test is */
	/*  tried where a borrow crosses bytes */
	for (i = 0; i < 320; i++)
	{
	    static const unsigned char	near[] = { 246, 248, 119, 255, 0, 7 };

	    row[i] = Rand (3) ? (unsigned char) Rand (256)
		: near[Rand ((int) sizeof near)];
	    if (row[i] == 247)
		row[i] = 246;
	}
	marks = t % 6 == 0 ? 0 : 1 + Rand (t % 5 == 0 ? 40 : 4);
	for (i = 0; i < marks; i++)
	    row[Rand (320)] = 247;
	for (x = 0; x <= 320; x += 1 + (t & 1) * Rand (5))
	    for (xb = x; xb <= 320; xb += 1 + Rand (7))
	    {
		checks++;
		if (I_FindMark (row, x, xb) != Naive (row, x, xb))
		{
		    if (bad++ < 5)
			printf ("test_findmark: row %d, %d to %d: %d, not %d\n",
				t, x, xb, I_FindMark (row, x, xb),
				Naive (row, x, xb));
		}
	    }
    }
    printf ("test_findmark: %ld searches, %d wrong\n", checks, bad);
    return bad != 0;
}
