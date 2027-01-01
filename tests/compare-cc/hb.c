/* hb.c -- DOOM's hot loops, one source for two compilers.
 *
 * Built with Helios C 2.08 (under Helios) and with INMOS ANSI C D7214c
 * (icc, under iserver), then run on the same emulated T800 in simulated
 * time: the difference is the compiler and the environment, not the
 * code.
 *
 * Sections:
 *   col_orig  R_DrawColumn of linuxdoom 1.10 (globals, signed shift)
 *   col_opt   R_DrawColumn of the port (locals, byte 2 read by lb, x4)
 *   span_orig R_DrawSpan of linuxdoom 1.10
 *   span_opt  R_DrawSpan of the port
 *   seg_orig  R_RenderSegLoop of linuxdoom 1.10, single-sided walls,
 *             short clip arrays, drawing through col_orig
 *   seg_loop  the same loop with an empty column function
 *   fmul      FixedMul, C89 version of the port (no long long)
 *   fmul_d    FixedMul through double
 *   fdiv_d    FixedDiv2 of linuxdoom 1.10 (double)
 *   col_none, span_none: the harness alone (to subtract)
 * Each section prints its timer ticks and a checksum: both compilers
 * must print the same checksums.
 *
 * INMOS C: compile with -FS (arithmetic right shifts, as DOOM needs).
 *
 * The functions come from linuxdoom 1.10 (id Software, GPL v2) and from
 * this port; this file is GPL v2 like the rest of DOOM.
 */
#include <stdio.h>

#ifdef HB_INMOS
#include <process.h>
#define TIMER()		ProcTime ()
#define PRIORITY()	ProcGetPriority ()
#else
extern int _operate (int op, ...);
#define TIMER()		_operate (0x22)		/* ldtimer */
#define PRIORITY()	_operate (0x1e)		/* ldpri */
#endif

typedef int fixed_t;
typedef unsigned angle_t;
typedef unsigned char byte;
typedef byte lighttable_t;

#define FRACBITS	16
#define SCREENWIDTH	320
#define SCREENHEIGHT	200
#define HEIGHTBITS	12
#define HEIGHTUNIT	(1<<HEIGHTBITS)
#define ANGLETOFINESHIFT 19
#define LIGHTSCALESHIFT	12
#define MAXLIGHTSCALE	48

/* little-endian: byte 2 of a fixed_t is (v >> 16) & 0xff */
#define FRAC_BYTE2(v)	(((unsigned char *) &(v))[2])

/* ---- data ---- */

byte		screen[SCREENWIDTH*SCREENHEIGHT];
byte*		ylookup[SCREENHEIGHT];
int		columnofs[SCREENWIDTH];
byte		colormaps[MAXLIGHTSCALE*256];
byte		texture[128*128];
byte		flat[64*64];
int		centery = SCREENHEIGHT/2;
int		viewheight = SCREENHEIGHT;

lighttable_t*	dc_colormap;
int		dc_x;
int		dc_yl;
int		dc_yh;
fixed_t		dc_iscale;
fixed_t		dc_texturemid;
byte*		dc_source;

int		ds_y;
int		ds_x1;
int		ds_x2;
lighttable_t*	ds_colormap;
fixed_t		ds_xfrac;
fixed_t		ds_yfrac;
fixed_t		ds_xstep;
fixed_t		ds_ystep;
byte*		ds_source;

/* ---- R_DrawColumn, linuxdoom 1.10 ---- */

void col_orig (void)
{
    int			count;
    byte*		dest;
    fixed_t		frac;
    fixed_t		fracstep;

    count = dc_yh - dc_yl;
    if (count < 0)
	return;
    dest = ylookup[dc_yl] + columnofs[dc_x];
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl-centery)*fracstep;
    do
    {
	*dest = dc_colormap[dc_source[(frac>>FRACBITS)&127]];
	dest += SCREENWIDTH;
	frac += fracstep;
    } while (count--);
}

/* ---- R_DrawColumn of the port (src/r_inner.c) ---- */

void col_opt (void)
{
    int			count;
    byte*		dest;
    byte*		source;
    byte*		colormap;
    fixed_t		frac;
    fixed_t		fracstep;

    count = dc_yh - dc_yl;
    if (count < 0)
	return;
    dest = ylookup[dc_yl] + columnofs[dc_x];
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl-centery)*fracstep;
    source = dc_source;
    colormap = dc_colormap;
    count++;
    while (count >= 4)
    {
	dest[0] = colormap[source[FRAC_BYTE2(frac)&127]];
	frac += fracstep;
	dest[SCREENWIDTH] = colormap[source[FRAC_BYTE2(frac)&127]];
	frac += fracstep;
	dest[2*SCREENWIDTH] = colormap[source[FRAC_BYTE2(frac)&127]];
	frac += fracstep;
	dest[3*SCREENWIDTH] = colormap[source[FRAC_BYTE2(frac)&127]];
	frac += fracstep;
	dest += 4*SCREENWIDTH;
	count -= 4;
    }
    while (count-- > 0)
    {
	*dest = colormap[source[FRAC_BYTE2(frac)&127]];
	dest += SCREENWIDTH;
	frac += fracstep;
    }
}

/* ---- R_DrawSpan, linuxdoom 1.10 ---- */

void span_orig (void)
{
    fixed_t		xfrac;
    fixed_t		yfrac;
    byte*		dest;
    int			count;
    int			spot;

    xfrac = ds_xfrac;
    yfrac = ds_yfrac;
    dest = ylookup[ds_y] + columnofs[ds_x1];
    count = ds_x2 - ds_x1;
    do
    {
	spot = ((yfrac>>(16-6))&(63*64)) + ((xfrac>>16)&63);
	*dest++ = ds_colormap[ds_source[spot]];
	xfrac += ds_xstep;
	yfrac += ds_ystep;
    } while (count--);
}

/* ---- R_DrawSpan of the port (src/r_inner.c) ---- */

void span_opt (void)
{
    fixed_t		xfrac;
    fixed_t		yfrac;
    fixed_t		xstep;
    fixed_t		ystep;
    byte*		dest;
    byte*		source;
    byte*		colormap;
    int			count;
    int			spot;

    xfrac = ds_xfrac;
    yfrac = ds_yfrac;
    dest = ylookup[ds_y] + columnofs[ds_x1];
    count = ds_x2 - ds_x1;
    xstep = ds_xstep;
    ystep = ds_ystep;
    source = ds_source;
    colormap = ds_colormap;
    count++;
    while (count >= 4)
    {
	spot = ((FRAC_BYTE2(yfrac)&63)<<6) + (FRAC_BYTE2(xfrac)&63);
	dest[0] = colormap[source[spot]];
	xfrac += xstep;
	yfrac += ystep;
	spot = ((FRAC_BYTE2(yfrac)&63)<<6) + (FRAC_BYTE2(xfrac)&63);
	dest[1] = colormap[source[spot]];
	xfrac += xstep;
	yfrac += ystep;
	spot = ((FRAC_BYTE2(yfrac)&63)<<6) + (FRAC_BYTE2(xfrac)&63);
	dest[2] = colormap[source[spot]];
	xfrac += xstep;
	yfrac += ystep;
	spot = ((FRAC_BYTE2(yfrac)&63)<<6) + (FRAC_BYTE2(xfrac)&63);
	dest[3] = colormap[source[spot]];
	xfrac += xstep;
	yfrac += ystep;
	dest += 4;
	count -= 4;
    }
    while (count-- > 0)
    {
	spot = ((FRAC_BYTE2(yfrac)&63)<<6) + (FRAC_BYTE2(xfrac)&63);
	*dest++ = colormap[source[spot]];
	xfrac += xstep;
	yfrac += ystep;
    }
}

/* ---- FixedMul, C89 version of the port (src/m_fixed.c) ---- */

#define FM_MASK32 0xFFFFFFFFUL

fixed_t FixedMul (fixed_t a, fixed_t b)
{
    unsigned long ua = ((unsigned long) a) & FM_MASK32;
    unsigned long ub = ((unsigned long) b) & FM_MASK32;
    unsigned long al = ua & 0xFFFFUL, ah = ua >> 16;
    unsigned long bl = ub & 0xFFFFUL, bh = ub >> 16;
    unsigned long ll, lh, hl, hh, mid, lo, hi, carry, res;

    ll = al * bl;
    lh = al * bh;
    hl = ah * bl;
    hh = ah * bh;
    mid = (lh & FM_MASK32) + (hl & FM_MASK32);
    carry = 0;
    if (mid > FM_MASK32 || mid < lh)
	carry = 1;
    mid &= FM_MASK32;
    lo = (ll + ((mid & 0xFFFFUL) << 16)) & FM_MASK32;
    hi = hh + (mid >> 16) + (carry << 16);
    if (lo < ll)
	hi++;
    if (a < 0)
	hi -= ub;
    if (b < 0)
	hi -= ua;
    hi &= FM_MASK32;
    res = ((lo >> 16) | (hi << 16)) & FM_MASK32;
    if (res & 0x80000000UL)
	return -(fixed_t)(FM_MASK32 - res) - 1;
    return (fixed_t) res;
}

/* FixedMul through double (exact for |a*b| < 2^53) */
fixed_t FixedMulD (fixed_t a, fixed_t b)
{
    double c = (double) a * (double) b / 65536.0;
    /* floor, as the arithmetic shift of the original */
    fixed_t r = (fixed_t) c;
    if ((double) r > c)
	r--;
    return r;
}

/* FixedDiv2, linuxdoom 1.10 (I_Error replaced by 0) */
fixed_t FixedDiv2 (fixed_t a, fixed_t b)
{
    double c;

    c = ((double)a) / ((double)b) * 65536.0;
    if (c >= 2147483648.0 || c < -2147483648.0)
	return 0;
    return (fixed_t) c;
}

/* ---- R_RenderSegLoop, linuxdoom 1.10, single-sided walls ---- */

typedef struct
{
    byte		top[SCREENWIDTH];
    byte		bottom[SCREENWIDTH];
} visplane_t;

short		ceilingclip[SCREENWIDTH];
short		floorclip[SCREENWIDTH];
visplane_t	cplane, fplane;
visplane_t*	ceilingplane = &cplane;
visplane_t*	floorplane = &fplane;
angle_t		xtoviewangle[SCREENWIDTH+1];
fixed_t		finetangent[4096];
lighttable_t*	walllights[MAXLIGHTSCALE];

int		rw_x;
int		rw_stopx;
angle_t		rw_centerangle;
fixed_t		rw_offset;
fixed_t		rw_distance;
fixed_t		rw_scale;
fixed_t		rw_scalestep;
fixed_t		rw_midtexturemid;
int		segtextured;
int		markfloor;
int		markceiling;
int		midtexture;
fixed_t		topfrac;
fixed_t		topstep;
fixed_t		bottomfrac;
fixed_t		bottomstep;
void		(*colfunc) (void);

byte* R_GetColumn (int tex, int col)
{
    (void) tex;
    return texture + ((col & 127) << 7);
}

void seg_orig (void)
{
    angle_t		angle;
    unsigned		index;
    int			yl;
    int			yh;
    fixed_t		texturecolumn;
    int			top;
    int			bottom;

    texturecolumn = 0;
    for ( ; rw_x < rw_stopx ; rw_x++)
    {
	yl = (topfrac+HEIGHTUNIT-1)>>HEIGHTBITS;
	if (yl < ceilingclip[rw_x]+1)
	    yl = ceilingclip[rw_x]+1;
	if (markceiling)
	{
	    top = ceilingclip[rw_x]+1;
	    bottom = yl-1;
	    if (bottom >= floorclip[rw_x])
		bottom = floorclip[rw_x]-1;
	    if (top <= bottom)
	    {
		ceilingplane->top[rw_x] = top;
		ceilingplane->bottom[rw_x] = bottom;
	    }
	}
	yh = bottomfrac>>HEIGHTBITS;
	if (yh >= floorclip[rw_x])
	    yh = floorclip[rw_x]-1;
	if (markfloor)
	{
	    top = yh+1;
	    bottom = floorclip[rw_x]-1;
	    if (top <= ceilingclip[rw_x])
		top = ceilingclip[rw_x]+1;
	    if (top <= bottom)
	    {
		floorplane->top[rw_x] = top;
		floorplane->bottom[rw_x] = bottom;
	    }
	}
	if (segtextured)
	{
	    angle = (rw_centerangle + xtoviewangle[rw_x])>>ANGLETOFINESHIFT;
	    texturecolumn = rw_offset-FixedMul(finetangent[angle],rw_distance);
	    texturecolumn >>= FRACBITS;
	    index = rw_scale>>LIGHTSCALESHIFT;
	    if (index >=  MAXLIGHTSCALE )
		index = MAXLIGHTSCALE-1;
	    dc_colormap = walllights[index];
	    dc_x = rw_x;
	    dc_iscale = 0xffffffffu / (unsigned)rw_scale;
	}
	if (midtexture)
	{
	    dc_yl = yl;
	    dc_yh = yh;
	    dc_texturemid = rw_midtexturemid;
	    dc_source = R_GetColumn(midtexture,texturecolumn);
	    colfunc ();
	    ceilingclip[rw_x] = viewheight;
	    floorclip[rw_x] = -1;
	}
	rw_scale += rw_scalestep;
	topfrac += topstep;
	bottomfrac += bottomstep;
    }
}

void col_none (void)
{
}

void span_none (void)
{
}

/* ---- harness ---- */

static unsigned rnd = 12345;

static unsigned next (void)
{
    rnd = rnd * 1103515245u + 12345u;
    return rnd >> 8;
}

static unsigned sum_screen (void)
{
    unsigned s = 0;
    int i;
    for (i = 0; i < SCREENWIDTH*SCREENHEIGHT; i++)
	s = s * 31u + screen[i];
    return s;
}

static void clear_screen (void)
{
    int i;
    for (i = 0; i < SCREENWIDTH*SCREENHEIGHT; i++)
	screen[i] = 0;
}

static int t0;

static void start (void)
{
    t0 = TIMER ();
}

static void stop (const char* name, unsigned check)
{
    int t = TIMER () - t0;
    printf ("%-10s %8d ticks  check %08x\n", name, t, check);
}

#define NCOLS	20000
#define NSPANS	4000
#define NSEGS	30
#define NMUL	100000
#define NDIV	20000

static void run_cols (void (*f) (void), const char* name)
{
    int i;
    clear_screen ();
    rnd = 1;
    start ();
    for (i = 0; i < NCOLS; i++)
    {
	dc_x = i % SCREENWIDTH;
	dc_yl = (int) (next () % 120);
	dc_yh = dc_yl + (int) (next () % 80);
	dc_iscale = 0x4000 + (int) (next () % 0x30000);
	dc_texturemid = (int) (next () % 0x800000) - 0x400000;
	dc_colormap = colormaps + ((i & 31) << 8);
	dc_source = texture + ((i & 127) << 7);
	f ();
    }
    stop (name, sum_screen ());
}

static void run_spans (void (*f) (void), const char* name)
{
    int i;
    clear_screen ();
    rnd = 2;
    start ();
    for (i = 0; i < NSPANS; i++)
    {
	ds_y = i % SCREENHEIGHT;
	ds_x1 = (int) (next () % 100);
	ds_x2 = ds_x1 + (int) (next () % 220);
	ds_xfrac = (int) next () - 0x400000;
	ds_yfrac = (int) next () - 0x400000;
	ds_xstep = (int) (next () % 0x40000) - 0x20000;
	ds_ystep = (int) (next () % 0x40000) - 0x20000;
	ds_colormap = colormaps + ((i & 31) << 8);
	ds_source = flat;
	f ();
    }
    stop (name, sum_screen ());
}

static void run_segs (void (*f) (void), const char* name)
{
    int n, x;
    unsigned s;
    clear_screen ();
    colfunc = f;
    s = 0;
    start ();
    for (n = 0; n < NSEGS; n++)
    {
	for (x = 0; x < SCREENWIDTH; x++)
	{
	    ceilingclip[x] = -1;
	    floorclip[x] = (short) viewheight;
	}
	rw_x = 0;
	rw_stopx = SCREENWIDTH;
	rw_centerangle = 0x40000000u;
	rw_offset = n << 20;
	rw_distance = 0x200000 + (n << 14);
	rw_scale = 0x8000 + (n << 10);
	rw_scalestep = 0x100;
	rw_midtexturemid = 0x280000;
	segtextured = 1;
	markfloor = 1;
	markceiling = 1;
	midtexture = 1;
	topfrac = (40 << HEIGHTBITS) - n * 1000;
	topstep = -(1 << (HEIGHTBITS-3));
	bottomfrac = (150 << HEIGHTBITS) + n * 1000;
	bottomstep = 1 << (HEIGHTBITS-3);
	seg_orig ();
	s = s * 31u + (unsigned) topfrac + (unsigned) dc_iscale;
    }
    for (x = 0; x < SCREENWIDTH; x++)
	s = s * 31u + cplane.top[x] + fplane.bottom[x];
    stop (name, s + sum_screen ());
}

static void run_mul (fixed_t (*f) (fixed_t, fixed_t), const char* name)
{
    int i;
    unsigned s = 0;
    rnd = 3;
    start ();
    for (i = 0; i < NMUL; i++)
    {
	fixed_t a = (fixed_t) (next () << 8);
	fixed_t b = (fixed_t) next () - 0x800000;
	s = s * 31u + (unsigned) f (a >> 4, b);
    }
    stop (name, s);
}

static void run_div (const char* name)
{
    int i;
    unsigned s = 0;
    rnd = 4;
    start ();
    for (i = 0; i < NDIV; i++)
    {
	fixed_t a = (fixed_t) next () - 0x800000;
	fixed_t b = (fixed_t) (next () << 4) + 1;
	s = s * 31u + (unsigned) FixedDiv2 (a, b);
    }
    stop (name, s);
}

int main (void)
{
    int i, local;

    for (i = 0; i < SCREENHEIGHT; i++)
	ylookup[i] = screen + i*SCREENWIDTH;
    for (i = 0; i < SCREENWIDTH; i++)
	columnofs[i] = i;
    for (i = 0; i < MAXLIGHTSCALE*256; i++)
	colormaps[i] = (byte) (i * 7 + (i >> 8));
    for (i = 0; i < 128*128; i++)
	texture[i] = (byte) (i * 13 + (i >> 7));
    for (i = 0; i < 64*64; i++)
	flat[i] = (byte) (i * 11 + (i >> 6));
    for (i = 0; i <= SCREENWIDTH; i++)
	xtoviewangle[i] = (angle_t) (0x1fffffff - i * 0x0019999a);
    for (i = 0; i < 4096; i++)
	finetangent[i] = (i - 2048) * 0x2000;
    for (i = 0; i < MAXLIGHTSCALE; i++)
	walllights[i] = colormaps + (i << 8);

    printf ("priority %d, stack %08x, code %08x, data %08x\n",
	    PRIORITY (), (unsigned) &local, (unsigned) col_orig,
	    (unsigned) screen);

    run_cols (col_none, "col_none");
    run_cols (col_orig, "col_orig");
    run_cols (col_opt, "col_opt");
    run_spans (span_none, "span_none");
    run_spans (span_orig, "span_orig");
    run_spans (span_opt, "span_opt");
    run_segs (col_orig, "seg_orig");
    run_segs (col_none, "seg_loop");
    run_mul (FixedMul, "fmul");
    run_mul (FixedMulD, "fmul_d");
    run_div ("fdiv_d");
    return 0;
}
