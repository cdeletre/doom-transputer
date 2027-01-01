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
 * return before its image.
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
static long		delegated;	/* frames delegated so far */
static boolean		pending[DL_MAXNODES];
static long		pendingserial[DL_MAXNODES];

/* allocated by DL_Init in these modes only (memory of a 2 MB node) */
static rsnap_t*		snapp;
static unsigned char*	sbuf;		/* 4 + RS_MAXBYTES */
static unsigned char*	rbuf;		/* 4 + 4*DL_MAXRET */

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
    long	n, k, idx;

    if (!pending[i])
	return;
    pending[i] = false;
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
    if (pendingserial[i] != RS_LevelSerial ())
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
	ReadReturn (i, 1);
}

/* at exit: the render nodes still working write their returns; read */
/*  them so that none of them fails on a closed link */
static void DL_AtExit (void)
{
    int		i;

    for (i = 0; i < numrender; i++)
	ReadReturn (i, 0);
}

void DL_Init (void)
{
    int		p;

    p = M_CheckParm ("-logic");
    if (p && p < myargc-1)
    {
	numrender = atoi (myargv[p+1]);
	if (numrender < 1 || numrender > DL_MAXNODES)
	    I_Error ("bad -logic %d (1 to %d render nodes)", numrender,
		     DL_MAXNODES);
	atexit (DL_AtExit);
    }
    p = M_CheckParm ("-logicevery");
    if (p && p < myargc-1)
	logicevery = atoi (myargv[p+1]);
    renderonly = M_CheckParm ("-renderonly") != 0;
    if (renderonly && numrender)
	I_Error ("-logic and -renderonly together");
    if (renderonly || numrender)
    {
	snapp = Z_Malloc (sizeof (rsnap_t), PU_STATIC, 0);
	sbuf = Z_Malloc (4 + RS_MAXBYTES, PU_STATIC, 0);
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
    RS_Capture (snapp, I_GetFrameNumber ());
}

/* LOGIC: ... sent to the next render node once D_Display knows whether */
/*  it redraws the border after the messages */
void DL_Send (boolean borderafter)
{
    int		i = (int) (delegated % numrender);
    long	n;

    delegated++;
    ReadReturn (i, 1);
    snapp->borderafter = borderafter;
    n = RS_Encode (snapp, sbuf + 4, RS_MAXBYTES);
    if (n < 0)
	I_Error ("DL_Delegate: snapshot larger than %ld bytes", RS_MAXBYTES);
    RS_StatsAdd (n, snapp->nummobjs);
    PutLE (sbuf, n);
    if (!I_LinkWrite (DL_TONODE (i), sbuf, 4 + n))
	I_Error ("DL_Delegate: render node %d stopped", i);
    pending[i] = true;
    pendingserial[i] = RS_LevelSerial ();
    I_SetDelegate (i);
}

/* the image shown, back from the GDS-II into screens[0] */
static void ScreenBack (void)
{
    I_SendWantScreen ();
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
	ScreenBack ();
}

/* LOGIC, before drawing a frame itself: the render nodes' lines seen. */
/*  (Not the image shown: LOGIC's status bar is drawn over its own last */
/*  frame, a widget erasing the size of what it drew last.) */
void DL_OwnFrame (boolean wipe)
{
    (void) wipe;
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
	    if (n == DL_MAXRET)
		I_Error ("SendMapped: more than %d lines seen in one frame",
			 DL_MAXRET);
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
    long	n;

    for (;;)
    {
	if (!I_LinkRead (DL_SNAPIN, sbuf, 4))
	{
	    /* LOGIC has ended: flush the last image and stop */
	    I_ShutdownGraphics ();
	    exit (0);
	}
	n = M_ReadLongLE (sbuf);
	if (n <= 0 || n > RS_MAXBYTES || !I_LinkRead (DL_SNAPIN, sbuf, n))
	    I_Error ("DL_RenderLoop: bad snapshot message (%ld bytes)", n);
	if (!RS_Decode (snapp, sbuf, n))
	    I_Error ("DL_RenderLoop: bad snapshot (%ld bytes)", n);

	/* a new map, or the same one loaded again (death, new game) */
	if (!loaded || snapp->levelserial != loadedserial)
	{
	    LoadMap (snapp);
	    loaded = true;
	    loadedserial = snapp->levelserial;
	}
	RS_Apply (snapp);
	I_SetFrameNumber (snapp->frame);
	framecount = (int) snapp->framecount;

	/* as a frame of this node in -interleave, drawn whole: border, */
	/*  status bar, view, messages */
	fullscreen = viewheight == 200;
	if (scaledviewwidth != 320)
	    R_DrawViewBorder ();
	/* the status bar as on its first frame after ST_Start: a widget */
	/*  redrawn on a later refresh would first erase itself from the */
	/*  background screen, which lacks the arms box (st_lib.c) */
	ST_Start ();
	ST_SetTicked (snapp->st_faceindex, snapp->st_keyboxes, fullscreen);
	ST_Drawer (fullscreen, true);
	ST_RedoArms (snapp->st_armsmask);
	I_UpdateNoBlit ();
	I_MarkView ();
	R_RenderPlayerView (&players[displayplayer]);
	HU_Drawer ();
	if (snapp->borderafter && scaledviewwidth != 320)
	    R_DrawViewBorder ();	/* over the messages, as D_Display */

	SendMapped ();
	I_FinishUpdate ();
    }
}
