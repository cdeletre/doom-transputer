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
 *   gdsrecv [-n] [-f] [-framelog file] -logic N
 *     -logic    central logic node (src/d_logic.c): LOGIC writes on
 *               descriptor 4 the header of every frame, then the image
 *               when it drew it itself, or a STRIPMSG_DELEGATE header
 *               naming the render node i that sends the image on
 *               descriptor 6+2i; on STRIPMSG_WANTSCREEN, the 320x200
 *               image shown goes back to LOGIC on descriptor 5 (wipes).
 *               Same protocol as gds_sim -logic.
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
#include <codes.h>
#include <link.h>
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
    long	frames;		/* -logic: frames it sent */
    /* filled by the node's reader process, see Reader */
    Semaphore	full;		/* a strip (or the end) is in the buffer */
    Semaphore	empty;		/* the main loop is done with the buffer */
    int		state;		/* RD_OK, RD_END, RD_MAGIC, RD_SIZE, RD_TRUNC */
    stripmsg_t	msg;
    unsigned char pal[768];
    unsigned char* rows;	/* 200 rows of 2*(x1-x0) bytes */
    unsigned char* holes;	/* STRIPMSG_HOLES: x, y of undrawn pixels */
    long	nholes;
    long	rowbytes;	/* size of rows (0: as -strip sets it) */
    int		link;		/* -dumb: images on this link (dumb mode), */
				/*  or -1: on fd */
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
static long	steady = 200;		/* -steady f: rate from frame f too */
static unsigned long steady_shown;	/* Ticks () when it was shown */
static unsigned long last_shown;	/* Ticks () of the last frame shown */

/* -logic tests: -noplace receives the images without placing them (the */
/*  page keeps the previous frame); -spin counts in a process of its own */
/*  how much processor time is left over, against 1 s counted at the */
/*  start with nothing else to do */
static int	noplace, spin;
static int	dumblink[MAXNODES];	/* -dumb i L; -1: fd */
static volatile unsigned long spins;
static unsigned long spin_steady;	/* spins when frame steady was shown */

static void Spinner (void)
{
    for (;;)
	spins++;
}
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
	last_shown = last;
	if (fl->newpal)
	    LoadClut (fl->pal);
	G300_Wr (R_TOP_OF_SCREEN, PAGE_TOS (fl->page));
	if (f == 0)
	    first_shown = last;
	if (f == steady)
	{
	    steady_shown = last;
	    spin_steady = spins;
	}
	Signal (&flipdone);
    }
}

/* Reader process of one node: receives one strip message at a time into */
/*  its buffer; stops after the end of the stream or an error. */
/* from the node's fd, or from its link in dumb mode (-dumb) */
static int RecvAll (node_t* nd, unsigned char* p, long len)
{
    if (nd->link >= 0)
	return len == 0
	    || LinkIn (len, nd->link, p, 600 * OneSec) == Err_Null;
    return ReadAll (nd->fd, p, len);
}

/* -dumb: skip what the link carried before the render node's sync bytes */
static int Sync (node_t* nd)
{
    unsigned char	c;
    int			k = 0;

    while (k < STRIPMSG_SYNCLEN)
    {
	if (LinkIn (1, nd->link, &c, 600 * OneSec) != Err_Null)
	    return 0;
	if (c == (unsigned char) STRIPMSG_SYNC[k])
	    k++;
	else
	    k = c == (unsigned char) STRIPMSG_SYNC[0];
    }
    return 1;
}

/* -dumb: the link in dumb mode (linkdumb put it there), allocated here */
static int UseLink (int link)
{
    LinkInfo	info;
    LinkConf	conf;

    if (LinkData (link, &info) < Err_Null)
	return 0;
    if (info.Mode != Link_Mode_Dumb)
    {
	conf.Flags = info.Flags;
	conf.Id = info.Id;
	conf.Mode = Link_Mode_Dumb;
	conf.State = Link_State_Dumb;
	if (Configure (conf) < Err_Null)
	    return 0;
    }
    return AllocLink (link) >= Err_Null;
}

/* -dumb: STRIPMSG_HDRSIZE zero bytes end the stream (stripmsg.h) */
static int EndHeader (node_t* nd, const unsigned char* hdr)
{
    int		i;

    if (nd->link < 0)
	return 0;
    for (i = 0; i < STRIPMSG_HDRSIZE; i++)
	if (hdr[i])
	    return 0;
    return 1;
}

static void Reader (node_t* nd)
{
    unsigned char hdr[STRIPMSG_HDRSIZE];
    int		synced = nd->link < 0;

    for (;;)
    {
	Wait (&nd->empty);
	if (!synced && (synced = Sync (nd)) == 0)
	    nd->state = RD_END;
	else if (!RecvAll (nd, hdr, STRIPMSG_HDRSIZE) || EndHeader (nd, hdr))
	    nd->state = RD_END;
	else if (!StripMsg_GetHeader (hdr, &nd->msg))
	    nd->state = RD_MAGIC;
	else if (nd->msg.width != nd->x1 - nd->x0)
	    nd->state = RD_SIZE;
	else if ((nd->msg.flags & STRIPMSG_PALETTE)
		 && !RecvAll (nd, nd->pal, 768))
	    nd->state = RD_TRUNC;
	else if ((nd->nholes = 0, nd->msg.flags & STRIPMSG_HOLES)
		 && (!RecvAll (nd, hdr, 4)
		     || (nd->nholes = hdr[0] | ((long) hdr[1] << 8))
			> STRIPMSG_MAXHOLES
		     || !RecvAll (nd, nd->holes, 4 * nd->nholes)))
	    nd->state = RD_TRUNC;
	else if (nd->rowbytes
		 && STRIPMSG_PIXBYTES (nd->msg.flags, nd->msg.width)
		    > nd->rowbytes)
	    nd->state = RD_SIZE;
	else if (!RecvAll (nd, nd->rows,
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

/* -logic: reads one message (header already in nd->msg) of a full */
/*  frame on nd->fd, like Reader */
static int ReadBody (node_t* nd)
{
    unsigned char b[4];

    if (nd->msg.x0 != 0 || nd->msg.width != GDS_SRC_W)
	return RD_SIZE;
    if ((nd->msg.flags & STRIPMSG_PALETTE) && !ReadAll (nd->fd, nd->pal, 768))
	return RD_TRUNC;
    nd->nholes = 0;
    if (nd->msg.flags & STRIPMSG_HOLES)
    {
	if (!ReadAll (nd->fd, b, 4))
	    return RD_TRUNC;
	nd->nholes = b[0] | ((long) b[1] << 8);
	if (nd->nholes > STRIPMSG_MAXHOLES
	    || !ReadAll (nd->fd, nd->holes, 4 * nd->nholes))
	    return RD_TRUNC;
    }
    if (!ReadAll (nd->fd, nd->rows,
		  STRIPMSG_PIXBYTES (nd->msg.flags, nd->msg.width)))
	return RD_TRUNC;
    return RD_OK;
}

static int WriteAll (int fd, const unsigned char* p, long len)
{
    long n;

    while (len > 0)
    {
	n = (long) write (fd, (char *) p, (unsigned int) len);
	if (n <= 0)
	    return 0;
	p += n;
	len -= n;
    }
    return 1;
}

/* -logic: ticks spent in each step (printed at the end) */
static unsigned long lt[6], lt0;
#define LT_START()	(lt0 = Ticks ())
#define LT_ADD(k)	(lt[k] += (Ticks () - lt0) & 0xffffffffUL)

/* -logic N: frames in the order LOGIC gives them (see the usage above) */
static int LogicLoop (int nrender, FILE* framelog, unsigned char* rows,
		      unsigned char* holes)
{
    unsigned char* vram = (unsigned char *) VRAM_BASE;
    unsigned char* back;
    unsigned char* prev;
    unsigned char hdr[STRIPMSG_HDRSIZE];
    node_t	logic;
    node_t*	nd;
    stripmsg_t	msg;
    long	frame = 0, wants = 0, h, y0;
    int		page, i, x, y, st, newpal, havepal = 0, single;
    flip_t*	fl;
    unsigned long dt, crc320, crc640;
    double	secs, total, spinrate = 0;

    if (spin)
    {
	unsigned long	t0, s0;

	if (!Fork (1000, (VoidFnPtr) Spinner, 0))
	{
	    fprintf (stderr, "gdsrecv: cannot start the spinner\n");
	    return 2;
	}
	Delay ((word) 100000);
	t0 = Ticks ();
	s0 = spins;
	Delay ((word) 1000000);
	spinrate = (double) (spins - s0)
	    / ((double) ((Ticks () - t0) & 0xffffffffUL) / TicksPerSec ());
	printf ("gdsrecv -spin: %.0f counts/s with nothing else to do\n",
		spinrate);
    }
    memset (&logic, 0, sizeof (logic));
    logic.fd = 4;
    logic.link = -1;
    for (i = 0; i <= nrender; i++)
    {
	nd = i < nrender ? &nodes[i] : &logic;
	if (i < nrender)
	{
	    memset (nd, 0, sizeof (*nd));
	    nd->fd = 6 + 2*i;
	}
	nd->rows = rows;
	nd->holes = holes;
	nd->x0 = 0;
	nd->x1 = GDS_SRC_W;
	nd->link = -1;
	if (i < nrender && dumblink[i] >= 0)
	{
	    nd->link = dumblink[i];
	    if (!UseLink (nd->link))
	    {
		fprintf (stderr, "gdsrecv: link %d cannot be used in dumb "
			 "mode\n", nd->link);
		return 2;
	    }
	}
	if (i < nrender)
	{
	    /* a reader process and a buffer per render node: its next */
	    /*  image comes over its link while this loop places others */
	    nd->rowbytes = STRIPMSG_PIXBYTES (STRIPMSG_SINGLE, GDS_SRC_W);
	    nd->rows = (unsigned char *) malloc ((size_t) nd->rowbytes);
	    nd->holes = (unsigned char *) malloc (4 * STRIPMSG_MAXHOLES);
	    if (!nd->rows || !nd->holes
		|| ((unsigned long) nd->rows >= VRAM_BASE
		    && (unsigned long) nd->rows < VRAM_END))
	    {
		fprintf (stderr, "gdsrecv: no buffer for render node %d\n", i);
		return 2;
	    }
	    InitSemaphore (&nd->full, 0);
	    InitSemaphore (&nd->empty, 1);
	    if (!Fork (4000, (VoidFnPtr) Reader, sizeof (node_t *), nd))
	    {
		fprintf (stderr, "gdsrecv: cannot start the reader of node %d\n",
			 i);
		return 2;
	    }
	}
    }
    for (;;)
    {
	LT_START ();
	if (!ReadAll (logic.fd, hdr, STRIPMSG_HDRSIZE))
	    break;		/* LOGIC has ended */
	LT_ADD (0);
	if (!StripMsg_GetHeader (hdr, &msg))
	{
	    fprintf (stderr, "gdsrecv: LOGIC: bad message magic at frame %ld\n",
		     frame);
	    return 3;
	}
	prev = vram + PAGE_OFF (frame % NPAGES);	/* page of frame-1 */
	if (msg.flags & STRIPMSG_WANTSCREEN)
	{
	    /* the image shown, back in 320x200 (as PatchHole reads it) */
	    for (y = 0; y < GDS_SRC_H; y++)
	    {
		y0 = ((long) y * 12 + 4) / 5;
		for (x = 0; x < GDS_SRC_W; x++)
		    src320[y * GDS_SRC_W + x] = prev[y0 * GDS_OUT_W + 2*x];
	    }
	    if (!WriteAll (5, src320, (long) GDS_SRC_W * GDS_SRC_H))
	    {
		fprintf (stderr, "gdsrecv: cannot send the screen to LOGIC\n");
		return 3;
	    }
	    wants++;
	    continue;
	}
	if (msg.frame != frame)
	{
	    fprintf (stderr, "gdsrecv: LOGIC: got frame %ld, expected %ld\n",
		     msg.frame, frame);
	    return 3;
	}
	nd = &logic;
	if (msg.flags & STRIPMSG_DELEGATE)
	{
	    if (msg.x0 < 0 || msg.x0 >= nrender)
	    {
		fprintf (stderr, "gdsrecv: frame %ld delegated to node %d\n",
			 frame, msg.x0);
		return 3;
	    }
	    nd = &nodes[msg.x0];
	    LT_START ();
	    Wait (&nd->full);		/* read by its Reader */
	    LT_ADD (1);
	    msg = nd->msg;
	    st = nd->state;
	    if (st == RD_OK && msg.frame != frame)
	    {
		fprintf (stderr, "gdsrecv: render node %d: no image for "
			 "frame %ld\n", (int) (nd - nodes), frame);
		return 3;
	    }
	}
	else
	{
	    nd->msg = msg;
	    LT_START ();
	    st = ReadBody (nd);
	    LT_ADD (1);
	}
	if (st != RD_OK)
	{
	    fprintf (stderr, "gdsrecv: bad image for frame %ld (%s, %d)\n",
		     frame, nd == &logic ? "LOGIC" : "render node", st);
	    return 3;
	}

	/* the page shown by frame-3, free once frame-2 is shown */
	page = (int) ((frame + 1) % NPAGES);
	back = vram + PAGE_OFF (page);
	LT_START ();
	Wait (&flipdone);
	LT_ADD (2);
	LT_START ();
	newpal = 0;
	if (msg.flags & STRIPMSG_PALETTE)
	{
	    newpal = !havepal || memcmp (palette, nd->pal, 768);
	    memcpy (palette, nd->pal, 768);
	    havepal = 1;
	}
	if (!havepal)
	{
	    fprintf (stderr, "gdsrecv: frame %ld without a palette\n", frame);
	    return 3;
	}
	single = (msg.flags & STRIPMSG_SINGLE) != 0;
	if (noplace && nd != &logic)
	    ;			/* -noplace: received only */
	else if (single)
	    GdsFast_PlaceStripSingle (nd->rows, 0, GDS_SRC_W, back, GDS_OUT_W);
	else if (nd == &logic)
	    GDS_PlaceStrip (nd->rows, 0, GDS_SRC_W, back, GDS_OUT_W);
	else
	{
	    fprintf (stderr, "gdsrecv: frame %ld: a render node sent a "
		     "doubled image\n", frame);
	    return 3;
	}
	if (framelog)
	    for (y = 0; y < GDS_SRC_H; y++)
		for (x = 0; x < GDS_SRC_W; x++)
		    src320[y*GDS_SRC_W + x] = single
			? nd->rows[(long) y*GDS_SRC_W + x]
			: nd->rows[(long) y*2*GDS_SRC_W + 2*x];
	for (h = 0; h < nd->nholes; h++)
	    PatchHole (back, prev, nd->holes[4*h] | (nd->holes[4*h+1] << 8),
		       nd->holes[4*h+2]);
	nd->bytes += (double) (STRIPMSG_HDRSIZE
			       + ((msg.flags & STRIPMSG_PALETTE) ? 768 : 0)
			       + STRIPMSG_PIXBYTES (msg.flags, msg.width)
			       + (nd->nholes ? 4 + 4 * nd->nholes : 0));
	nd->frames++;
	LT_ADD (3);
	if (nd != &logic)
	    Signal (&nd->empty);	/* its Reader may read the next one */

	fl = &flips[frame % NPAGES];
	fl->page = page;
	fl->newpal = newpal;
	if (newpal)
	    memcpy (fl->pal, palette, 768);
	Signal (&flipreq);

	if (framelog)
	{
	    LT_START ();
	    crc320 = CRC32_Update (0, src320, (long) GDS_SRC_W * GDS_SRC_H);
	    crc320 = CRC32_Update (crc320, palette, 768);
	    crc640 = CRC32_Update (0, back, PAGE_BYTES);
	    crc640 = CRC32_Update (crc640, palette, 768);
	    fprintf (framelog, "%ld %08lx %08lx\n", frame, crc320, crc640);
	    fflush (framelog);
	    LT_ADD (4);
	}
	frame++;
    }
    for (i = 0; i < NPAGES - 2; i++)
	Wait (&flipdone);
    dt = (Ticks () - first_shown) & 0xffffffffUL;
    if (frame)
	printf ("gdsrecv -logic, ms/frame: wait for LOGIC %.1f, read the image "
		"%.1f, wait for a page %.1f, place %.1f, frame log %.1f\n",
		1000.0 * lt[0] / TicksPerSec () / frame,
		1000.0 * lt[1] / TicksPerSec () / frame,
		1000.0 * lt[2] / TicksPerSec () / frame,
		1000.0 * lt[3] / TicksPerSec () / frame,
		1000.0 * lt[4] / TicksPerSec () / frame);
    if (framelog)
	fclose (framelog);
    secs = (double) dt / (double) TicksPerSec ();
    printf ("gdsrecv -logic: %ld frames, %.1f s after the first one "
	    "(%.2f fps), %d render nodes, %ld screens sent back\n", frame,
	    secs, secs > 0 ? (frame - 1) / secs : 0.0, nrender, wants);
    if (frame > steady + 1)
    {
	/* after the start (maps loaded on the render nodes) */
	dt = (last_shown - steady_shown) & 0xffffffffUL;
	secs = (double) dt / (double) TicksPerSec ();
	printf ("gdsrecv -logic: frames %ld to %ld, %.1f s (%.2f fps)\n",
		steady, frame - 1, secs,
		secs > 0 ? (frame - 1 - steady) / secs : 0.0);
	if (spin && secs > 0 && spinrate > 0 && frame - 1 > steady)
	{
	    double	left = (double) (spins - spin_steady) / secs / spinrate;

	    printf ("gdsrecv -spin: from frame %ld, %.0f%% of the processor "
		    "left over, %.1f ms/frame used\n", steady, 100.0 * left,
		    1000.0 * secs * (1.0 - left) / (frame - 1 - steady));
	}
    }
    total = 0;
    for (i = -1; i < nrender; i++)
    {
	nd = i < 0 ? &logic : &nodes[i];
	total += nd->bytes;
	printf ("  %-6s %6ld frames  %8.0f bytes/frame  %6.0f KB/s\n",
		i < 0 ? "LOGIC" : "node", nd->frames,
		nd->frames ? nd->bytes / nd->frames : 0.0,
		secs > 0 ? nd->bytes / secs / 1024.0 : 0.0);
    }
    printf ("  total %.0f KB/s into the GDS-II\n",
	    secs > 0 ? total / secs / 1024.0 : 0.0);
    /* -dumb: a reader still in LinkIn when the program ends takes the
       GDS-II down (found in the emulator): wait for each one to read the
       end of its stream, then give its link back */
    for (i = 0; i < nrender; i++)
    {
	nd = &nodes[i];
	if (nd->link < 0)
	    continue;
	for (;;)
	{
	    Wait (&nd->full);
	    if (nd->state != RD_OK)
		break;
	    Signal (&nd->empty);
	}
	FreeLink (nd->link);
    }
    return 0;
}

static void Usage (void)
{
    fprintf (stderr, "usage: gdsrecv [-n] [-f] [-framelog file] [-group k] "
	     "-strip x0:x1 [-fd n] -strip ...\n"
	     "       gdsrecv [-n] [-f] [-framelog file] [-steady f] [-dumb i L]... -logic N\n");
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
    int		nlogic = 0;

    for (i = 0; i < MAXNODES; i++)
    {
	dumblink[i] = -1;
	nodes[i].link = -1;
    }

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
	else if (!strcmp (argv[i], "-dumb") && i+2 < argc)
	{
	    n = atoi (argv[++i]);
	    if (n < 0 || n >= MAXNODES)
		Usage ();
	    dumblink[n] = atoi (argv[++i]);
	}
	else if (!strcmp (argv[i], "-noplace"))
	    noplace = 1;
	else if (!strcmp (argv[i], "-spin"))
	    spin = 1;
	else if (!strcmp (argv[i], "-steady") && i+1 < argc)
	    steady = atol (argv[++i]);
	else if (!strcmp (argv[i], "-logic") && i+1 < argc)
	    nlogic = atoi (argv[++i]);
	else if (!strcmp (argv[i], "-group") && i+1 < argc)
	    groups = atoi (argv[++i]);
	else if (!strcmp (argv[i], "-fd") && i+1 < argc && numnodes > 0)
	    fds[numnodes-1] = atoi (argv[++i]);
	else
	    Usage ();
    }
    if (nlogic)
    {
	/* one full-width buffer: the frames come one at a time */
	if (nlogic < 0 || nlogic > MAXNODES || numnodes)
	    Usage ();
	numnodes = 1;
	x0s[0] = 0;
	x1s[0] = GDS_SRC_W;
	fds[0] = 4;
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
	    nodes[n].link = -1;	/* -dumb is for -logic only */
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
    if (nlogic)
	return LogicLoop (nlogic, framelog, nodes[0].rows, nodes[0].holes);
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
