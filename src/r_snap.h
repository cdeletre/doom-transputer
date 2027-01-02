/*
 * r_snap.h -- central logic node: the snapshot of the world that the
 * LOGIC node sends to a render-only node for one displayed frame.
 *
 * No pointers: indices (sector, side, state, sprite), every value sent as
 * 4 little-endian bytes, so that a 64-bit PC and a 32-bit transputer read
 * the same message.  A snapshot is complete: it depends on no earlier one,
 * only on the map as loaded from the WAD (the "base", see r_snapcap.c).
 */
#ifndef R_SNAP_H
#define R_SNAP_H

#define RS_MAGIC	0x50414e53L	/* "SNAP" */
#define RS_MAXBYTES	32768L		/* largest encoded snapshot */

/* bounds of the variable parts (also bounded by RS_MAXBYTES) */
#define RS_MAXMOBJS	1024
#define RS_MAXSECTORS	1024
#define RS_MAXSIDES	1024
#define RS_MAXANIM	256
/* render node: things it can hold (2x the 316 seen in the demos) */
#define RS_POOLMOBJS	640

/* the game's own sizes (checked against doomdef.h in r_snapcap.c) */
#define RS_NUMPOWERS	6
#define RS_NUMPSPRITES	2
#define RS_NUMAMMO	4
#define RS_NUMCARDS	6
#define RS_NUMWEAPONS	9
#define RS_MAXPLAYERS	4
#define RS_HULINES	4
#define RS_HULEN	81		/* HU_MAXLINELENGTH + 1 */

typedef struct
{
    long	state;		/* index in states[], -1 = none */
    long	sx, sy;
} rs_psp_t;

typedef struct
{
    long	index;
    long	floorheight, ceilingheight;
    long	floorpic, ceilingpic;
    long	lightlevel;
} rs_sector_t;

typedef struct
{
    long	index;
    long	textureoffset, rowoffset;
    long	toptexture, bottomtexture, midtexture;
} rs_side_t;

typedef struct
{
    long	flat;		/* 0: texturetranslation, 1: flattranslation */
    long	index, value;
} rs_anim_t;

typedef struct
{
    long	sector;		/* the sector whose thinglist it is in */
    long	x, y, z;
    long	angle;
    long	sprite, frame;
    long	flags;		/* MF_SHADOW | MF_TRANSLATION only */
} rs_mobj_t;

typedef struct
{
    /* header */
    long	frame;		/* displayed frame number (i_video.c) */
    long	framecount;	/* before R_SetupFrame's increment (fuzz) */
    long	episode, map, skill;
    long	skytexture, skyflatnum;	/* set by G_InitNew / G_DoLoadLevel */
    long	borderafter;	/* D_Display redraws the border after the */
				/*  messages (3 frames after a wipe...) */
    long	levelserial;	/* LOGIC's map load count: a reload of the */
				/*  same map (death, new game) too */
    long	deathmatch, netgame;	/* set from a demo's header on LOGIC */
    long	consoleplayer, displayplayer;

    /* view */
    long	viewx, viewy, viewangle, viewz;
    long	extralight, fixedcolormap;
    long	powers[RS_NUMPOWERS];
    rs_psp_t	psp[RS_NUMPSPRITES];

    /* player, for the status bar */
    long	health, armorpoints, armortype, readyweapon;
    long	ammo[RS_NUMAMMO], maxammo[RS_NUMAMMO];
    long	cards[RS_NUMCARDS];
    long	weaponowned[RS_NUMWEAPONS];
    long	damagecount, bonuscount, cheats;
    long	frags[RS_MAXPLAYERS];
    long	st_powers[RS_NUMPOWERS];	/* consoleplayer's (palette) */

    /* computed by ST_Ticker */
    long	st_faceindex;
    long	st_keyboxes[3];
    long	st_armsmask[6];	/* ST_TrackArms: old numbers erased */

    /* messages (HU_Drawer) */
    long	hu_on, hu_cl;
    char	hu_lines[RS_HULINES][RS_HULEN];

    /* world, as far as it differs from the base */
    long	numsectors;
    rs_sector_t	sectors[RS_MAXSECTORS];
    long	numsides;
    rs_side_t	sides[RS_MAXSIDES];
    long	numanim;
    rs_anim_t	anim[RS_MAXANIM];

    /* things, sector by sector, in thinglist order */
    long	nummobjs;
    rs_mobj_t	mobjs[RS_MAXMOBJS];
    long	playermobj;	/* index in mobjs[] of the player's, or -1 */
} rsnap_t;

/* size written, or -1 if it would exceed max */
long RS_Encode (const rsnap_t* s, unsigned char* buf, long max);
/* 1 if well formed (magic, counts within bounds, exact length), else 0 */
int RS_Decode (rsnap_t* s, const unsigned char* buf, long len);

/* r_snapcap.c: the base (the map as loaded from the WAD) and the capture */
int RS_Enabled (void);		/* -logic, -renderonly or -snapstats */
void RS_SaveBase (void);		/* P_SetupLevel, after P_LoadSideDefs */
void RS_SaveLines (void);		/* P_SetupLevel, after P_LoadLineDefs */
const rs_sector_t* RS_BaseSectors (void);
const rs_side_t* RS_BaseSides (void);
void RS_Capture (rsnap_t* s, long frame);	/* LOGIC node: world -> s */
void RS_Apply (const rsnap_t* s);		/* render node: s -> world */
long RS_LevelSerial (void);			/* changes on each map load */
void RS_StatsAdd (long bytes, long nummobjs);	/* -snapstats */
void RS_StatsPrint (void);

#endif
