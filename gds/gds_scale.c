/* gds_scale.c -- see gds_scale.h. Strict C89. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "gds_scale.h"

#ifdef __TRAN
/* dup_lo[b] = b doubled in the low half of a word, dup_hi[b] in the high */
/*  half (little-endian: the bytes b b in memory order) */
static unsigned long	dup_lo[256], dup_hi[256];
static int		dup_ready;
#endif

void GDS_DoubleH (const unsigned char* src, unsigned char* dst, int width)
{
#ifdef __TRAN
    /* T800: two word stores for 4 pixels, from two 256-word tables; */
    /*  the byte loop below costs one lb and two sb per pixel */
    if ((((unsigned long) src | (unsigned long) dst) & 3) == 0)
    {
	const unsigned char*	end4 = src + (width & ~3);
	const unsigned char*	end8 = src + (width & ~7);
	unsigned long*		d = (unsigned long *) dst;
	const unsigned long*	lo = dup_lo;	/* locals: a global costs */
	const unsigned long*	hi = dup_hi;	/*  3 loads under Helios */

	if (!dup_ready)
	{
	    int		b;

	    for (b = 0; b < 256; b++)
	    {
		dup_lo[b] = (unsigned long) b | ((unsigned long) b << 8);
		dup_hi[b] = dup_lo[b] << 16;
	    }
	    dup_ready = 1;
	}
	while (src < end8)
	{
	    d[0] = lo[src[0]] | hi[src[1]];
	    d[1] = lo[src[2]] | hi[src[3]];
	    d[2] = lo[src[4]] | hi[src[5]];
	    d[3] = lo[src[6]] | hi[src[7]];
	    src += 8;
	    d += 4;
	}
	if (src < end4)
	{
	    d[0] = lo[src[0]] | hi[src[1]];
	    d[1] = lo[src[2]] | hi[src[3]];
	    src += 4;
	    d += 2;
	}
	dst = (unsigned char *) d;
	width &= 3;
    }
#endif
    {
    /* Pointers and an int temporary, 4 pixels per turn: on a T800 under */
    /*  Helios C, dst[2*i] costs a prod and an unsigned char temporary is */
    /*  stored and reloaded with lb (about 110 cycles per pixel before). */
    const unsigned char* end = src + width;
    int		c;

    while (end - src >= 4)
    {
	c = src[0];
	dst[0] = (unsigned char) c;
	dst[1] = (unsigned char) c;
	c = src[1];
	dst[2] = (unsigned char) c;
	dst[3] = (unsigned char) c;
	c = src[2];
	dst[4] = (unsigned char) c;
	dst[5] = (unsigned char) c;
	c = src[3];
	dst[6] = (unsigned char) c;
	dst[7] = (unsigned char) c;
	src += 4;
	dst += 8;
    }
    while (src < end)
    {
	c = *src++;
	dst[0] = (unsigned char) c;
	dst[1] = (unsigned char) c;
	dst += 2;
    }
    }
}

void GDS_ScaleV (const unsigned char* src, unsigned char* dst, long dst_pitch)
{
    int		y;
    int		prev = -1;
    int		s;
    unsigned char* line;
    unsigned char* prevline = NULL;

    for (y = 0; y < GDS_OUT_H; y++)
    {
	line = dst + (long) y * dst_pitch;
	s = GDS_SRCLINE (y);
	if (s == prev)
	    /* repeated line: on the GDS-II this is a VRAM-to-VRAM block move */
	    memcpy (line, prevline, GDS_OUT_W);
	else
	    memcpy (line, src + (long) s * GDS_OUT_W, GDS_OUT_W);
	prev = s;
	prevline = line;
    }
}

void GDS_PlaceStrip (const unsigned char* strip, int x0, int width,
		     unsigned char* dst, long dst_pitch)
{
    int		y;
    long	w2 = 2L * width;
    unsigned char* out = dst + 2L * x0;

    for (y = 0; y < GDS_OUT_H; y++)
	memcpy (out + (long) y * dst_pitch,
		strip + (long) GDS_SRCLINE (y) * w2, (size_t) w2);
}

/* dbl16[p0 | p1 << 8] = p0 p0 p1 p1 in memory order (little-endian: */
/*  the transputer and the PC); unsigned int is 32 bits on both */
static unsigned int*	dbl16;

const void* GDS_InitDouble16 (void)
{
    unsigned int	v;

    if (!dbl16)
    {
	dbl16 = (unsigned int *) malloc (65536L * sizeof (unsigned int));
	if (!dbl16)
	    return NULL;
	for (v = 0; v < 65536u; v++)
	    dbl16[v] = (v & 0xffu) * 0x101u | (v >> 8) * 0x1010000u;
    }
    return dbl16;
}

/* width a multiple of 4, src and dst word aligned */
static void DoubleH16 (const unsigned char* src, unsigned char* dst, int width,
		       const unsigned int* t)
{
    const unsigned int*	s = (const unsigned int *) src;
    unsigned int*	d = (unsigned int *) dst;
    int			n = width >> 2;
    unsigned int	w;
    unsigned int	m = 0xffffu;	/* ldl instead of pfix pfix pfix ldc */

    while (n >= 2)
    {
	w = s[0];
	d[0] = t[w & m];
	d[1] = t[w >> 16];
	w = s[1];
	d[2] = t[w & m];
	d[3] = t[w >> 16];
	s += 2;
	d += 4;
	n -= 2;
    }
    if (n)
    {
	w = s[0];
	d[0] = t[w & m];
	d[1] = t[w >> 16];
    }
}

#ifdef __TRAN
/* the move instruction directly (A count, B destination, C source): the */
/*  library memcpy costs about 300 cycles more per call */
extern int _operate (int op, ...);
#define GDS_COPY(dst, src, n)	((void) _operate (0x4a, (int) (n), (dst), (src)))
#else
#define GDS_COPY(dst, src, n)	memcpy ((dst), (src), (n))
#endif

/* GDS_SRCLINE for each output row, computed once (no division per row) */
static int	srcline[GDS_OUT_H];	/* int: Helios C has no 16-bit load */
static int	srcline_ready;

static void InitSrcline (void)
{
    int		y;

    for (y = 0; y < GDS_OUT_H; y++)
	srcline[y] = GDS_SRCLINE (y);
    srcline_ready = 1;
}

void GDS_PlaceFull320 (const unsigned char* src, unsigned char* dst,
		       long dst_pitch)
{
    int			y, s, prev = -1;
    unsigned char*	out = dst;

    if (!srcline_ready)
	InitSrcline ();
    for (y = 0; y < GDS_OUT_H; y++, out += dst_pitch)
    {
	s = srcline[y];
	if (s == prev)
	    GDS_COPY (out, out - dst_pitch, GDS_SRC_W);
	else
	    GDS_COPY (out, src + (long) s * GDS_SRC_W, GDS_SRC_W);
	prev = s;
    }
}

void GDS_PlaceStripSingle (const unsigned char* strip, int x0, int width,
			   unsigned char* dst, long dst_pitch)
{
    int		y;
    int		s;
    int		prev = -1;
    size_t	w2 = (size_t) (2 * width);
    unsigned char* out = dst + 2L * x0;
    const unsigned int* t = dbl16;
    const int*	line = srcline;

    if (!srcline_ready)
	InitSrcline ();

    /* the table only for word aligned rows, in and out */
    if (t && (((unsigned long) strip | (unsigned long) out
	       | (unsigned long) width | (unsigned long) dst_pitch) & 3) != 0)
	t = NULL;
    for (y = 0; y < GDS_OUT_H; y++, out += dst_pitch)
    {
	s = line[y];
	if (s == prev)
	    GDS_COPY (out, out - dst_pitch, w2);
	else if (t)
	    DoubleH16 (strip + (long) s * width, out, width, t);
	else
	    GDS_DoubleH (strip + (long) s * width, out, width);
	prev = s;
    }
}

void GDS_ScaleFull (const unsigned char* src, unsigned char* dst,
		    unsigned char* work)
{
    int		y;

    for (y = 0; y < GDS_SRC_H; y++)
	GDS_DoubleH (src + y*GDS_SRC_W, work + y*GDS_OUT_W, GDS_SRC_W);
    GDS_ScaleV (work, dst, GDS_OUT_W);
}
