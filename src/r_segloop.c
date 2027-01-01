/* r_segloop.c -- R_RenderSegLoop, moved out of r_segs.c (id Software, */
/*  GPL v2, as the rest). On Helios it is a module of its own, copied into */
/*  the transputer's on-chip RAM by AccelerateCode (-fastcode), next to */
/*  r_inner. Its globals stay in r_segs.c. */

#include "i_system.h"

#include "doomdef.h"
#include "doomstat.h"

#include "r_local.h"

extern boolean		segtextured;
extern boolean		markfloor;
extern boolean		markceiling;
extern boolean		maskedtexture;
extern int		toptexture;
extern int		bottomtexture;
extern int		midtexture;
extern int		rw_x;
extern int		rw_stopx;
extern angle_t		rw_centerangle;
extern fixed_t		rw_offset;
extern fixed_t		rw_distance;
extern fixed_t		rw_scale;
extern fixed_t		rw_scalestep;
extern fixed_t		rw_midtexturemid;
extern fixed_t		rw_toptexturemid;
extern fixed_t		rw_bottomtexturemid;
extern fixed_t		pixhigh;
extern fixed_t		pixlow;
extern fixed_t		pixhighstep;
extern fixed_t		pixlowstep;
extern fixed_t		topfrac;
extern fixed_t		topstep;
extern fixed_t		bottomfrac;
extern fixed_t		bottomstep;
extern lighttable_t**	walllights;
extern clip_t*		maskedtexturecol;

/* */
/* R_RenderSegLoop */
/* Draws zero, one, or two textures (and possibly a masked */
/*  texture) for walls. */
/* Can draw or mark the starting pixel of floor and ceiling */
/*  textures. */
/* CALLED: CORE LOOPING ROUTINE. */
/* */
#define HEIGHTBITS		12
#define HEIGHTUNIT		(1<<HEIGHTBITS)

void R_RenderSegLoop (void)
{
    angle_t		angle;
    unsigned		index;
    int			yl;
    int			yh;
    int			mid;
    fixed_t		texturecolumn;
    int			top;
    int			bottom;
    boolean		drawcol;	/* column inside this node's strip? */

    /* The globals the loop reads for every column, copied to locals */
    /*  (on Helios each global access is three loads; locals live in */
    /*  the on-chip stack with -fastloop). Nothing called in the loop */
    /*  (R_GetColumn, colfunc, FixedMul) reads or writes them. */
    int			x = rw_x;
    int			stopx = rw_stopx;
    int			drawx0 = r_drawx0;
    int			drawx1 = r_drawx1;
    int			vheight = viewheight;
    fixed_t		tfrac = topfrac;
    fixed_t		tstep = topstep;
    fixed_t		bfrac = bottomfrac;
    fixed_t		bstep = bottomstep;
    fixed_t		scale = rw_scale;
    fixed_t		scalestep = rw_scalestep;
    fixed_t		phigh = pixhigh;
    fixed_t		phighstep = pixhighstep;
    fixed_t		plow = pixlow;
    fixed_t		plowstep = pixlowstep;
    boolean		mceil = markceiling;
    boolean		mfloor = markfloor;
    boolean		textured = segtextured;
    boolean		masked = maskedtexture;
    int			midtex = midtexture;
    int			toptex = toptexture;
    int			bottex = bottomtexture;
    clip_t*		cclip = ceilingclip;
    clip_t*		fclip = floorclip;
    visplane_t*		cplane = ceilingplane;
    visplane_t*		fplane = floorplane;

    texturecolumn = 0;
	
    for ( ; x < stopx ; x++)
    {
	/* Strip rendering: geometry (clip arrays, visplanes, stepping) is
	   computed for every column so that all nodes stay bit-identical;
	   only the pixel drawing is restricted to [drawx0, drawx1). */
	drawcol = (x >= drawx0 && x < drawx1);

	/* mark floor / ceiling areas */
	yl = (tfrac+HEIGHTUNIT-1)>>HEIGHTBITS;

	/* no space above wall? */
	if (yl < cclip[x]+1)
	    yl = cclip[x]+1;
	
	if (mceil)
	{
	    top = cclip[x]+1;
	    bottom = yl-1;

	    if (bottom >= fclip[x])
		bottom = fclip[x]-1;

	    if (top <= bottom)
	    {
		cplane->top[x] = top;
		cplane->bottom[x] = bottom;
	    }
	}
		
	yh = bfrac>>HEIGHTBITS;

	if (yh >= fclip[x])
	    yh = fclip[x]-1;

	if (mfloor)
	{
	    top = yh+1;
	    bottom = fclip[x]-1;
	    if (top <= cclip[x])
		top = cclip[x]+1;
	    if (top <= bottom)
	    {
		fplane->top[x] = top;
		fplane->bottom[x] = bottom;
	    }
	}
	
	/* texturecolumn and lighting are independent of wall tiers */
	if (textured && drawcol)
	{
	    /* calculate texture offset */
	    angle = (rw_centerangle + xtoviewangle[x])>>ANGLETOFINESHIFT;
	    texturecolumn = rw_offset-FixedMul(finetangent[angle],rw_distance);
	    texturecolumn >>= FRACBITS;
	    /* calculate lighting */
	    index = scale>>LIGHTSCALESHIFT;

	    if (index >=  MAXLIGHTSCALE )
		index = MAXLIGHTSCALE-1;

	    dc_colormap = walllights[index];
	    dc_x = x;
	    dc_iscale = 0xffffffffu / (unsigned)scale;
	}
	
	/* draw the wall tiers */
	if (midtex)
	{
	    /* single sided line */
	    if (drawcol)
	    {
		/* outside the strip texturecolumn is not computed: */
		/*  R_GetColumn only caches the texture, no pixel depends on it */
		dc_yl = yl;
		dc_yh = yh;
		dc_texturemid = rw_midtexturemid;
		dc_source = R_GetColumn(midtex,texturecolumn);
		colfunc ();
	    }
	    cclip[x] = vheight;
	    fclip[x] = -1;
	}
	else
	{
	    /* two sided line */
	    if (toptex)
	    {
		/* top wall */
		mid = phigh>>HEIGHTBITS;
		phigh += phighstep;

		if (mid >= fclip[x])
		    mid = fclip[x]-1;

		if (mid >= yl)
		{
		    if (drawcol)
		    {
			dc_yl = yl;
			dc_yh = mid;
			dc_texturemid = rw_toptexturemid;
			dc_source = R_GetColumn(toptex,texturecolumn);
			colfunc ();
		    }
		    cclip[x] = mid;
		}
		else
		    cclip[x] = yl-1;
	    }
	    else
	    {
		/* no top wall */
		if (mceil)
		    cclip[x] = yl-1;
	    }
			
	    if (bottex)
	    {
		/* bottom wall */
		mid = (plow+HEIGHTUNIT-1)>>HEIGHTBITS;
		plow += plowstep;

		/* no space above wall? */
		if (mid <= cclip[x])
		    mid = cclip[x]+1;
		
		if (mid <= yh)
		{
		    if (drawcol)
		    {
			dc_yl = mid;
			dc_yh = yh;
			dc_texturemid = rw_bottomtexturemid;
			dc_source = R_GetColumn(bottex,
						texturecolumn);
			colfunc ();
		    }
		    fclip[x] = mid;
		}
		else
		    fclip[x] = yh+1;
	    }
	    else
	    {
		/* no bottom wall */
		if (mfloor)
		    fclip[x] = yh+1;
	    }
			
	    if (masked)
	    {
		/* save texturecol */
		/*  for backdrawing of masked mid texture */
		maskedtexturecol[x] = (short) texturecolumn;
	    }
	}
		
	scale += scalestep;
	tfrac += tstep;
	bfrac += bstep;
    }

    /* write back what the caller and the next segment may read */
    rw_x = x;
    rw_scale = scale;
    topfrac = tfrac;
    bottomfrac = bfrac;
    pixhigh = phigh;
    pixlow = plow;
}
