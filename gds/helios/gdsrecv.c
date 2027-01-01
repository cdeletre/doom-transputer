/*
 * gdsrecv.c -- GDS-II side of the distributed renderer, for Helios.
 *
 * Copyright (C) 2026 doom-transputer contributors. GNU GPL v2 or later.
 *
 * Runs on the GDS-II (T800 + 2 MB VRAM + INMOS G300). Receives one strip
 * per render node and per frame (gds/stripmsg.h: header, optional palette,
 * 200 rows of 2*width bytes), writes each strip, scaled to 640x480, into
 * the hidden page of the VRAM, then at the next VSYNC loads the palette
 * into the G300 CLUT if it changed and shows the page (Top of Screen).
 * One reader process per node (Fork) receives its strips, so the links
 * of all nodes transfer at the same time; each reader holds one strip
 * until the main loop placed it. Three VRAM pages: while a flipper
 * process waits for the VSYNC that shows frame f (palette and Top of
 * Screen in the same VBLANK, as before), the main loop already places
 * frame f+1 in the third page. The flipper sleeps (Delay) until shortly
 * before the expected VSYNC, so that its polling takes little time from
 * the placement.
 *
 * Usage:
 *   gdsrecv [-n] [-f] [-framelog file] -strip x0:x1 [-fd n] -strip ...
 *     -strip    column range of one render node, one per node, in the
 *               order the nodes are read (one option each: a comma would
 *               end the component's arguments in a CDL script)
 *     -fd       file descriptor of the node given by the previous -strip
 *               (default 4, 6, 8, ...: the inputs the CDL "streams" field
 *               gives, see doom4.cdl)
 *     -framelog one line per frame, "frame crc320x200 crc640x480", same
 *               format as doom -framelog, computed from the VRAM page
 *     -n        no G300 reset before programming it (bit 4 of 0xC0)
 *     -f        run even if this program's data is in the VRAM
 *
 * GDS-II memory map and G300 programming (Parsytec GDS-II manual V1.1):
 * ch. 3.3 / 9.7 (G300 at 0x00400000, VRAM at 0x80200000, Ident at 0,
 * Reset at 0xC0), ch. 3.2.2 (linear addressing), ch. 7.6 (order). The
 * register values are those of g300mire (Parsytec-Transputers-Tools), profile "vesa" (640x480,
 * 60 Hz, 25 MHz pixel clock), checked against its PC simulation.
 *
 * Strict C89; also avoids the Helios C 2.08 pitfalls listed in
 * docs (no initialised local arrays, pointers compared as unsigned).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <asm.h>
#include <sem.h>
#include <process.h>
#include <syslib.h>
#include "crc32.h"
#include "gds_scale.h"
#include "stripmsg.h"
#include "gdsfast.h"

#define MAXNODES	40

#define G300_BASE	0x00400000UL
#define GDS_IDENT	0x00000000UL
#define GDS_RESET	0x000000C0UL
#define VRAM_BASE	0x80200000UL
#define VRAM_END	0x80400000UL

#define R_CLUT           0x000
#define R_HALF_SYNC      0x121
#define R_BACK_PORCH     0x122
#define R_DISPLAY        0x123
#define R_SHORT_DISPLAY  0x124
#define R_BROAD_PULSE    0x125
#define R_V_SYNC         0x126
#define R_V_BLANK        0x127
#define R_V_DISPLAY      0x128
#define R_LINE_TIME      0x129
#define R_LINE_START     0x12a
#define R_MEM_INIT       0x12b
#define R_TRANSFER_DELAY 0x12c
#define R_MASK           0x140
#define R_CONTROL        0x160
#define R_TOP_OF_SCREEN  0x180
#define R_BOOT_LOCATION  0x1a0

#define G300		((volatile unsigned long *) G300_BASE)

/* page 1 at VRAM row 0, page 2 just after it on a 2048-byte VRAM row */
#define PAGE_BYTES	((long) GDS_OUT_W * GDS_OUT_H)
#define PAGE2_ROW	((PAGE_BYTES + 2047L) / 2048L)

typedef struct
{
    int		x0, x1;
    int		fd;
    double	bytes;
    /* filled by the node's reader process, see Reader */
    Semaphore	full;		/* a strip (or the end) is in the buffer */
    Semaphore	empty;		/* the main loop is done with the buffer */
    int		state;		/* RD_OK, RD_END, RD_MAGIC, RD_SIZE, RD_TRUNC */
    stripmsg_t	msg;
    unsigned char pal[768];
    unsigned char* rows;	/* 200 rows of 2*(x1-x0) bytes */
    unsigned char* holes;	/* STRIPMSG_HOLES: x, y of undrawn pixels */
    long	nholes;
} node_t;

#define RD_OK		1
#define RD_END		0	/* end of stream before a header */
#define RD_MAGIC	-1
#define RD_SIZE		-2	/* width differs from -strip */
#define RD_TRUNC	-3	/* stream ended inside a message */

static node_t	nodes[MAXNODES];
static int	numnodes;
static int	groups = 1;	/* -group k: frame f from nodes of group f % k */

/* ---- pages and the flipper process ---- */

#define NPAGES		3
#define PAGE_OFF(k)	((long) (k) * PAGE2_ROW * 2048L)
#define PAGE_TOS(k)	((unsigned long) (k) * ((unsigned long) PAGE2_ROW << 2))

typedef struct
{
    int		page;
    int		newpal;
    unsigned char pal[768];
} flip_t;

static flip_t	flips[NPAGES];	/* frame f in flips[f % NPAGES] */
static Semaphore flipreq;	/* one Signal per frame to show */
static Semaphore flipdone;	/* one Signal per frame shown, starts at */
				/*  NPAGES-1: pages free for frames 0, 1 */
static unsigned long vsync_period;	/* ticks, 0 if unknown */
static unsigned long first_shown;	/* Ticks () when frame 0 was shown */
static unsigned char	src320[GDS_SRC_W * GDS_SRC_H];
static unsigned char	palette[768];

/* ---- time: transputer timer, 64 us per tick at low priority ---- */

static unsigned long Ticks (void)
{
    return (unsigned long) (unsigned int) ldtimer_ ();
}

static unsigned long TicksPerSec (void)
{
    return ldpri_ () ? 15625UL : 1000000UL;
}

static void WaitMs (long ms)
{
    unsigned long t0 = Ticks ();
    unsigned long dt = (unsigned long) ms * TicksPerSec () / 1000UL + 1;

    while (((Ticks () - t0) & 0xffffffffUL) < dt)
	;
}

/* ---- G300 ---- */

static void G300_Wr (int idx, unsigned long v)
{
    G300[idx] = v;
}

static unsigned long Ident (void)
{
    return *(volatile unsigned long *) GDS_IDENT;
}

/* Waits for the start of the next VSYNC (rising edge of Ident bit 8).
   Returns 0 after about one second without one. */
static int WaitVsync (void)
{
    unsigned long t0 = Ticks (), dt = TicksPerSec ();
    unsigned long prev = Ident () & 0x100UL, cur;

    for (;;)
    {
	cur = Ident () & 0x100UL;
	if (cur && !prev)
	    return 1;
	prev = cur;
	if (((Ticks () - t0) & 0xffffffffUL) > dt)
	    return 0;
    }
}

static void G300_Init (int reset)
{
    if (reset)
    {
	*(volatile unsigned long *) GDS_RESET = 0x10UL;
	WaitMs (10);
	*(volatile unsigned long *) GDS_RESET = 0x00UL;
	WaitMs (10);
    }
    G300_Wr (R_BOOT_LOCATION, 0x25UL);	/* PLL x5: 25 MHz from 5 MHz */
    WaitMs (50);
    G300_Wr (R_CONTROL, 0x00060030UL);	/* 8 bpp, VTG stopped */
    G300_Wr (R_TOP_OF_SCREEN, 0UL);
    G300_Wr (R_LINE_TIME, 200UL);
    G300_Wr (R_HALF_SYNC, 12UL);
    G300_Wr (R_BACK_PORCH, 12UL);
    G300_Wr (R_DISPLAY, 160UL);
    G300_Wr (R_SHORT_DISPLAY, 60UL);
    G300_Wr (R_BROAD_PULSE, 96UL);
    G300_Wr (R_V_SYNC, 4UL);
    G300_Wr (R_V_BLANK, 78UL);
    G300_Wr (R_V_DISPLAY, 960UL);
    G300_Wr (R_LINE_START, 0UL);
    G300_Wr (R_MEM_INIT, 501UL);	/* + TransferDelay = 512: linear */
    G300_Wr (R_TRANSFER_DELAY, 11UL);
    G300_Wr (R_MASK, 0UL);
}

static void G300_Start (void)
{
    G300_Wr (R_CONTROL, 0x00060031UL);	/* VTG running */
    WaitMs (500);
    G300_Wr (R_MASK, 0xffUL);
}

static void LoadClut (const unsigned char* pal)
{
    int i;

    for (i = 0; i < 256; i++)
	G300_Wr (R_CLUT + i, (unsigned long) pal[3*i]
		 | ((unsigned long) pal[3*i+1] << 8)
		 | ((unsigned long) pal[3*i+2] << 16));
}

/* ---- links ---- */

static int ReadAll (int fd, unsigned char* p, long len)
{
    long n;

    while (len > 0)
    {
	n = (long) read (fd, (char *) p, (unsigned int) len);
	if (n <= 0)
	    return 0;
	p += n;
	len -= n;
    }
    return 1;
}

/* Flipper process: shows the frames in order, each at a VSYNC. */
static void Flipper (void)
{
    long		f = 0;
    unsigned long	last = 0, now, next, margin, us;
    flip_t*		fl;

    margin = TicksPerSec () / 500UL + 1;	/* about 2 ms */
    us = 1000000UL / TicksPerSec ();
    for (;; f++)
    {
	Wait (&flipreq);
	fl = &flips[f % NPAGES];
	if (vsync_period && f > 0)
	{
	    /* sleep until about 2 ms before the next VSYNC after last */
	    now = Ticks ();
	    next = last + vsync_period
		* (((now - last) & 0xffffffffUL) / vsync_period + 1);
	    if (((next - now) & 0xffffffffUL) > margin)
		Delay ((word) ((((next - now) & 0xffffffffUL) - margin) * us));
	}
	WaitVsync ();
	last = Ticks ();
	if (fl->newpal)
	    LoadClut (fl->pal);
	G300_Wr (R_TOP_OF_SCREEN, PAGE_TOS (fl->page));
	if (f == 0)
	    first_shown = last;
	Signal (&flipdone);
    }
}

/* Reader process of one node: receives one strip message at a time into */
/*  its buffer; stops after the end of the stream or an error. */
static void Reader (node_t* nd)
{
    unsigned char hdr[STRIPMSG_HDRSIZE];

    for (;;)
    {
	Wait (&nd->empty);
	if (!ReadAll (nd->fd, hdr, STRIPMSG_HDRSIZE))
	    nd->state = RD_END;
	else if (!StripMsg_GetHeader (hdr, &nd->msg))
	    nd->state = RD_MAGIC;
	else if (nd->msg.width != nd->x1 - nd->x0)
	    nd->state = RD_SIZE;
	else if ((nd->msg.flags & STRIPMSG_PALETTE)
		 && !ReadAll (nd->fd, nd->pal, 768))
	    nd->state = RD_TRUNC;
	else if ((nd->msg.flags & STRIPMSG_HOLES)
		 && (!ReadAll (nd->fd, hdr, 4)
		     || (nd->nholes = hdr[0] | ((long) hdr[1] << 8))
			> STRIPMSG_MAXHOLES
		     || !ReadAll (nd->fd, nd->holes, 4 * nd->nholes)))
	    nd->state = RD_TRUNC;
	else if (!ReadAll (nd->fd, nd->rows,
			   STRIPMSG_PIXBYTES (nd->msg.flags, nd->msg.width)))
	    nd->state = RD_TRUNC;
	else
	    nd->state = RD_OK;
	Signal (&nd->full);
	if (nd->state != RD_OK)
	    return;
    }
}

/* one source pixel (x, y) of the 320x200 image: its 2 x 2.4 output */
/*  pixels, and src320 for -framelog, from the previous page */
static void PatchHole (unsigned char* back, const unsigned char* prev,
		       int x, int y)
{
    long	y0 = ((long) y * 12 + 4) / 5;	/* first row with SRCLINE y */
    long	yy;
    unsigned char a = prev[y0 * GDS_OUT_W + 2*x];
    unsigned char b = prev[y0 * GDS_OUT_W + 2*x + 1];

    for (yy = y0; yy < GDS_OUT_H && GDS_SRCLINE (yy) == y; yy++)
    {
	back[yy * GDS_OUT_W + 2*x] = a;
	back[yy * GDS_OUT_W + 2*x + 1] = b;
    }
    src320[y * GDS_SRC_W + x] = a;
}

static void Usage (void)
{
    fprintf (stderr, "usage: gdsrecv [-n] [-f] [-framelog file] [-group k] "
	     "-strip x0:x1 [-fd n] -strip ...\n");
    exit (2);
}

/* "x0:x1" */
static int ParseStrip (const char* s, int* x0, int* x1)
{
    *x0 = atoi (s);
    while (*s >= '0' && *s <= '9')
	s++;
    if (*s++ != ':' || *s < '0' || *s > '9')
	return 0;
    *x1 = atoi (s);
    while (*s >= '0' && *s <= '9')
	s++;
    return *s == 0;
}

int main (int argc, char** argv)
{
    static int	x0s[MAXNODES], x1s[MAXNODES], fds[MAXNODES];
    static int	covered[GDS_SRC_W];
    FILE*	framelog = NULL;
    int		reset = 1, force = 0;
    int		i, n, y, ended, havepal = 0, newpal;
    long	frame = 0, len;
    unsigned char* vram = (unsigned char *) VRAM_BASE;
    unsigned char* back;
    int		page;
    flip_t*	fl;
    node_t*	nd;
    int		single;
    const void*	dbl;
    unsigned long t0, dt, crc320, crc640;
    double	secs, total;
    int		g, first, pergroup, banks;
    long	h;
    unsigned char* prev;

    numnodes = 0;
    for (i = 1; i < argc; i++)
    {
	if (!strcmp (argv[i], "-n"))
	    reset = 0;
	else if (!strcmp (argv[i], "-f"))
	    force = 1;
	else if (!strcmp (argv[i], "-framelog") && i+1 < argc)
	{
	    framelog = fopen (argv[++i], "w");
	    if (!framelog)
	    {
		perror (argv[i]);
		return 2;
	    }
	}
	else if (!strcmp (argv[i], "-strip") && i+1 < argc
		 && numnodes < MAXNODES)
	{
	    if (!ParseStrip (argv[++i], &x0s[numnodes], &x1s[numnodes]))
		Usage ();
	    fds[numnodes] = 4 + 2*numnodes;
	    numnodes++;
	}
	else if (!strcmp (argv[i], "-group") && i+1 < argc)
	    groups = atoi (argv[++i]);
	else if (!strcmp (argv[i], "-fd") && i+1 < argc && numnodes > 0)
	    fds[numnodes-1] = atoi (argv[++i]);
	else
	    Usage ();
    }
    if (numnodes <= 0 || groups < 1 || numnodes % groups)
	Usage ();
    pergroup = numnodes / groups;

    /* -group k: the nodes in k groups of consecutive -strip, each group */
    /*  tiling the 320 columns with the same strips */
    for (g = 0; g < groups; g++)
    {
	for (i = 0; i < GDS_SRC_W; i++)
	    covered[i] = 0;
	for (n = g * pergroup; n < (g + 1) * pergroup; n++)
	{
	    nodes[n].x0 = x0s[n];
	    nodes[n].x1 = x1s[n];
	    nodes[n].fd = fds[n];
	    nodes[n].bytes = 0;
	    if (x0s[n] < 0 || x1s[n] > GDS_SRC_W || x0s[n] >= x1s[n]
		|| x0s[n] != x0s[n % pergroup] || x1s[n] != x1s[n % pergroup])
		Usage ();
	    for (i = x0s[n]; i < x1s[n]; i++)
		covered[i]++;
	}
	for (i = 0; i < GDS_SRC_W; i++)
	    if (covered[i] != 1)
	    {
		fprintf (stderr, "gdsrecv: strips do not tile column %d "
			 "exactly (group %d)\n", i, g);
		return 2;
	    }
    }

    /* receive buffers: one per node of the first "banks" groups, handed */
    /*  on to the group "banks" frames later (banks divides groups, so a */
    /*  buffer stays with the same groups); all groups if they fit */
    banks = groups;
    if ((long) groups * 2L * GDS_SRC_W * GDS_SRC_H > 600000L)
	for (banks = 4; groups % banks; banks--)
	    ;

    /* Helios must not have put our data in the VRAM (resource map:
       memory 2097152 on the GDS-II processor) */
    for (n = 0; n < numnodes; n++)
    {
	nd = &nodes[n];
	if (n >= banks * pergroup)
	    nd->rows = nodes[n % (banks * pergroup)].rows;
	else
	    nd->rows = (unsigned char *) malloc ((size_t) (2L * (nd->x1 - nd->x0) * GDS_SRC_H));
	nd->holes = (unsigned char *) malloc (4 * STRIPMSG_MAXHOLES);
	if (!nd->rows || !nd->holes)
	{
	    fprintf (stderr, "gdsrecv: out of memory\n");
	    return 2;
	}
	if (!force && (unsigned long) nd->rows >= VRAM_BASE
	    && (unsigned long) nd->rows < VRAM_END)
	{
	    fprintf (stderr, "gdsrecv: data at %08lx is in the VRAM; give the GDS-II "
		     "\"memory 2097152\" in the resource map (-f to force)\n",
		     (unsigned long) nd->rows);
	    return 2;
	}
    }

    G300_Init (reset);
    for (i = 0; i < 768; i++)
	palette[i] = 0;
    LoadClut (palette);
    for (i = 0; i < PAGE_BYTES; i++)
	vram[i] = 0;
    G300_Start ();
    if (!WaitVsync ())
	fprintf (stderr, "gdsrecv: no VSYNC on Ident bit 8\n");
    else
    {
	t0 = Ticks ();
	if (WaitVsync ())
	    vsync_period = (Ticks () - t0) & 0xffffffffUL;
    }
    printf ("gdsrecv: G300 640x480 60 Hz, %d strip(s), waiting for frames\n",
	    numnodes);
    fflush (stdout);

    /* doubling table (256 KB) for the strips sent as rendered */
    dbl = GDS_InitDouble16 ();
    if (dbl && !force && (unsigned long) dbl < VRAM_END
	&& (unsigned long) dbl + 65536L * 4 > VRAM_BASE)
    {
	fprintf (stderr, "gdsrecv: doubling table at %08lx is in the VRAM "
		 "(-f to force)\n", (unsigned long) dbl);
	return 2;
    }
    printf ("gdsrecv: doubling table %s\n", dbl ? "ready" : "out of memory: "
	    "byte by byte doubling");
    GdsFast_Init ();
    InitSemaphore (&flipreq, 0);
    InitSemaphore (&flipdone, NPAGES - 1);
    if (!Fork (2000, (VoidFnPtr) Flipper, 0))
    {
	fprintf (stderr, "gdsrecv: cannot start the flipper\n");
	return 2;
    }
    for (n = 0; n < numnodes; n++)
    {
	InitSemaphore (&nodes[n].full, 0);
	InitSemaphore (&nodes[n].empty, n < banks * pergroup ? 1 : 0);
	if (!Fork (4000, (VoidFnPtr) Reader, sizeof (node_t *), &nodes[n]))
	{
	    fprintf (stderr, "gdsrecv: cannot start the reader of node %d\n", n);
	    return 2;
	}
    }

    for (;;)
    {
	/* page (frame+1) % NPAGES: page 0 is on screen at the start; the */
	/*  page was last shown by frame-3, until frame-2 was shown */
	page = (int) ((frame + 1) % NPAGES);
	back = vram + PAGE_OFF (page);
	Wait (&flipdone);	/* frame-2 shown: the page is free */
	ended = 0;
	newpal = 0;
	g = (int) (frame % groups);
	first = g * pergroup;
	prev = vram + PAGE_OFF (frame % NPAGES);	/* page of frame-1 */
	for (n = first; n < first + pergroup; n++)
	{
	    nd = &nodes[n];
	    Wait (&nd->full);
	    if (nd->state == RD_END)
	    {
		ended++;
		continue;
	    }
	    if (ended)
		break;		/* an earlier node stopped: reported below */
	    if (nd->state == RD_MAGIC)
	    {
		fprintf (stderr, "gdsrecv: node %d: bad message magic\n", n);
		return 3;
	    }
	    if (nd->state == RD_TRUNC)
	    {
		fprintf (stderr, "gdsrecv: node %d: stream ended inside a "
			 "message at frame %ld\n", n, frame);
		return 3;
	    }
	    if (nd->state == RD_SIZE || nd->msg.frame != frame
		|| nd->msg.x0 != nd->x0)
	    {
		fprintf (stderr, "gdsrecv: node %d: got frame %ld x0 %d w %d, "
			 "expected frame %ld x0 %d w %d (lockstep lost)\n",
			 n, nd->msg.frame, nd->msg.x0, nd->msg.width, frame,
			 nd->x0, nd->x1 - nd->x0);
		return 3;
	    }
	    len = STRIPMSG_HDRSIZE;
	    if (nd->msg.flags & STRIPMSG_PALETTE)
	    {
		len += 768;
		if (n == first)
		{
		    memcpy (palette, nd->pal, 768);
		    newpal = 1;
		    havepal = 1;
		}
		else if (memcmp (palette, nd->pal, 768))
		{
		    fprintf (stderr, "gdsrecv: node %d: palette differs from "
			     "node %d at frame %ld\n", n, first, frame);
		    return 3;
		}
	    }
	    len += STRIPMSG_PIXBYTES (nd->msg.flags, nd->msg.width);
	    nd->bytes += (double) len;

	    single = (nd->msg.flags & STRIPMSG_SINGLE) != 0;
	    if (single)
		GdsFast_PlaceStripSingle (nd->rows, nd->x0, nd->msg.width,
					  back, GDS_OUT_W);
	    else
		GDS_PlaceStrip (nd->rows, nd->x0, nd->msg.width, back, GDS_OUT_W);
	    if (framelog)
		for (y = 0; y < GDS_SRC_H; y++)
		    for (i = 0; i < nd->msg.width; i++)
			src320[y*GDS_SRC_W + nd->x0 + i] = single
			    ? nd->rows[(long) y*nd->msg.width + i]
			    : nd->rows[(long) y*2*nd->msg.width + 2*i];
	    /* undrawn view pixels (-interleave): the previous frame's colour */
	    if (nd->msg.flags & STRIPMSG_HOLES)
	    {
		nd->bytes += (double) (4 + 4 * nd->nholes);
		for (h = 0; h < nd->nholes; h++)
		    PatchHole (back, prev, nd->holes[4*h]
			       | (nd->holes[4*h+1] << 8), nd->holes[4*h+2]);
	    }
	    /* the buffer to the reader of the next node that uses it */
	    Signal (&nodes[(n + banks * pergroup) % numnodes].empty);
	}
	if (ended == pergroup)
	    break;
	if (ended)
	{
	    fprintf (stderr, "gdsrecv: %s stopped before the others at frame "
		     "%ld (lockstep lost, or a render node failed)\n",
		     n < first + pergroup ? "an earlier node" : "a node", frame);
	    return 3;
	}
	if (!havepal)
	{
	    fprintf (stderr, "gdsrecv: frame %ld without a palette\n", frame);
	    return 3;
	}

	/* to the flipper (flips[frame % NPAGES] is free: frame-3 shown) */
	fl = &flips[frame % NPAGES];
	fl->page = page;
	fl->newpal = newpal;
	if (newpal)
	    memcpy (fl->pal, palette, 768);
	Signal (&flipreq);

	if (framelog)
	{
	    crc320 = CRC32_Update (0, src320, (long) GDS_SRC_W * GDS_SRC_H);
	    crc320 = CRC32_Update (crc320, palette, 768);
	    crc640 = CRC32_Update (0, back, PAGE_BYTES);
	    crc640 = CRC32_Update (crc640, palette, 768);
	    fprintf (framelog, "%ld %08lx %08lx\n", frame, crc320, crc640);
	    fflush (framelog);
	}
	frame++;
    }
    /* the loop took one flipdone more than it used: wait for the others */
    for (i = 0; i < NPAGES - 2; i++)
	Wait (&flipdone);
    dt = (Ticks () - first_shown) & 0xffffffffUL;
    if (framelog)
	fclose (framelog);

    secs = (double) dt / (double) TicksPerSec ();
    printf ("gdsrecv: %ld frames, %.1f s after the first one (%.2f fps), "
	    "%d nodes\n", frame, secs, secs > 0 ? (frame - 1) / secs : 0.0,
	    numnodes);
    total = 0;
    for (n = 0; n < numnodes; n++)
    {
	total += nodes[n].bytes;
	printf ("  node %d strip %3d-%-3d  %8.0f bytes/frame  %6.0f KB/s\n", n,
		nodes[n].x0, nodes[n].x1,
		frame ? nodes[n].bytes / frame : 0.0,
		secs > 0 ? nodes[n].bytes / secs / 1024.0 : 0.0);
    }
    printf ("  total %.0f KB/s into the GDS-II\n",
	    secs > 0 ? total / secs / 1024.0 : 0.0);
    return 0;
}
