/*
 * d_logic.c -- central logic node: the game logic on one node (LOGIC),
 * the drawing of the ordinary game frames on render-only nodes.
 *
 *   -logic N     this node plays the game; each ordinary game frame is
 *                delegated to render node k mod N (k-th delegated frame):
 *                the node gets a snapshot (r_snap.h), the GDS-II gets
 *                "frame f delegated to node i" instead of the image.  The
 *                other frames (wipes, intermission, pages, automap, menu,
 *                pause, and a frame after which a wipe is due) are drawn
 *                here, as on a single node.
 *   -renderonly  this node runs no game logic: it loads the geometry of
 *                the map named in each snapshot, applies the snapshot,
 *                draws, returns the lines it saw for the first time (the
 *                automap's ML_MAPPED) and sends the image to the GDS-II.
 *
 * Links (file descriptors on the PC, set up by gds_sim -logic):
 *   LOGIC:  3 to the GDS-II (strips), 4 from the GDS-II (screen sent
 *           back), 5+2i to render node i (snapshots), 6+2i from it
 *           (lines seen).
 *   render: 3 to the GDS-II, 4 snapshots in, 5 lines seen out.
 * A message is a 4-byte little-endian length, then the bytes.
 *
 * Order, so that no link waits for another in a loop: LOGIC reads node
 * i's return for its last frame before sending it a new snapshot, and
 * all returns before drawing a frame itself; a render node writes its
 * image, then its return. Every write may wait for its reader (Helios
 * pipes; the PC's pipes buffer 64 KB and hide it): with the return
 * first, the node would wait for LOGIC, LOGIC for the GDS-II and the
 * GDS-II for the node's image.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "d_event.h"
#include "d_player.h"
#include "i_system.h"
#include "i_video.h"
#include "m_argv.h"
#include "m_swap.h"
#include "z_zone.h"
#include "p_setup.h"
#include "r_local.h"
#include "r_state.h"
#include "hu_stuff.h"
#include "st_stuff.h"
#include "v_video.h"
#include "r_snap.h"
#include "d_logic.h"
#include "w_wad.h"

#define DL_MAXNODES	32
#define DL_GDSIN	4		/* LOGIC: screen back from the GDS-II */
#define DL_SNAPIN	4		/* render node: snapshots */
#define DL_RETOUT	5		/* render node: lines seen */
#define DL_TONODE(i)	(5 + 2*(i))
#define DL_FROMNODE(i)	(6 + 2*(i))
#define DL_MAXRET	8192		/* lines seen in one frame */

extern int	framecount;
extern boolean	advancedemo;
extern boolean	setsizeneeded;
void R_ExecuteSetViewSize (void);

static int		numrender;	/* -logic N */
static boolean		renderonly;
static int		logicevery;	/* -logicevery k: frames f%k==0 here */

/* -logicprof: seconds (clock) spent in each step, printed at the end */
#include <time.h>
/* Helios 1.31: CLK_TCK (100), no CLOCKS_PER_SEC (as d_main.c) */
#ifndef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC	CLK_TCK
#endif
#ifdef __TRAN
/* as Helios <asm.h>, which cannot be included here (helios.h defines */
/*  byte, as doomtype.h) */
extern int _operate (int op, ...);
#define ldpri_()	_operate(0x1e)
#define ldtimer_()	_operate(0x22)
#endif
static boolean		logicprof;
static double		pt[22], pt0;
static double		sendend;	/* -logicprof: end of the last DL_Send */

/* -logictrace F N (with -logicprof): each step of frames F to F+N-1 with */
/*  its start and end, microseconds of this node's own timer, printed at */
/*  the end as "LT step frame start end" (a render node's wait for a */
/*  snapshot carries its previous frame) */
typedef struct { int k; long frame, t0, t1; } dl_trace_t;
static dl_trace_t*	trace;
static int		ntrace, maxtrace;
static long		tracefirst, tracecount;

static double DL_Now (void)
{
#ifdef __TRAN
    /* the transputer timer: 1 us at high priority, 64 us at low */
    return (double) (unsigned long) (unsigned int) ldtimer_ ()
	/ (ldpri_ () ? 15625.0 : 1000000.0);
#else
    return (double) clock () / CLOCKS_PER_SEC;
#endif
}

/* -logicprof: parts of a step, timed from the previous DL_Split (k < 0: */
/*  start), for r_snapcap.c */
static double		split0;

void DL_Split (int k)
{
    double	now;

    if (!logicprof)
	return;
    now = DL_Now ();
    if (k >= 0 && k < 16)
	pt[k] += now - split0;
    split0 = now;
}

static void PT_Add (int k)
{
    double	now = DL_Now ();
    long	f;

    pt[k] += now - pt0;
    f = I_GetFrameNumber ();
    if (trace && ntrace < maxtrace && f >= tracefirst
	&& f < tracefirst + tracecount)
    {
	trace[ntrace].k = k;
	trace[ntrace].frame = f;
	trace[ntrace].t0 = (long) (pt0 * 1e6);
	trace[ntrace].t1 = (long) (now * 1e6);
	ntrace++;
    }
}
/* -logicprof, for d_main.c and w_wad.c: DL_ProfStart (k), then */
/*  DL_ProfEnd (k) adds the time since to post k, a part of others */
static double		ptstart[22];

void DL_ProfStart (int k)
{
    if (logicprof)
	ptstart[k] = DL_Now ();
}

void DL_ProfEnd (int k)
{
    double	t;

    if (!logicprof)
	return;
    t = pt0;
    pt0 = ptstart[k];
    PT_Add (k);
    pt0 = t;
}

static const char*	ptname[22] = {
    "LOGIC: wait for a return", "LOGIC: write a snapshot",
    "LOGIC: screen back", "LOGIC: capture",
    "node: wait for a snapshot", "node: map + apply",
    "node: status bar", "node: view + messages",
    "node: write the image", "node: write the return",
    "node: decode (in map + apply)", "node: load a map (in map + apply)",
    "capture: player, bar, messages", "capture: sectors and sides",
    "capture: animations", "capture: things",
    "LOGIC: wait for the GDS-II", "LOGIC: encode",
    "LOGIC: game and the rest", "LOGIC: game tic (in the rest)",
    "LOGIC: finish update (in the rest)", "WAD read (in the others)" };
#define PT_START()	(pt0 = logicprof ? DL_Now () : 0)
#define PT_ADD(k)	(logicprof ? (PT_Add (k), 0) : 0)

static void PrintProf (int first, int last, long frames)
{
    int		k;

    if (!logicprof)
	return;
    fprintf (stderr, "LOGICPROF %ld frames\n", frames);
    for (k = first; k <= last; k++)
	fprintf (stderr, "LOGICPROF %-28s %9.3f s  %7.1f ms/frame\n", ptname[k],
		 pt[k], frames ? 1000.0 * pt[k] / frames : 0.0);
    for (k = 0; k < ntrace; k++)
	fprintf (stderr, "LT %d %ld %ld %ld\n", trace[k].k, trace[k].frame,
		 trace[k].t0, trace[k].t1);
}
static long		delegated;	/* frames delegated so far */
/* snapshots sent to each render node whose return has not been read, */
/*  oldest first: their level serials (-nodedepth: at most nodedepth) */
#define DL_MAXDEPTH	4
static int		pending[DL_MAXNODES];
static long		pendingserial[DL_MAXNODES][DL_MAXDEPTH];
static int		nodedepth = 1;

/* allocated by DL_Init in these modes only (memory of a 2 MB node) */
static rsnap_t*		snapp;
static unsigned char*	sbuf;		/* 4 + RS_MAXBYTES */
static unsigned char*	sbufs[DL_MAXNODES];	/* LOGIC: one per render */
						/*  node, sent in the background */
static unsigned char*	rbuf;		/* 4 + 4*DL_MAXRET (render node: */
static long		rbufmax;	/*  4 + 4*rbufmax, see LoadMap) */

/* LOGIC: the GDS-II sends one byte for each frame it has done, and */
/*  LOGIC sends frame f only once frame f - gdswindow is done: at most */
/*  gdswindow images wait at the GDS-II, which has a buffer per render */
/*  node and a few spare ones. Without it, a fast relay near the GDS-II */
/*  runs rounds ahead of the grid nodes whose images come through it, */
/*  and the GDS-II has nowhere to put them: everything stops. */
static long		gdsshown;	/* bytes read: frames done */
static long		gdswindow;	/* -gdswindow, default numrender+2 */

static void GdsCredit (void)
{
    unsigned char	c;

    if (!I_LinkRead (DL_GDSIN, &c, 1))
	I_Error ("DL: the GDS-II has stopped");
    gdsshown++;
}

static long		gdswaits;	/* -logicprof: times GdsWindow waited */

static void GdsWindow (void)
{
    long	f = I_GetFrameNumber ();

    if (f - gdsshown < gdswindow)
	return;
    PT_START ();
    while (f - gdsshown >= gdswindow)
	GdsCredit ();
    PT_ADD (16);
    gdswaits++;
}

static void PutLE (unsigned char* p, long v)
{
    unsigned long	u = (unsigned long) v;

    p[0] = (unsigned char) (u & 255);
    p[1] = (unsigned char) ((u >> 8) & 255);
    p[2] = (unsigned char) ((u >> 16) & 255);
    p[3] = (unsigned char) ((u >> 24) & 255);
}

boolean DL_Logic (void)
{
    return numrender > 0;
}

boolean DL_RenderOnly (void)
{
    return renderonly;
}

/* LOGIC: node i's "lines seen" for the last frame it was given; lines */
/*  of an earlier map are dropped.  fatal = 0 at exit: stop quietly. */
static void ReadReturn (int i, int fatal)
{
    long	n, k, idx, serial;

    if (!pending[i])
	return;
    serial = pendingserial[i][0];
    pending[i]--;
    for (k = 0; k < pending[i]; k++)
	pendingserial[i][k] = pendingserial[i][k+1];
    if (!I_LinkRead (DL_FROMNODE (i), rbuf, 4))
    {
	if (fatal)
	    I_Error ("DL: render node %d stopped", i);
	return;
    }
    n = M_ReadLongLE (rbuf);
    if (n < 0 || n > DL_MAXRET)
    {
	if (fatal)
	    I_Error ("DL: bad return from render node %d (%ld lines)", i, n);
	return;
    }
    if (n && !I_LinkRead (DL_FROMNODE (i), rbuf, 4*n))
    {
	if (fatal)
	    I_Error ("DL: render node %d stopped", i);
	return;
    }
    if (serial != RS_LevelSerial ())
	return;
    for (k = 0; k < n; k++)
    {
	idx = M_ReadLongLE (rbuf + 4*k);
	if (idx < 0 || idx >= numlines)
	{
	    if (fatal)
		I_Error ("DL: bad line %ld from render node %d", idx, i);
	    return;
	}
	lines[idx].flags |= ML_MAPPED;
    }
}

void DL_CollectAll (void)
{
    int		i;

    for (i = 0; i < numrender; i++)
	while (pending[i])
	    ReadReturn (i, 1);
}

/* at exit: the render nodes still working write their returns; read */
/*  them so that none of them fails on a closed link */
static void DL_AtExit (void)
{
    int		i;

    for (i = 0; i < numrender; i++)
	while (pending[i])
	    ReadReturn (i, 0);
    PrintProf (0, 3, delegated);
    PrintProf (12, 15, delegated);
    PrintProf (16, 21, delegated);
    if (logicprof)
	fprintf (stderr, "LOGICPROF window of %ld frames: waited %ld times\n",
		 gdswindow, gdswaits);
}

void DL_Init (void)
{
    int		p;

    /* first: its end at exit comes after DL_AtExit's last returns */
    I_DLinkInit (4 + (RS_MAXBYTES > 4*DL_MAXRET ? RS_MAXBYTES : 4*DL_MAXRET),
		 DL_SNAPIN, DL_RETOUT, DL_TONODE (0), DL_FROMNODE (0));
    p = M_CheckParm ("-logic");
    if (p && p < myargc-1)
    {
	numrender = atoi (myargv[p+1]);
	if (numrender < 1 || numrender > DL_MAXNODES)
	    I_Error ("bad -logic %d (1 to %d render nodes)", numrender,
		     DL_MAXNODES);
	atexit (DL_AtExit);
	gdswindow = numrender + 2;
    }
    p = M_CheckParm ("-gdswindow");
    if (p && p < myargc-1)
    {
	gdswindow = atol (myargv[p+1]);
	if (gdswindow < 1)
	    I_Error ("bad -gdswindow %ld", gdswindow);
    }
    /* -nodedepth D: up to D snapshots sent to a render node before its */
    /*  oldest return is read (1: one at a time). With 2, the next one */
    /*  travels through the relays while the node draws. The images are */
    /*  the same; the GDS-II window must then cover D frames per node. */
    p = M_CheckParm ("-nodedepth");
    if (p && p < myargc-1)
    {
	nodedepth = atoi (myargv[p+1]);
	if (nodedepth < 1 || nodedepth > DL_MAXDEPTH)
	    I_Error ("bad -nodedepth %d (1 to %d)", nodedepth, DL_MAXDEPTH);
    }
    p = M_CheckParm ("-logicevery");
    if (p && p < myargc-1)
	logicevery = atoi (myargv[p+1]);
    logicprof = M_CheckParm ("-logicprof") != 0;
    {
	int	p = M_CheckParm ("-logictrace");

	if (logicprof && p && p + 2 < myargc)
	{
	    tracefirst = atol (myargv[p+1]);
	    tracecount = atol (myargv[p+2]);
	    maxtrace = (int) (tracecount * 16 + 16);
	    trace = malloc ((size_t) maxtrace * sizeof (*trace));
	    if (!trace)
		I_Error ("-logictrace: no memory for %d steps", maxtrace);
	}
    }
    renderonly = M_CheckParm ("-renderonly") != 0;
    if (renderonly && M_CheckParm ("-wadstat"))
	w_statclock = DL_Now;
    if (renderonly && numrender)
	I_Error ("-logic and -renderonly together");
    if (renderonly || numrender)
    {
	snapp = Z_Malloc (sizeof (rsnap_t), PU_STATIC, 0);
	sbuf = Z_Malloc (4 + RS_MAXBYTES, PU_STATIC, 0);
	if (numrender)
	    rbuf = Z_Malloc (4 + 4*DL_MAXRET, PU_STATIC, 0);
    }
}

/* LOGIC: may the coming frame go to a render node?  Only a game frame */
/*  with the view and nothing over it, and with no state change due: */
/*  the next frame would then be a wipe, which starts from this one. */
boolean DL_CanDelegate (boolean wipe)
{
    int		i;

    if (!numrender || wipe || gamestate != GS_LEVEL || !gametic
	|| automapactive || menuactive || paused
	|| gameaction != ga_nothing || advancedemo)
	return false;
    if (logicevery > 0 && I_GetFrameNumber () % logicevery == 0)
	return false;		/* test: this one on LOGIC */
    for (i = 0; i < MAXPLAYERS; i++)
	if (playeringame[i] && players[i].playerstate == PST_REBORN)
	    return false;
    return true;
}

/* LOGIC: the snapshot of the coming frame, taken where the view would */
/*  be drawn (framecount not yet counted) */
void DL_Delegate (void)
{
    /* from the end of the last DL_Send: the game tic, D_Display... */
    if (logicprof && sendend > 0)
    {
	pt0 = sendend;
	PT_ADD (18);
    }
    PT_START ();
    RS_Capture (snapp, I_GetFrameNumber ());
    PT_ADD (3);
}

/* LOGIC: ... sent to the next render node once D_Display knows whether */
/*  it redraws the border after the messages */
void DL_Send (boolean borderafter)
{
    int		i = (int) (delegated % numrender);
    long	n;

    delegated++;
    GdsWindow ();
    PT_START ();
    while (pending[i] >= nodedepth)
	ReadReturn (i, 1);	/* the oldest: this node has room again */
    PT_ADD (0);
    snapp->borderafter = borderafter;
    /* the node's last snapshot is written: its return came after it */
    if (!I_LinkAsyncWait (i))
	I_Error ("DL_Delegate: render node %d stopped", i);
    if (!sbufs[i])
	sbufs[i] = Z_Malloc (4 + RS_MAXBYTES, PU_STATIC, 0);
    PT_START ();
    n = RS_Encode (snapp, sbufs[i] + 4, RS_MAXBYTES);
    PT_ADD (17);
    if (n < 0)
	I_Error ("DL_Delegate: snapshot larger than %ld bytes", RS_MAXBYTES);
    RS_StatsAdd (n, snapp->nummobjs);
    PutLE (sbufs[i], n);
    PT_START ();
    if (!I_LinkWriteAsync (i, DL_TONODE (i), sbufs[i], 4 + n))
	I_Error ("DL_Delegate: render node %d stopped", i);
    PT_ADD (1);
    pendingserial[i][pending[i]++] = RS_LevelSerial ();
    I_SetDelegate (i);
    if (logicprof)
	sendend = DL_Now ();
}

/* the image shown, back from the GDS-II into screens[0] */
static void ScreenBack (void)
{
    I_SendWantScreen ();
    while (gdsshown < I_GetFrameNumber ())
	GdsCredit ();		/* sent before the screen */
    if (!I_LinkRead (DL_GDSIN, screens[0], (long) SCREENWIDTH*SCREENHEIGHT))
	I_Error ("DL: no screen from the GDS-II");
}

/* LOGIC, when a wipe starts: the melt starts from the last image shown, */
/*  which only the GDS-II has whole: a render node may have drawn it (a */
/*  state change that DL_CanDelegate could not foresee), and if LOGIC drew */
/*  it, its undrawn view pixels are still HOLEMARK in screens[0] */
void DL_WipeStart (void)
{
    if (numrender && I_GetFrameNumber () > 0)
    {
	PT_START ();
	ScreenBack ();
	PT_ADD (2);
    }
}

/* LOGIC, before drawing a frame itself: the render nodes' lines seen. */
/*  (Not the image shown: LOGIC's status bar is drawn over its own last */
/*  frame, a widget erasing the size of what it drew last.) */
void DL_OwnFrame (boolean wipe)
{
    (void) wipe;
    GdsWindow ();
    DL_CollectAll ();
}

/* -mappedlog f: at the end of -timedemo, one line number per line that */
/*  the automap would show (ML_MAPPED); on LOGIC, with the render nodes' */
void DL_MappedLog (void)
{
    int		p = M_CheckParm ("-mappedlog");
    FILE*	f;
    int		i;

    if (!p || p >= myargc-1)
	return;
    DL_CollectAll ();
    f = fopen (myargv[p+1], "w");
    if (!f)
	I_Error ("can't write %s", myargv[p+1]);
    for (i = 0; i < numlines; i++)
	if (lines[i].flags & ML_MAPPED)
	    fprintf (f, "%d\n", i);
    fclose (f);
}

/* render node: the map of the snapshot, geometry only */
static unsigned char*	mappedsent;	/* lines already returned */

static void LoadMap (const rsnap_t* s)
{
    gameepisode = (int) s->episode;
    gamemap = (int) s->map;
    gameskill = (skill_t) s->skill;
    gamestate = GS_LEVEL;
    p_geometryonly = true;
    P_SetupLevel (gameepisode, gamemap, 0, gameskill);
    mappedsent = Z_Malloc (numlines, PU_LEVEL, 0);
    memset (mappedsent, 0, (size_t) numlines);
    /* the returns: at most every line of this map (not DL_MAXRET: room */
    /*  for the textures in the zone of a 2 MB node) */
    if (rbuf)
	Z_Free (rbuf);
    rbufmax = numlines < DL_MAXRET ? numlines : DL_MAXRET;
    rbuf = Z_Malloc (4 + 4*rbufmax, PU_STATIC, 0);
    ST_Start ();
    HU_Start ();
    if (setsizeneeded)
	R_ExecuteSetViewSize ();
    R_FillBackScreen ();
}

/* render node: the lines that this frame marked for the first time */
static void SendMapped (void)
{
    long	i, n = 0;

    for (i = 0; i < numlines; i++)
	if ((lines[i].flags & ML_MAPPED) && !mappedsent[i])
	{
	    if (n == rbufmax)
		I_Error ("SendMapped: more than %ld lines seen in one frame",
			 rbufmax);
	    mappedsent[i] = 1;
	    PutLE (rbuf + 4 + 4*n, i);
	    n++;
	}
    PutLE (rbuf, n);
    /* LOGIC may have ended: not an error, the image still goes out */
    I_LinkWrite (DL_RETOUT, rbuf, 4 + 4*n);
}

void DL_RenderLoop (void)
{
    boolean	loaded = false;
    long	loadedserial = 0;
    boolean	fullscreen;
    long	n, frames = 0;

    for (;; frames++)
    {
	PT_START ();
	if (!I_LinkRead (DL_SNAPIN, sbuf, 4))
	{
	    /* LOGIC has ended: flush the last image and stop */
	    PrintProf (4, 11, frames);
	    PrintProf (21, 21, frames);
	    if (w_statclock)
		fprintf (stderr, "DL -wadstat: %ld lumps (%ld bytes) read in %.2f s "
			"after the map load, %ld frames\n", w_statreads,
			w_statbytes, w_statsecs, frames);
	    I_ShutdownGraphics ();
	    exit (0);
	}
	PT_ADD (4);
	PT_START ();
	n = M_ReadLongLE (sbuf);
	if (n <= 0 || n > RS_MAXBYTES || !I_LinkRead (DL_SNAPIN, sbuf, n))
	    I_Error ("DL_RenderLoop: bad snapshot message (%ld bytes)", n);
	if (!RS_Decode (snapp, sbuf, n))
	    I_Error ("DL_RenderLoop: bad snapshot (%ld bytes)", n);
	PT_ADD (10);

	/* a new map, or the same one loaded again (death, new game) */
	if (!loaded || snapp->levelserial != loadedserial)
	{
	    {
		double	t = pt0;

		PT_START ();
		LoadMap (snapp);
		PT_ADD (11);
		pt0 = t;
		w_statreads = w_statbytes = 0;
		w_statsecs = 0.0;
	    }
	    loaded = true;
	    loadedserial = snapp->levelserial;
	}
	RS_Apply (snapp);
	I_SetFrameNumber (snapp->frame);
	framecount = (int) snapp->framecount;
	PT_ADD (5);
	PT_START ();

	/* as a frame of this node in -interleave, drawn whole: border, */
	/*  status bar, view, messages */
	fullscreen = viewheight == 200;
	if (scaledviewwidth != 320)
	    R_DrawViewBorder ();
	/* the status bar as on its first frame after ST_Start: a widget */
	/*  redrawn on a later refresh would first erase itself from the */
	/*  background screen, which lacks the arms box (st_lib.c) */
	ST_Restart ();
	ST_SetTicked (snapp->st_faceindex, snapp->st_keyboxes, fullscreen);
	ST_Drawer (fullscreen, true);
	ST_RedoArms (snapp->st_armsmask);
	PT_ADD (6);
	PT_START ();
	I_UpdateNoBlit ();
	I_MarkView ();
	R_RenderPlayerView (&players[displayplayer]);
	HU_Drawer ();
	if (snapp->borderafter && scaledviewwidth != 320)
	    R_DrawViewBorder ();	/* over the messages, as D_Display */

	/* return first: LOGIC waits for it before this node's next */
	/*  snapshot, and the image may wait for the GDS-II */
	PT_ADD (7);
	PT_START ();
	SendMapped ();
	PT_ADD (9);
	PT_START ();
	I_FinishUpdate ();
	PT_ADD (8);
    }
}
