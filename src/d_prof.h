/*
 * d_prof.h -- optional, machine-independent work counters (-DDOOM_PROFILE).
 * Used to extrapolate per-node costs to the T800 from PC simulator runs.
 */
#ifndef __D_PROF__
#define __D_PROF__

#ifdef DOOM_PROFILE
extern double		prof_colpix;	/* wall/sprite/sky column pixels */
extern double		prof_spanpix;	/* floor/ceiling span pixels */
extern double		prof_rendersec;	/* CPU s in R_RenderPlayerView */
extern double		prof_ticksec;	/* CPU s in G_Ticker */
extern double		prof_framesec;	/* CPU s in D_Display (all drawing) */
extern long		prof_frames;
#endif

/* Pixel counts: a double add per column or span, which Helios C turns */
/*  into two library calls on the transputer, inside the timed drawing. */
/*  They are only kept there with -DDOOM_PIXPROF (the times stay). */
#if defined (DOOM_PROFILE) && (!defined (__TRAN) || defined (DOOM_PIXPROF))
#define PROF_COL(c)	do { if ((c) >= 0) prof_colpix += (c) + 1; } while (0)
#define PROF_SPAN(c)	do { if ((c) >= 0) prof_spanpix += (c) + 1; } while (0)
#else
#define PROF_COL(c)	do { } while (0)
#define PROF_SPAN(c)	do { } while (0)
#endif

#endif
