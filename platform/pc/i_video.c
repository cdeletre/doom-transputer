/*
 * i_video.c -- PC headless video: reference renderer and simulator node.
 *
 * No window. Each displayed frame can be:
 *   -framelog <file>   logged as "frame crc320x200 crc640x480" (with palette)
 *   -dumpdir <dir>     saved as 640x480 PPM (scaled exactly like the GDS-II),
 *                      every -dumpevery <n> frames (default 35)
 *   -strip <x0> <x1>   render only screen columns [x0, x1) (render node)
 *   -stripfd <fd>      send the strip, doubled horizontally, on file
 *                      descriptor <fd> (stand-in for a transputer link)
 *
 * PC only (POSIX write()); never compiled for the transputer.
 */
#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
static int		stripfd = -1;
static long		quitafter = 0;	/* -quitafter n: exit after n frames */

static unsigned char	scaled[GDS_OUT_W * GDS_OUT_H];
static unsigned char	stripbuf[2 * SCREENWIDTH * SCREENHEIGHT];

static void WriteAll (int fd, const void* buf, long len)
{
    const unsigned char* p = (const unsigned char*) buf;
    long	n;

    while (len > 0)
    {
	n = (long) write (fd, p, (size_t) len);
	if (n <= 0)
	    I_Error ("I_FinishUpdate: link write failed");
	p += n;
	len -= n;
    }
}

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

    p = M_CheckParm ("-stripfd");
    if (p && p < myargc-1)
	stripfd = atoi (myargv[p+1]);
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
    if (stripfd >= 0)
    {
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

static void SendStrip (void)
{
    unsigned char	hdr[STRIPMSG_HDRSIZE];
    int			width = r_stripx1 - r_stripx0;
    int			y;

    StripMsg_PutHeader (hdr, frameno, r_stripx0, width, palettechanged);
    WriteAll (stripfd, hdr, STRIPMSG_HDRSIZE);
    if (palettechanged)
	WriteAll (stripfd, palette, 768);

    /* horizontal x2 done here, on the render node */
    for (y = 0; y < SCREENHEIGHT; y++)
	GDS_DoubleH (screens[0] + y*SCREENWIDTH + r_stripx0,
		     stripbuf + (long) y*2*width, width);
    WriteAll (stripfd, stripbuf, (long) 2*width*SCREENHEIGHT);
}

void I_FinishUpdate (void)
{
    unsigned long	crc320, crc640;

    if (framelog || dumpdir)
    {
	GDS_ScaleFull (screens[0], scaled);
	crc320 = CRC32_Update (0, screens[0], (long) SCREENWIDTH*SCREENHEIGHT);
	crc320 = CRC32_Update (crc320, palette, 768);
	crc640 = CRC32_Update (0, scaled, (long) GDS_OUT_W*GDS_OUT_H);
	crc640 = CRC32_Update (crc640, palette, 768);
	if (framelog)
	    fprintf (framelog, "%ld %08lx %08lx\n", frameno, crc320, crc640);
	if (dumpdir && (frameno % dumpevery) == 0)
	    DumpPPM ();
    }

    if (stripfd >= 0)
	SendStrip ();

    palettechanged = 0;
    frameno++;
    if (quitafter && frameno >= quitafter)
	I_Quit ();
}

void I_ReadScreen (byte* scr)
{
    memcpy (scr, screens[0], SCREENWIDTH*SCREENHEIGHT);
}
