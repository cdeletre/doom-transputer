/*
 * i_video.c -- PC headless video: reference renderer and simulator node.
 *
 * No window. Each displayed frame can be:
 *   -framelog <file>   logged as "frame crc320x200 crc640x480" (with palette)
 *   -dumpdir <dir>     saved as 640x480 PPM (scaled exactly like the GDS-II),
 *                      every -dumpevery <n> frames (default 35)
 *   -strip <x0> <x1>   render only screen columns [x0, x1) (render node)
 *   -stripfd <fd>      send the strip on file descriptor <fd> (stand-in
 *                      for a transputer link), as rendered: the GDS-II
 *                      doubles it (STRIPMSG_SINGLE)
 *   -stripx2           send it doubled horizontally (older gdsrecv)
 *   -interleave <k> <i> render and send only the frames f with f % k == i
 *                      (the game logic still runs on every frame)
 *   -stripbufs <n>     strips queued for the link, 1 to 8 (default 8:
 *                      the nodes run a few frames ahead of the GDS-II;
 *                      with -interleave, 1 is enough)
 *
 * PC only (POSIX write()); never compiled for the transputer.
 */
#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "doomdef.h"
#include "doomstat.h"
#include "m_argv.h"
#include "v_video.h"
#include "i_system.h"
#include "r_main.h"

#include "i_video.h"

#include "crc32.h"
#include "gds_scale.h"
#include "stripmsg.h"
#include "d_prof.h"

static unsigned char	palette[768];
static int		palettechanged = 1;
static long		frameno = 0;

static FILE*		framelog = NULL;
static const char*	dumpdir = NULL;
static int		dumpevery = 35;
/* Strip stream (i_send.c): sent in the background on Helios */
int		I_SendOpen (int fd, long size, int nbuf);
int		I_SendUseLink (int link);
int		I_SendLinkEnd (int n);
int		I_SendForward (int link, int nodes);
unsigned char*	I_SendBuffer (void);
void		I_SendQueue (long len);
int		I_SendFlush (void);

static int		stripfd = -1;
static int		stripnode = -1;	/* -stripnode */
static int		stripx2;	/* -stripx2: doubled on the node */
static long		quitafter = 0;	/* -quitafter n: exit after n frames */
static long		il_k = 1, il_i = 0;	/* -interleave k i */
static boolean		il_marked;	/* the view was filled with HOLEMARK */
/* frames split between nodes (-interleave, -logic, -renderonly): the */
/*  palette goes with every frame and the view's holes are sent */
static boolean		il_split;
static int		il_delegate = -1;	/* -logic: node drawing this frame */

/* A palette index that no COLORMAP table produces (checked in DOOM1.WAD: */
/*  168 190 191 208 224 240 247), so never drawn by the 3D renderer, nor */
/*  present in the fonts and menu patches drawn over the view. */
#define HOLEMARK	247

/* 640x480 image and GDS_ScaleFull's work buffer (435 KB): allocated */
/*  only for -framelog and -dumpdir, so that a render node on a 2 MB */
/*  grid node keeps that memory for its zone */
static unsigned char*	scaled;
static unsigned char*	scalework;

void I_InitGraphics (void)
{
    int		p;

    p = M_CheckParm ("-quitafter");
    if (p && p < myargc-1)
	quitafter = atol (myargv[p+1]);

    p = M_CheckParm ("-framelog");
    if (p && p < myargc-1)
    {
	framelog = fopen (myargv[p+1], "w");
	if (!framelog)
	    I_Error ("can't open frame log %s", myargv[p+1]);
    }

    p = M_CheckParm ("-dumpdir");
    if (p && p < myargc-1)
	dumpdir = myargv[p+1];

    p = M_CheckParm ("-dumpevery");
    if (p && p < myargc-1)
	dumpevery = atoi (myargv[p+1]);
    if (dumpevery < 1)
	dumpevery = 1;

    if (framelog || dumpdir)
    {
	scaled = malloc ((size_t) GDS_OUT_W * GDS_OUT_H);
	scalework = malloc ((size_t) GDS_OUT_W * GDS_SRC_H);
	if (!scaled || !scalework)
	    I_Error ("no memory for -framelog / -dumpdir (435 KB)");
    }

    p = M_CheckParm ("-strip");
    if (p && p < myargc-2)
    {
	r_stripx0 = atoi (myargv[p+1]);
	r_stripx1 = atoi (myargv[p+2]);
	if (r_stripx0 < 0 || r_stripx1 > SCREENWIDTH
	    || r_stripx0 >= r_stripx1 || (r_stripx0 & 1) || (r_stripx1 & 1))
	    I_Error ("bad -strip %i %i (even bounds within 0..%i)",
		     r_stripx0, r_stripx1, SCREENWIDTH);
    }

    p = M_CheckParm ("-interleave");
    if (p && p < myargc-2)
    {
	il_k = atol (myargv[p+1]);
	il_i = atol (myargv[p+2]);
	if (il_k < 1 || il_i < 0 || il_i >= il_k)
	    I_Error ("bad -interleave %ld %ld (0 <= i < k)", il_k, il_i);
    }

    il_split = il_k > 1 || M_CheckParm ("-logic") || M_CheckParm ("-renderonly");

    p = M_CheckParm ("-stripfd");
    if (p && p < myargc-1)
	stripfd = atoi (myargv[p+1]);
    /* -stripdumb L: the strip stream on link L in dumb mode (Helios), set
       now, long before the first image: the GDS-II does the same when it
       starts, and the link must carry no Helios traffic in between */
    p = M_CheckParm ("-stripdumb");
    if (p && p < myargc-1
	&& !I_SendUseLink (atoi (myargv[p+1])))
	I_Error ("I_InitGraphics: link %s cannot be used in dumb mode",
		 myargv[p+1]);
    /* -forward L [n]: a relay, passing on the images of the n render */
    /*  nodes (default 1) behind its link L (in dumb mode) onto its */
    /*  -stripdumb link; once per link */
    for (p = 1; p < myargc-1; p++)
	if (!strcmp (myargv[p], "-forward")
	    && !I_SendForward (atoi (myargv[p+1]),
			       p + 2 < myargc && myargv[p+2][0] >= '0'
			       && myargv[p+2][0] <= '9'
			       ? atoi (myargv[p+2]) : 1))
	    I_Error ("I_InitGraphics: cannot forward the images of link %s",
		     myargv[p+1]);
    /* -stripnode i: render node i, named in each header (STRIPMSG_FROM): */
    /*  the GDS-II gets the images of several nodes on one link */
    p = M_CheckParm ("-stripnode");
    if (p && p < myargc-1)
	stripnode = atoi (myargv[p+1]);
    stripx2 = M_CheckParm ("-stripx2") != 0;

    /* -stripfile f: same stream as -stripfd, written to a file (Helios
       nodes in the emulator; replayed into gds_sim afterwards) */
    p = M_CheckParm ("-stripfile");
    if (p && p < myargc-1)
    {
	stripfd = open (myargv[p+1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (stripfd < 0)
	    I_Error ("can't create strip file %s", myargv[p+1]);
    }
}

void I_ShutdownGraphics (void)
{
#ifdef DOOM_PROFILE
    static int	printed = 0;
    if (!printed && prof_frames)
    {
	printed = 1;
	fprintf (stderr, "PROF strip %d-%d frames %ld colpix %.0f spanpix %.0f "
		 "display_s %.3f render_s %.3f ticker_s %.3f\n",
		 r_stripx0, r_stripx1, prof_frames, prof_colpix, prof_spanpix,
		 prof_framesec, prof_rendersec, prof_ticksec);
    }
#endif
    if (framelog)
    {
	fclose (framelog);
	framelog = NULL;
    }
    /* a render node on a dumb link: the end of its returns before that */
    /*  of its images, whatever the way out (LOGIC's end, -quitafter, */
    /*  I_Error) */
    I_DLinkNodeEnd ();
    if (stripfd >= 0)
    {
	if (!I_SendFlush () || !I_SendLinkEnd (STRIPMSG_HDRSIZE))
	    fprintf (stderr, "I_ShutdownGraphics: strip stream write failed\n");
	close (stripfd);
	stripfd = -1;
    }
}

void I_SetPalette (byte* pal)
{
    int		i;

    for (i = 0; i < 768; i++)
	palette[i] = gammatable[usegamma][pal[i]];
    palettechanged = 1;
}

void I_UpdateNoBlit (void)
{
}

void I_StartFrame (void)
{
}

void I_StartTic (void)
{
    /* no input device on the headless platform (demos only) */
}

static void DumpPPM (void)
{
    char	name[512];
    FILE*	f;
    long	i;
    unsigned char rgb[3];

    sprintf (name, "%s/frame%06ld.ppm", dumpdir, frameno);
    f = fopen (name, "wb");
    if (!f)
	I_Error ("can't write %s", name);
    fprintf (f, "P6\n%d %d\n255\n", GDS_OUT_W, GDS_OUT_H);
    for (i = 0; i < (long) GDS_OUT_W * GDS_OUT_H; i++)
    {
	rgb[0] = palette[scaled[i]*3];
	rgb[1] = palette[scaled[i]*3+1];
	rgb[2] = palette[scaled[i]*3+2];
	fwrite (rgb, 1, 3, f);
    }
    fclose (f);
}

/* the strip stream, with buffers of the size of the largest message */
static void StreamOpen (int flags, int width)
{
    static int	opened = 0;
    int		p;

    if (opened)
	return;
    opened = 1;
    p = M_CheckParm ("-stripbufs");
    if (!I_SendOpen (stripfd, STRIPMSG_HDRSIZE + 768
		     + (il_split ? 4 + 4L*STRIPMSG_MAXHOLES : 0)
		     + STRIPMSG_PIXBYTES (flags, width),
		     p && p < myargc-1 ? atoi (myargv[p+1]) : 8))
	I_Error ("I_FinishUpdate: cannot set up the strip stream");
}

static void SendStrip (void)
{
    int			width = r_stripx1 - r_stripx0;
    int			y;
    int			flags = stripx2 ? 0 : STRIPMSG_SINGLE;
    long		off;
    unsigned char*	buf;

    StreamOpen (flags, width);
    buf = I_SendBuffer ();
    if (!buf)
	I_Error ("I_FinishUpdate: link write failed");
    if (palettechanged || il_split)	/* split: palette every time */
	flags |= STRIPMSG_PALETTE;
    if (il_marked)
	flags |= STRIPMSG_HOLES;
    if (stripnode >= 0)
	StripMsg_PutHeader (buf, frameno, stripnode, width,
			    flags | STRIPMSG_FROM);
    else
	StripMsg_PutHeader (buf, frameno, r_stripx0, width, flags);
    off = STRIPMSG_HDRSIZE;
    if (flags & STRIPMSG_PALETTE)
    {
	memcpy (buf + off, palette, 768);
	off += 768;
    }
    if (flags & STRIPMSG_HOLES)
    {
	/* the strip's part of the view, still HOLEMARK after the drawers */
	long		n = 0, noff = off;
	int		x, xa, xb;
	unsigned char*	row;

	off += 4;
	xa = r_stripx0 > viewwindowx ? r_stripx0 : viewwindowx;
	xb = r_stripx1 < viewwindowx + scaledviewwidth
	    ? r_stripx1 : viewwindowx + scaledviewwidth;
	for (y = viewwindowy; y < viewwindowy + viewheight; y++)
	{
	    row = screens[0] + y*SCREENWIDTH;
	    for (x = xa; x < xb; x++)
	    {
		/* four pixels at a time where none is HOLEMARK (the */
		/*  common case): a zero byte of w = pixels ^ HOLEMARK*4 */
		while ((x & 3) == 0 && x + 4 <= xb)
		{
#ifdef __TRAN
		    /* one word: row + x is 4-aligned (SCREENWIDTH 320) */
		    unsigned long	w = *(const unsigned long *) (row + x);
#else
		    unsigned long	w = (unsigned long) row[x]
			| ((unsigned long) row[x+1] << 8)
			| ((unsigned long) row[x+2] << 16)
			| ((unsigned long) row[x+3] << 24);
#endif

		    w ^= 0x01010101UL * HOLEMARK;
		    if (((w - 0x01010101UL) & ~w & 0x80808080UL) != 0)
			break;		/* a HOLEMARK among the four */
		    x += 4;
		}
		if (x >= xb)
		    break;
		if (row[x] == HOLEMARK)
		{
		    if (n == STRIPMSG_MAXHOLES)
			I_Error ("SendStrip: more than %d undrawn pixels at "
				 "frame %ld", STRIPMSG_MAXHOLES, frameno);
		    buf[off++] = (unsigned char) x;
		    buf[off++] = (unsigned char) (x >> 8);
		    buf[off++] = (unsigned char) y;
		    buf[off++] = 0;
		    n++;
		}
	    }
	}
	buf[noff] = (unsigned char) n;
	buf[noff+1] = (unsigned char) (n >> 8);
	buf[noff+2] = 0;
	buf[noff+3] = 0;
    }

    if (stripx2)
	/* horizontal x2 done here, on the render node */
	for (y = 0; y < SCREENHEIGHT; y++)
	    GDS_DoubleH (screens[0] + y*SCREENWIDTH + r_stripx0,
			 buf + off + (long) y*2*width, width);
    else
	for (y = 0; y < SCREENHEIGHT; y++)
	    memcpy (buf + off + (long) y*width,
		    screens[0] + y*SCREENWIDTH + r_stripx0, (size_t) width);
    I_SendQueue (off + STRIPMSG_PIXBYTES (flags, width));
}

/* true if this node renders and sends the coming frame (-interleave) */
boolean I_FrameMine (void)
{
    return (frameno % il_k) == il_i;
}

/* -logic: the coming frame is drawn by render node 'node' (d_logic.c); */
/*  I_FinishUpdate sends "delegated" to the GDS-II instead of the image */
void I_SetDelegate (int node)
{
    il_delegate = node;
}

/* -renderonly: the number of the frame being drawn, from the snapshot */
void I_SetFrameNumber (long f)
{
    frameno = f;
}

long I_GetFrameNumber (void)
{
    return frameno;
}

/* -logic: ask the GDS-II for the displayed image (wipe start screen); */
/*  it answers on the link from the GDS-II (d_logic.c) */
void I_SendWantScreen (void)
{
    unsigned char*	buf;

    if (stripfd < 0)
	I_Error ("I_SendWantScreen: no link to the GDS-II");
    StreamOpen (stripx2 ? 0 : STRIPMSG_SINGLE, r_stripx1 - r_stripx0);
    buf = I_SendBuffer ();
    if (!buf)
	I_Error ("I_SendWantScreen: link write failed");
    StripMsg_PutHeader (buf, frameno - 1, 0, 0, STRIPMSG_WANTSCREEN);
    I_SendQueue (STRIPMSG_HDRSIZE);
    if (!I_SendFlush ())
	I_Error ("I_SendWantScreen: link write failed");
}

static void SendDelegate (long frame, int node)
{
    unsigned char*	buf;

    StreamOpen (stripx2 ? 0 : STRIPMSG_SINGLE, r_stripx1 - r_stripx0);
    buf = I_SendBuffer ();
    if (!buf)
	I_Error ("I_FinishUpdate: link write failed");
    StripMsg_PutHeader (buf, frame, node, 0, STRIPMSG_DELEGATE);
    I_SendQueue (STRIPMSG_HDRSIZE);
}

/* -interleave: the view pixels that the renderer leaves undrawn (rare */
/*  "hall of mirrors" gaps) keep the previous frame on a single node; the */
/*  view is filled with HOLEMARK first, and the holes sent to the GDS-II. */
void I_MarkView (void)
{
    int		y;

    il_marked = il_split;
    if (il_marked)
	for (y = viewwindowy; y < viewwindowy + viewheight; y++)
	    memset (screens[0] + y*SCREENWIDTH + viewwindowx, HOLEMARK,
		    (size_t) scaledviewwidth);
}

void I_FinishUpdate (void)
{
    unsigned long	crc320, crc640;
    boolean		mine = I_FrameMine () && il_delegate < 0;

    if (mine && (framelog || dumpdir))
    {
	GDS_ScaleFull (screens[0], scaled, scalework);
	crc320 = CRC32_Update (0, screens[0], (long) SCREENWIDTH*SCREENHEIGHT);
	crc320 = CRC32_Update (crc320, palette, 768);
	crc640 = CRC32_Update (0, scaled, (long) GDS_OUT_W*GDS_OUT_H);
	crc640 = CRC32_Update (crc640, palette, 768);
	if (framelog)
	{
	    fprintf (framelog, "%ld %08lx %08lx\n", frameno, crc320, crc640);
	    /* Helios : un flux resté inactif plus d'environ une minute bloque
	       (serveur hote de l'emulateur) ; on ecrit donc chaque ligne. */
	    fflush (framelog);
	}
	if (dumpdir && (frameno % dumpevery) == 0)
	    DumpPPM ();
    }

    if (mine && stripfd >= 0)
	SendStrip ();
    if (il_delegate >= 0)
    {
	if (stripfd >= 0)
	    SendDelegate (frameno, il_delegate);
	il_delegate = -1;
    }

    palettechanged = 0;
    frameno++;
    if (frameno == 1 || frameno % 500 == 0)
    {
	char	when[32];
	sprintf (when, "frame %ld", frameno);
	I_MemReport (when);
    }
    if (quitafter && frameno >= quitafter)
	I_Quit ();
}

void I_ReadScreen (byte* scr)
{
    memcpy (scr, screens[0], SCREENWIDTH*SCREENHEIGHT);
}
