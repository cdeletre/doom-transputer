/*
 * r_snapcap.c -- central logic node: the world to and from a snapshot.
 *
 * RS_SaveBase keeps the sectors and sides as loaded from the WAD, before
 * any thing or special exists: it is the same on the LOGIC node and on a
 * render-only node, so a snapshot only carries what differs from it.
 * RS_Capture (LOGIC node) fills a snapshot from the live world.
 */
#include <stdio.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "d_player.h"
#include "i_system.h"
#include "z_zone.h"
#include "p_local.h"
#include "r_local.h"
#include "r_state.h"
#include "info.h"
#include "hu_lib.h"
#include "hu_stuff.h"
#include "st_stuff.h"
#include "r_sky.h"
#include "m_argv.h"
#include "r_snap.h"
#include "d_logic.h"

extern int	numtextures;
extern int	numflats;
extern int*	texturetranslation;
extern int*	flattranslation;
extern int	framecount;

/* the sizes copied into a snapshot must be the game's */
typedef char rs_check_powers[NUMPOWERS == RS_NUMPOWERS ? 1 : -1];
typedef char rs_check_psp[NUMPSPRITES == RS_NUMPSPRITES ? 1 : -1];
typedef char rs_check_ammo[NUMAMMO == RS_NUMAMMO ? 1 : -1];
typedef char rs_check_cards[NUMCARDS == RS_NUMCARDS ? 1 : -1];
typedef char rs_check_weapons[NUMWEAPONS == RS_NUMWEAPONS ? 1 : -1];
typedef char rs_check_players[MAXPLAYERS == RS_MAXPLAYERS ? 1 : -1];
typedef char rs_check_hulines[HU_MAXLINES == RS_HULINES ? 1 : -1];
typedef char rs_check_hulen[HU_MAXLINELENGTH + 1 == RS_HULEN ? 1 : -1];

/* level serial: changes on every map load, so that a late "lines seen" */
/*  return from a render node is not applied to the next map's lines */
static long	levelserial;

/* the base: sector and side fields that the renderer reads */
static rs_sector_t*	basesectors;
static rs_side_t*	basesides;

/* render node: what the last RS_Apply changed, to undo only that; after */
/*  a map load (RS_SaveBase), one full reset first */
static boolean		applyfull = true;
static int*		dirty;		/* sectors, sides, animations, things */
static int		ndsec, ndside, ndanim, ndthing;

static void GetSector (const sector_t* sec, rs_sector_t* x)
{
    x->floorheight = sec->floorheight;
    x->ceilingheight = sec->ceilingheight;
    x->floorpic = sec->floorpic;
    x->ceilingpic = sec->ceilingpic;
    x->lightlevel = sec->lightlevel;
}

static void GetSide (const side_t* side, rs_side_t* x)
{
    x->textureoffset = side->textureoffset;
    x->rowoffset = side->rowoffset;
    x->toptexture = side->toptexture;
    x->bottomtexture = side->bottomtexture;
    x->midtexture = side->midtexture;
}

/* the snapshot code is in use: only then the base is kept (memory of a */
/*  2 MB node in the other modes) */
int RS_Enabled (void)
{
    static int	enabled = -1;

    if (enabled < 0)
	enabled = M_CheckParm ("-logic") || M_CheckParm ("-renderonly")
	    || M_CheckParm ("-snapstats");
    return enabled;
}

/* P_SetupLevel, just after P_LoadSideDefs */
/* LOGIC: the first 16 bytes of each sector and side as they were loaded, */
/*  which hold every field the snapshot carries: RS_Capture compares those */
/*  first, as words, and the fields one by one only where they differ */
/*  (NULL if the layout does not allow it) */
#define RS_RAW	16
static unsigned int*	rawsec;
static unsigned int*	rawside;
static double		st_finesec, st_fineside;	/* -snapstats */

/* LOGIC: the sides that may change during the game, in index order: */
/*  those of the lines that have a special when the map is loaded */
/*  (switches and buttons, p_switch.c and p_spec.c; scrolling walls, */
/*  p_spec.c; sliding doors, p_doors.c; a switch used once loses its */
/*  special, not its side; a saved game changes no other side). RS_Capture */
/*  looks at these only: E1M7 has 129 of them for 1223 sides, which were */
/*  most of LOGIC's capture time. The PC build still looks at every other */
/*  side each frame and stops if one changed (check-logic). */
static int*		sidecand;
static int		numsidecand;
static unsigned char*	sidecandmark;	/* 1 for a side in sidecand */

/* cur (a sector or a side) still has its raw bytes, raw advanced past */
/*  them; a macro, with no multiplication: this runs on every sector and */
/*  side of the map each frame */
#ifdef __TRAN
#define RAW_SAME(cur, raw) \
    (((const unsigned int *) (cur))[0] == (raw)[0] \
     && ((const unsigned int *) (cur))[1] == (raw)[1] \
     && ((const unsigned int *) (cur))[2] == (raw)[2] \
     && ((const unsigned int *) (cur))[3] == (raw)[3])
#else
#define RAW_SAME(cur, raw)	(memcmp ((cur), (raw), RS_RAW) == 0)
#endif

void RS_SaveBase (void)
{
    int		i;

    if (!RS_Enabled ())
	return;
    levelserial++;
    applyfull = true;
    basesectors = Z_Malloc (numsectors * sizeof (*basesectors), PU_LEVEL, 0);
    basesides = Z_Malloc (numsides * sizeof (*basesides), PU_LEVEL, 0);
    for (i = 0; i < numsectors; i++)
    {
	GetSector (&sectors[i], &basesectors[i]);
	basesectors[i].index = i;
    }
    for (i = 0; i < numsides; i++)
    {
	GetSide (&sides[i], &basesides[i]);
	basesides[i].index = i;
    }
    rawsec = rawside = NULL;
    if (sizeof (sector_t) >= RS_RAW && sizeof (side_t) >= RS_RAW
	&& (char *) &sectors[0].lightlevel + sizeof (short)
	   <= (char *) &sectors[0] + RS_RAW
	&& (char *) &sides[0].midtexture + sizeof (short)
	   <= (char *) &sides[0] + RS_RAW)
    {
	rawsec = Z_Malloc (numsectors * RS_RAW, PU_LEVEL, 0);
	rawside = Z_Malloc (numsides * RS_RAW, PU_LEVEL, 0);
	for (i = 0; i < numsectors; i++)
	    memcpy (rawsec + 4*i, &sectors[i], RS_RAW);
	for (i = 0; i < numsides; i++)
	    memcpy (rawside + 4*i, &sides[i], RS_RAW);
    }
    sidecand = NULL;		/* RS_SaveLines, once the lines are loaded */
    numsidecand = 0;
}

/* LOGIC: after P_LoadLineDefs, the sides that may change (sidecand) */
void RS_SaveLines (void)
{
    int		i;

    if (!RS_Enabled ())
	return;
    sidecandmark = Z_Malloc (numsides + 1, PU_LEVEL, 0);
    memset (sidecandmark, 0, (size_t) numsides + 1);
    for (i = 0; i < numlines; i++)
	if (lines[i].special)
	{
	    if (lines[i].sidenum[0] >= 0 && lines[i].sidenum[0] < numsides)
		sidecandmark[lines[i].sidenum[0]] = 1;
	    if (lines[i].sidenum[1] >= 0 && lines[i].sidenum[1] < numsides)
		sidecandmark[lines[i].sidenum[1]] = 1;
	}
    numsidecand = 0;
    for (i = 0; i < numsides; i++)
	numsidecand += sidecandmark[i];
    sidecand = Z_Malloc ((numsidecand + 1) * sizeof (*sidecand), PU_LEVEL, 0);
    numsidecand = 0;
    for (i = 0; i < numsides; i++)
	if (sidecandmark[i])
	    sidecand[numsidecand++] = i;
}

/* a side that differs from the base */
static boolean SideChanged (int i)
{
    const side_t*	sd = &sides[i];
    const rs_side_t*	b;

    if (rawside && RAW_SAME (sd, rawside + 4*i))
	return false;
    b = &basesides[i];
    return sd->textureoffset != b->textureoffset
	|| sd->rowoffset != b->rowoffset
	|| sd->toptexture != b->toptexture
	|| sd->bottomtexture != b->bottomtexture
	|| sd->midtexture != b->midtexture;
}

const rs_sector_t* RS_BaseSectors (void)
{
    return basesectors;
}

const rs_side_t* RS_BaseSides (void)
{
    return basesides;
}

void RS_Capture (rsnap_t* s, long frame)
{
    player_t*	p = &players[displayplayer];	/* the view */
    player_t*	c = &players[consoleplayer];	/* the status bar */
    mobj_t*	mo;
    int		i, n, len;
    int		on, cl;
    char	lines[HU_MAXLINES][HU_MAXLINELENGTH+1];
    rs_sector_t	xs;
    rs_side_t	xd;

    DL_Split (-1);
    s->frame = frame;
    s->framecount = framecount;
    s->episode = gameepisode;
    s->map = gamemap;
    s->skill = gameskill;
    s->skytexture = skytexture;
    s->skyflatnum = skyflatnum;
    s->borderafter = 0;		/* set by DL_Send */
    s->levelserial = levelserial;
    s->deathmatch = deathmatch;
    s->netgame = netgame;
    s->consoleplayer = consoleplayer;
    s->displayplayer = displayplayer;

    /* view (R_SetupFrame) */
    mo = p->mo;
    s->viewx = mo ? mo->x : 0;
    s->viewy = mo ? mo->y : 0;
    s->viewangle = mo ? (long) mo->angle : 0;
    s->viewz = p->viewz;
    s->extralight = p->extralight;
    s->fixedcolormap = p->fixedcolormap;
    for (i = 0; i < NUMPOWERS; i++)
	s->powers[i] = p->powers[i];
    for (i = 0; i < NUMPSPRITES; i++)
    {
	s->psp[i].state = p->psprites[i].state
	    ? (long) (p->psprites[i].state - states) : -1;
	s->psp[i].sx = p->psprites[i].sx;
	s->psp[i].sy = p->psprites[i].sy;
    }

    /* status bar */
    s->health = c->health;
    s->armorpoints = c->armorpoints;
    s->armortype = c->armortype;
    s->readyweapon = c->readyweapon;
    for (i = 0; i < NUMAMMO; i++)
    {
	s->ammo[i] = c->ammo[i];
	s->maxammo[i] = c->maxammo[i];
    }
    for (i = 0; i < NUMCARDS; i++)
	s->cards[i] = c->cards[i];
    for (i = 0; i < NUMWEAPONS; i++)
	s->weaponowned[i] = c->weaponowned[i];
    s->damagecount = c->damagecount;
    s->bonuscount = c->bonuscount;
    s->cheats = c->cheats;
    for (i = 0; i < MAXPLAYERS; i++)
	s->frags[i] = c->frags[i];
    for (i = 0; i < NUMPOWERS; i++)
	s->st_powers[i] = c->powers[i];
    ST_GetTicked (&s->st_faceindex, s->st_keyboxes);
    ST_GetArms (s->st_armsmask);

    /* messages */
    HU_GetMessage (&on, &cl, lines);
    s->hu_on = on;
    s->hu_cl = cl;
    for (i = 0; i < HU_MAXLINES; i++)
    {
	for (len = 0; len < HU_MAXLINELENGTH && lines[i][len]; len++)
	    s->hu_lines[i][len] = lines[i][len];
	for ( ; len < RS_HULEN; len++)
	    s->hu_lines[i][len] = 0;
    }

    DL_Split (12);
    /* sectors and sides that differ from the base */
    n = 0;
    {
	const sector_t*		sec = sectors;
	const unsigned int*	raw = rawsec;

	for (i = 0; i < numsectors; i++, sec++, raw += 4)
	{
	    const rs_sector_t*	b;

	    if (raw && RAW_SAME (sec, raw))
		continue;
	    st_finesec++;
	    b = &basesectors[i];
	    if (sec->floorheight != b->floorheight
		|| sec->ceilingheight != b->ceilingheight
		|| sec->floorpic != b->floorpic || sec->ceilingpic != b->ceilingpic
		|| sec->lightlevel != b->lightlevel)
	    {
		GetSector (sec, &xs);
		xs.index = i;
		if (n == RS_MAXSECTORS)
		    I_Error ("RS_Capture: more than %d sectors changed",
			     RS_MAXSECTORS);
		s->sectors[n++] = xs;
	    }
	}
    }
    s->numsectors = n;
    n = 0;
    {
	int	k;

	if (!sidecand)
	    I_Error ("RS_Capture: no RS_SaveLines for this map");
	for (k = 0; k < numsidecand; k++)
	{
	    i = sidecand[k];
	    if (!SideChanged (i))
		continue;
	    st_fineside++;
	    GetSide (&sides[i], &xd);
	    xd.index = i;
	    if (n == RS_MAXSIDES)
		I_Error ("RS_Capture: more than %d sides changed", RS_MAXSIDES);
	    s->sides[n++] = xd;
	}
#ifndef __TRAN
	for (i = 0; i < numsides; i++)
	    if (!sidecandmark[i] && SideChanged (i))
		I_Error ("RS_Capture: side %d changed, on no line with a "
			 "special", i);
#endif
    }
    s->numsides = n;
    DL_Split (13);

    /* animated textures and flats */
    n = 0;
    for (i = 0; i < numtextures; i++)
	if (texturetranslation[i] != i)
	{
	    if (n == RS_MAXANIM)
		I_Error ("RS_Capture: more than %d animations", RS_MAXANIM);
	    s->anim[n].flat = 0;
	    s->anim[n].index = i;
	    s->anim[n++].value = texturetranslation[i];
	}
    for (i = 0; i < numflats; i++)
	if (flattranslation[i] != i)
	{
	    if (n == RS_MAXANIM)
		I_Error ("RS_Capture: more than %d animations", RS_MAXANIM);
	    s->anim[n].flat = 1;
	    s->anim[n].index = i;
	    s->anim[n++].value = flattranslation[i];
	}
    s->numanim = n;
    DL_Split (14);

    /* things, sector by sector, in thinglist order (the sprite sort */
    /*  keeps that order for things at the same distance) */
    n = 0;
    s->playermobj = -1;
    for (i = 0; i < numsectors; i++)
	for (mo = sectors[i].thinglist; mo; mo = mo->snext)
	{
	    rs_mobj_t*	x;

	    if (n == RS_MAXMOBJS)
		I_Error ("RS_Capture: more than %d things", RS_MAXMOBJS);
	    x = &s->mobjs[n];
	    x->sector = i;
	    x->x = mo->x;
	    x->y = mo->y;
	    x->z = mo->z;
	    x->angle = (long) mo->angle;
	    x->sprite = mo->sprite;
	    x->frame = mo->frame;
	    x->flags = mo->flags & (MF_SHADOW | MF_TRANSLATION);
	    if (mo == p->mo)
		s->playermobj = n;
	    n++;
	}
    s->nummobjs = n;
    DL_Split (15);
}

static void RestoreSector (int i)
{
    sectors[i].floorheight = basesectors[i].floorheight;
    sectors[i].ceilingheight = basesectors[i].ceilingheight;
    sectors[i].floorpic = (short) basesectors[i].floorpic;
    sectors[i].ceilingpic = (short) basesectors[i].ceilingpic;
    sectors[i].lightlevel = (short) basesectors[i].lightlevel;
}

static void RestoreSide (int i)
{
    sides[i].textureoffset = basesides[i].textureoffset;
    sides[i].rowoffset = basesides[i].rowoffset;
    sides[i].toptexture = (short) basesides[i].toptexture;
    sides[i].bottomtexture = (short) basesides[i].bottomtexture;
    sides[i].midtexture = (short) basesides[i].midtexture;
}

/* -snapstats: encoded size of the snapshots, printed at the end of a demo */
static long	st_n, st_max, st_maxmobjs;
static double	st_total;

void RS_StatsAdd (long bytes, long nummobjs)
{
    st_n++;
    st_total += (double) bytes;
    if (bytes > st_max)
	st_max = bytes;
    if (nummobjs > st_maxmobjs)
	st_maxmobjs = nummobjs;
}

void RS_StatsPrint (void)
{
    if (st_n)
	fprintf (stderr, "SNAP images %ld octets_moyen %.0f octets_max %ld "
		 "objets_max %ld fins_secteurs %.1f fins_cotes %.1f\n", st_n,
		 st_total / st_n, st_max, st_maxmobjs, st_finesec / st_n,
		 st_fineside / st_n);
}

long RS_LevelSerial (void)
{
    return levelserial;
}

/* -renderonly: the things of the snapshot, linked in their sectors; one */
/*  more for a player without a thing in a sector. Sized to the need */
/*  (a few hundred things), not to RS_POOLMOBJS: the zone of a 2 MB node */
/*  keeps that much more of the textures and sprites. Rebuilt at every */
/*  frame, it may move between two frames. */
static mobj_t*	pool;
static long	poolsize;

/* render node: the world from a snapshot (the map is already loaded) */
void RS_Apply (const rsnap_t* s)
{
    player_t*	p;
    player_t*	c;
    mobj_t*	mo;
    mobj_t*	prev;
    long	prevsec = -1;
    int		i, k;
    char	lines[HU_MAXLINES][HU_MAXLINELENGTH+1];
    int*	dsec;
    int*	dside;
    int*	danim;
    int*	dthing;

    if (s->nummobjs > RS_POOLMOBJS)
	I_Error ("RS_Apply: %ld things, at most %d", s->nummobjs, RS_POOLMOBJS);
    if (s->nummobjs + 1 > poolsize)
    {
	if (pool)
	    Z_Free (pool);
	poolsize = s->nummobjs + 1 + 64;
	if (poolsize > RS_POOLMOBJS + 1)
	    poolsize = RS_POOLMOBJS + 1;
	pool = Z_Malloc (poolsize * sizeof (*pool), PU_STATIC, 0);
    }
    if (!dirty)
	dirty = Z_Malloc ((RS_MAXSECTORS + RS_MAXSIDES + RS_MAXANIM
			   + RS_POOLMOBJS) * sizeof (*dirty), PU_STATIC, 0);
    dsec = dirty;
    dside = dsec + RS_MAXSECTORS;
    danim = dside + RS_MAXSIDES;
    dthing = danim + RS_MAXANIM;

    skytexture = (int) s->skytexture;
    skyflatnum = (int) s->skyflatnum;
    deathmatch = (int) s->deathmatch;
    netgame = (boolean) s->netgame;
    consoleplayer = (int) s->consoleplayer;
    displayplayer = (int) s->displayplayer;
    p = &players[displayplayer];
    c = &players[consoleplayer];

    /* sectors, sides and animations: undo the last frame's changes */
    /*  (all of them after a map load), then apply this frame's */
    if (applyfull)
    {
	for (i = 0; i < numsectors; i++)
	{
	    RestoreSector (i);
	    sectors[i].thinglist = NULL;
	}
	for (i = 0; i < numsides; i++)
	    RestoreSide (i);
	for (i = 0; i < numtextures; i++)
	    texturetranslation[i] = i;
	for (i = 0; i < numflats; i++)
	    flattranslation[i] = i;
	applyfull = false;
    }
    else
    {
	for (i = 0; i < ndsec; i++)
	    RestoreSector (dsec[i]);
	for (i = 0; i < ndthing; i++)
	    sectors[dthing[i]].thinglist = NULL;
	for (i = 0; i < ndside; i++)
	    RestoreSide (dside[i]);
	for (i = 0; i < ndanim; i++)
	    if (danim[i] < 0)
		flattranslation[-danim[i] - 1] = -danim[i] - 1;
	    else
		texturetranslation[danim[i]] = danim[i];
    }
    ndsec = ndside = ndanim = ndthing = 0;
    for (i = 0; i < s->numsectors; i++)
    {
	const rs_sector_t*	x = &s->sectors[i];
	sector_t*		sec;

	if (x->index < 0 || x->index >= numsectors)
	    I_Error ("RS_Apply: bad sector %ld", x->index);
	sec = &sectors[x->index];
	sec->floorheight = x->floorheight;
	sec->ceilingheight = x->ceilingheight;
	sec->floorpic = (short) x->floorpic;
	sec->ceilingpic = (short) x->ceilingpic;
	sec->lightlevel = (short) x->lightlevel;
	dsec[ndsec++] = (int) x->index;
    }
    for (i = 0; i < s->numsides; i++)
    {
	const rs_side_t*	x = &s->sides[i];
	side_t*			side;

	if (x->index < 0 || x->index >= numsides)
	    I_Error ("RS_Apply: bad side %ld", x->index);
	side = &sides[x->index];
	side->textureoffset = x->textureoffset;
	side->rowoffset = x->rowoffset;
	side->toptexture = (short) x->toptexture;
	side->bottomtexture = (short) x->bottomtexture;
	side->midtexture = (short) x->midtexture;
	dside[ndside++] = (int) x->index;
    }
    for (i = 0; i < s->numanim; i++)
    {
	const rs_anim_t*	x = &s->anim[i];

	if (x->flat ? (x->index < 0 || x->index >= numflats
		       || x->value < 0 || x->value >= numflats)
	    : (x->index < 0 || x->index >= numtextures
	       || x->value < 0 || x->value >= numtextures))
	    I_Error ("RS_Apply: bad animation %ld %ld", x->index, x->value);
	if (x->flat)
	{
	    flattranslation[x->index] = (int) x->value;
	    danim[ndanim++] = -(int) x->index - 1;
	}
	else
	{
	    texturetranslation[x->index] = (int) x->value;
	    danim[ndanim++] = (int) x->index;
	}
    }

    /* things, in the order received */
    prev = NULL;
    for (i = 0; i < s->nummobjs; i++)
    {
	const rs_mobj_t*	x = &s->mobjs[i];

	if (x->sector < 0 || x->sector >= numsectors
	    || x->sprite < 0 || x->sprite >= NUMSPRITES)
	    I_Error ("RS_Apply: bad thing %d (sector %ld sprite %ld)",
		     i, x->sector, x->sprite);
	mo = &pool[i];
	memset (mo, 0, sizeof (*mo));
	mo->x = x->x;
	mo->y = x->y;
	mo->z = x->z;
	mo->angle = (angle_t) x->angle;
	mo->sprite = (spritenum_t) x->sprite;
	mo->frame = (int) x->frame;
	mo->flags = (int) x->flags;
	if (prev && x->sector == prevsec)
	{
	    prev->snext = mo;
	    mo->sprev = prev;
	}
	else
	{
	    if (sectors[x->sector].thinglist)
		I_Error ("RS_Apply: things of sector %ld not together",
			 x->sector);
	    sectors[x->sector].thinglist = mo;
	    dthing[ndthing++] = (int) x->sector;
	}
	prev = mo;
	prevsec = x->sector;
    }

    /* the player */
    if (s->playermobj >= 0)
	mo = &pool[s->playermobj];
    else
    {
	mo = &pool[s->nummobjs];
	memset (mo, 0, sizeof (*mo));
	mo->x = s->viewx;
	mo->y = s->viewy;
	mo->angle = (angle_t) s->viewangle;
    }
    /* the player's sector lights its weapon (R_DrawPlayerSprites): the */
    /*  same BSP lookup as P_SetThingPosition */
    mo->subsector = R_PointInSubsector (mo->x, mo->y);
    p->mo = mo;
    p->viewz = s->viewz;
    p->extralight = (int) s->extralight;
    p->fixedcolormap = (int) s->fixedcolormap;
    for (i = 0; i < NUMPOWERS; i++)
	p->powers[i] = (int) s->powers[i];
    for (i = 0; i < NUMPSPRITES; i++)
    {
	if (s->psp[i].state >= NUMSTATES || s->psp[i].state < -1)
	    I_Error ("RS_Apply: bad psprite state %ld", s->psp[i].state);
	p->psprites[i].state = s->psp[i].state >= 0
	    ? &states[s->psp[i].state] : NULL;
	p->psprites[i].sx = s->psp[i].sx;
	p->psprites[i].sy = s->psp[i].sy;
    }
    c->health = (int) s->health;
    c->armorpoints = (int) s->armorpoints;
    c->armortype = (int) s->armortype;
    if (s->readyweapon < 0 || s->readyweapon >= NUMWEAPONS)
	I_Error ("RS_Apply: bad weapon %ld", s->readyweapon);
    c->readyweapon = (weapontype_t) s->readyweapon;
    for (i = 0; i < NUMAMMO; i++)
    {
	c->ammo[i] = (int) s->ammo[i];
	c->maxammo[i] = (int) s->maxammo[i];
    }
    for (i = 0; i < NUMCARDS; i++)
	c->cards[i] = (boolean) s->cards[i];
    for (i = 0; i < NUMWEAPONS; i++)
	c->weaponowned[i] = (boolean) s->weaponowned[i];
    c->damagecount = (int) s->damagecount;
    c->bonuscount = (int) s->bonuscount;
    c->cheats = (int) s->cheats;
    for (i = 0; i < MAXPLAYERS; i++)
	c->frags[i] = (int) s->frags[i];
    if (c != p)
	for (i = 0; i < NUMPOWERS; i++)
	    c->powers[i] = (int) s->st_powers[i];

    /* messages */
    for (i = 0; i < HU_MAXLINES; i++)
    {
	for (k = 0; k < HU_MAXLINELENGTH && s->hu_lines[i][k]; k++)
	    lines[i][k] = s->hu_lines[i][k];
	lines[i][k] = 0;
    }
    if (s->hu_cl < 0 || s->hu_cl >= HU_MAXLINES)
	I_Error ("RS_Apply: bad message line %ld", s->hu_cl);
    HU_SetMessage ((int) s->hu_on, (int) s->hu_cl, lines);
}
