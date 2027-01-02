/* i_mark.c -- the undrawn pixels of a view (HOLEMARK, i_video.c). Strict C89.
 *
 * I_FindMark finds the next byte 247 of a row a group of 16 bytes at a
 * time: with DOOM_ASM (Helios on the transputer), I_MarkGroups is
 * platform/helios/i_marka.s. This file includes no DOOM header.
 */

/* I_MarkGroups looks for 247 only: the HOLEMARK of i_video.c */
#define I_MARK	247

/* The first 16-byte group of the n from p (4-aligned) that holds a */
/*  I_MARK, or n. With DOOM_ASM (Helios on the transputer), */
/*  platform/helios/i_marka.s, four words a turn. */
long I_MarkGroups (const unsigned char* p, long n);
#ifndef DOOM_ASM
long I_MarkGroups (const unsigned char* p, long n)
{
    long		i;
    int			k;
    unsigned long	w;

    for (i = 0; i < n; i++, p += 16)
	for (k = 0; k < 16; k += 4)
	{
	    /* a zero byte of w = pixels ^ I_MARK*4 */
	    w = (unsigned long) p[k] | ((unsigned long) p[k+1] << 8)
		| ((unsigned long) p[k+2] << 16)
		| ((unsigned long) p[k+3] << 24);
	    w ^= 0x01010101UL * I_MARK;
	    if (((w - 0x01010101UL) & ~w & 0x80808080UL) != 0)
		return i;
	}
    return n;
}
#endif

/* The first x from x to xb - 1 where row[x] is I_MARK, or xb; row is */
/*  4-aligned. */
int I_FindMark (const unsigned char* row, int x, int xb)
{
    long	g, k;
    int		e;

    for (; x < xb && (x & 3) != 0; x++)
	if (row[x] == I_MARK)
	    return x;
    for (;;)
    {
	g = (xb - x) >> 4;
	k = I_MarkGroups (row + x, g);
	x += (int) (16 * k);
	/* the group that holds an I_MARK, or the last bytes */
	e = k < g ? x + 16 : xb;
	for (; x < e; x++)
	    if (row[x] == I_MARK)
		return x;
	if (x == xb)
	    return xb;
    }
}

