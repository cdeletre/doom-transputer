/* r_inner.c -- the two innermost drawing loops, R_DrawColumn and */
/*  R_DrawSpan, moved out of r_draw.c (id Software, GPL v2, as the rest). */
/* On Helios they form a module of their own, small enough to be copied */
/*  into the transputer's on-chip RAM by AccelerateCode (-fastcode). */
/* Their globals (dc_*, ds_*, ylookup, columnofs) stay in r_draw.c. */

#include "doomdef.h"

#include "i_system.h"

#include "r_local.h"
#include "d_prof.h"

/*
 * Integer part of a fixed_t, bits 16..23 (callers mask it further).
 * On the transputer, Helios C compiles a signed ">> 16" as xdble + lshr
 * (about 20 cycles); reading byte 2 of the variable is a single lb.
 * Both give the same bits for any value (two's complement, little-endian).
 */
#ifdef __TRAN
#define FRAC_BYTE2(v)	(((unsigned char *) &(v))[2])
#else
#define FRAC_BYTE2(v)	((int) (((v) >> FRACBITS) & 0xff))
#endif

/* With DOOM_ASM (Helios on the transputer), platform/helios/r_innera.s */
/*  has both functions written by hand, with the same pixels. */
#ifndef DOOM_ASM
extern byte*		ylookup[];
extern int		columnofs[];

/* */
/* A column is a vertical slice/span from a wall texture that, */
/*  given the DOOM style restrictions on the view orientation, */
/*  will always have constant z depth. */
/* Thus a special case loop for very fast rendering can */
/*  be used. It has also been used with Wolfenstein 3D. */
/* */
void R_DrawColumn (void) 
{ 
    int			count; 
    byte*		dest; 
    byte*		source;
    byte*		colormap;
    fixed_t		frac;
    fixed_t		fracstep;	 
    int			yl, yh, x;
 
    /* Globals read once: on Helios each read is three loads. */
    yl = dc_yl;
    yh = dc_yh;
    count = yh - yl; 
    PROF_COL (count);

    /* Zero length, column does not exceed a pixel. */
    if (count < 0) 
	return; 
				 
    x = dc_x;
#ifdef RANGECHECK 
    if ((unsigned)x >= SCREENWIDTH
	|| yl < 0
	|| yh >= SCREENHEIGHT) 
	I_Error ("R_DrawColumn: %i to %i at %i", yl, yh, x); 
#endif 

    /* Framebuffer destination address. */
    /* Use ylookup LUT to avoid multiply with ScreenWidth. */
    /* Use columnofs LUT for subwindows? */
    dest = ylookup[yl] + columnofs[x];  

    /* Determine scaling, */
    /*  which is the only mapping to be done. */
    fracstep = dc_iscale; 
    frac = dc_texturemid + (yl-centery)*fracstep; 
    source = dc_source;
    colormap = dc_colormap;

    /* Inner loop that does the actual texture mapping, */
    /*  e.g. a DDA-lile scaling. */
    /* Globals are copied to locals: on Helios each global costs */
    /*  three loads (module table). */
    /* count+1 pixels; 4 per turn, then the rest (same pixels, same */
    /*  order: the loop control is a third of the work on a T800) */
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
	/* Re-map color indices from wall texture column */
	/*  using a lighting/special effects LUT. */
	*dest = colormap[source[FRAC_BYTE2(frac)&127]];
	
	dest += SCREENWIDTH; 
	frac += fracstep;
    }
} 

/* ((y & 63) << 6) for any byte y: a table word instead of a shift by 6 */
/*  (8 cycles on a T800) and a mask, per span pixel. */
static int	ds_ytab[256];

/* */
/* Draws the actual span. */
void R_DrawSpan (void) 
{ 
    int*		yt;
    fixed_t		xfrac;
    fixed_t		yfrac; 
    fixed_t		xstep;
    fixed_t		ystep;
    byte*		dest; 
    byte*		source;
    byte*		colormap;
    int			count;
    int			spot; 
    int			x1, x2, y;

    /* Globals read once: on Helios each read is three loads. */
    x1 = ds_x1;
    x2 = ds_x2;
    y = ds_y;
#ifdef RANGECHECK 
    if (x2 < x1
	|| x1<0
	|| x2>=SCREENWIDTH  
	|| (unsigned)y>SCREENHEIGHT)
    {
	I_Error( "R_DrawSpan: %i to %i at %i",
		 x1,x2,y);
    }
/*	dscount++; */
#endif 

    
    xfrac = ds_xfrac; 
    yfrac = ds_yfrac; 
	 
    dest = ylookup[y] + columnofs[x1];

    /* We do not check for zero spans here? */
    count = x2 - x1; 
    PROF_SPAN (count);

    xstep = ds_xstep;
    ystep = ds_ystep;
    source = ds_source;
    colormap = ds_colormap;
    yt = ds_ytab;
    if (yt[255] == 0)
	for (spot = 0; spot < 256; spot++)
	    yt[spot] = (spot & 63) << 6;

    /* Same bits as ((yfrac>>(16-6))&(63*64)) + ((xfrac>>16)&63), */
    /*  without the signed shifts (see FRAC_BYTE2) or the shift by 6 (ds_ytab). */
    count++;
    while (count >= 4)
    {
	spot = yt[FRAC_BYTE2(yfrac)] + (FRAC_BYTE2(xfrac)&63);
	dest[0] = colormap[source[spot]];
	xfrac += xstep; 
	yfrac += ystep;
	spot = yt[FRAC_BYTE2(yfrac)] + (FRAC_BYTE2(xfrac)&63);
	dest[1] = colormap[source[spot]];
	xfrac += xstep; 
	yfrac += ystep;
	spot = yt[FRAC_BYTE2(yfrac)] + (FRAC_BYTE2(xfrac)&63);
	dest[2] = colormap[source[spot]];
	xfrac += xstep; 
	yfrac += ystep;
	spot = yt[FRAC_BYTE2(yfrac)] + (FRAC_BYTE2(xfrac)&63);
	dest[3] = colormap[source[spot]];
	xfrac += xstep; 
	yfrac += ystep;
	dest += 4;
	count -= 4;
    }
    while (count-- > 0)
    {
	/* Current texture index in u,v. */
	spot = yt[FRAC_BYTE2(yfrac)] + (FRAC_BYTE2(xfrac)&63);

	/* Lookup pixel from flat texture tile, */
	/*  re-index using light/colormap. */
	*dest++ = colormap[source[spot]];

	/* Next step in u,v. */
	xfrac += xstep; 
	yfrac += ystep;
    }
} 
#else
/* ISO C wants at least one declaration in a file. */
extern int		columnofs[];
#endif /* DOOM_ASM */
