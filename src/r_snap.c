/*
 * r_snap.c -- encoding of the central-logic snapshot (see r_snap.h).
 * Portable C89, no dependency on the rest of the game.
 */
#include <string.h>
#include "r_snap.h"

typedef struct
{
    unsigned char*		p;
    const unsigned char*	q;
    long			left;	/* bytes still free / unread */
    int				bad;
    int				word;	/* T800: q is 4-aligned, read words */
} rs_io_t;

static void PutL (rs_io_t* io, long v)
{
    unsigned long	u = (unsigned long) v;

    if (io->left < 4)
    {
	io->bad = 1;
	return;
    }
#ifdef __TRAN
    /* the T800 is little-endian with a 32-bit long: the same bytes */
    if (io->word)
    {
	*(long *) io->p = v;
	io->p += 4;
	io->left -= 4;
	return;
    }
#endif
    io->p[0] = (unsigned char) (u & 255);
    io->p[1] = (unsigned char) ((u >> 8) & 255);
    io->p[2] = (unsigned char) ((u >> 16) & 255);
    io->p[3] = (unsigned char) ((u >> 24) & 255);
    io->p += 4;
    io->left -= 4;
}

static long GetL (rs_io_t* io)
{
    unsigned long	u;

    if (io->left < 4)
    {
	io->bad = 1;
	return 0;
    }
#ifdef __TRAN
    /* the T800 is little-endian with a 32-bit long: the same value */
    if (io->word)
    {
	long	v = *(const long *) io->q;

	io->q += 4;
	io->left -= 4;
	return v;
    }
#endif
    u = (unsigned long) io->q[0] | ((unsigned long) io->q[1] << 8)
	| ((unsigned long) io->q[2] << 16) | ((unsigned long) io->q[3] << 24);
    io->q += 4;
    io->left -= 4;
    /* sign-extend from 32 bits (long may be 64 bits on the PC), with no */
    /*  signed overflow on a 32-bit long (the T800 would raise Error) */
    if (u & 0x80000000UL)
	return (long) (u - 0x80000000UL) - 2147483647L - 1;
    return (long) u;
}

/* n longs in a row. On the T800 (32-bit little-endian long, aligned */
/*  buffer) the encoding is the memory itself: one block move, not a */
/*  call per word (PutL was 15 % of LOGIC's processor, RS_Encode 5 %). */
static void PutN (rs_io_t* io, const long* v, long n)
{
    long	i;

#ifdef __TRAN
    if (io->word)
    {
	if (io->left < 4*n)
	{
	    io->bad = 1;
	    return;
	}
	memcpy (io->p, v, (size_t) (4*n));
	io->p += 4*n;
	io->left -= 4*n;
	return;
    }
#endif
    for (i = 0; i < n; i++)
	PutL (io, v[i]);
}

static void GetN (rs_io_t* io, long* v, long n)
{
    long	i;

#ifdef __TRAN
    if (io->word)
    {
	if (io->left < 4*n)
	{
	    io->bad = 1;
	    return;
	}
	memcpy (v, io->q, (size_t) (4*n));
	io->q += 4*n;
	io->left -= 4*n;
	return;
    }
#endif
    for (i = 0; i < n; i++)
	v[i] = GetL (io);
}

/* the records are rows of longs in the order they are coded (PutN on a */
/*  whole array): no padding */
typedef char rs_sector_longs[sizeof (rs_sector_t) == 6*sizeof (long) ? 1 : -1];
typedef char rs_side_longs[sizeof (rs_side_t) == 6*sizeof (long) ? 1 : -1];
typedef char rs_anim_longs[sizeof (rs_anim_t) == 3*sizeof (long) ? 1 : -1];
typedef char rs_mobj_longs[sizeof (rs_mobj_t) == 8*sizeof (long) ? 1 : -1];

/* a count, checked against its bound */
static long GetCount (rs_io_t* io, long max)
{
    long	n = GetL (io);

    if (n < 0 || n > max)
    {
	io->bad = 1;
	return 0;
    }
    return n;
}

long RS_Encode (const rsnap_t* s, unsigned char* buf, long max)
{
    rs_io_t	io;
    int		i, j, len;

    io.p = buf;
    io.q = 0;
    io.left = max;
    io.bad = 0;
    /* every field is 4 bytes: aligned all along if the buffer is */
    io.word = ((unsigned long) buf & 3) == 0;

    if (s->numsectors < 0 || s->numsectors > RS_MAXSECTORS
	|| s->numsides < 0 || s->numsides > RS_MAXSIDES
	|| s->numanim < 0 || s->numanim > RS_MAXANIM
	|| s->nummobjs < 0 || s->nummobjs > RS_MAXMOBJS)
	return -1;

    PutL (&io, RS_MAGIC);
    PutL (&io, s->frame);
    PutL (&io, s->framecount);
    PutL (&io, s->episode);
    PutL (&io, s->map);
    PutL (&io, s->skill);
    PutL (&io, s->skytexture);
    PutL (&io, s->skyflatnum);
    PutL (&io, s->borderafter);
    PutL (&io, s->levelserial);
    PutL (&io, s->deathmatch);
    PutL (&io, s->netgame);
    PutL (&io, s->consoleplayer);
    PutL (&io, s->displayplayer);

    PutL (&io, s->viewx);
    PutL (&io, s->viewy);
    PutL (&io, s->viewangle);
    PutL (&io, s->viewz);
    PutL (&io, s->extralight);
    PutL (&io, s->fixedcolormap);
    PutN (&io, s->powers, RS_NUMPOWERS);
    for (i = 0; i < RS_NUMPSPRITES; i++)
    {
	PutL (&io, s->psp[i].state);
	PutL (&io, s->psp[i].sx);
	PutL (&io, s->psp[i].sy);
    }

    PutL (&io, s->health);
    PutL (&io, s->armorpoints);
    PutL (&io, s->armortype);
    PutL (&io, s->readyweapon);
    PutN (&io, s->ammo, RS_NUMAMMO);
    PutN (&io, s->maxammo, RS_NUMAMMO);
    PutN (&io, s->cards, RS_NUMCARDS);
    PutN (&io, s->weaponowned, RS_NUMWEAPONS);
    PutL (&io, s->damagecount);
    PutL (&io, s->bonuscount);
    PutL (&io, s->cheats);
    PutN (&io, s->frags, RS_MAXPLAYERS);
    PutN (&io, s->st_powers, RS_NUMPOWERS);

    PutL (&io, s->st_faceindex);
    PutN (&io, s->st_keyboxes, 3);
    PutN (&io, s->st_armsmask, 6);

    PutL (&io, s->hu_on);
    PutL (&io, s->hu_cl);
    for (i = 0; i < RS_HULINES; i++)
    {
	for (len = 0; len < RS_HULEN - 1 && s->hu_lines[i][len]; len++)
	    ;
	PutL (&io, len);
	for (j = 0; j < len; j += 4)
	{
	    unsigned long	w = 0;
	    int			k;

	    for (k = 0; k < 4 && j + k < len; k++)
		w |= (unsigned long) (unsigned char) s->hu_lines[i][j+k]
		    << (8*k);
	    PutL (&io, (long) w);
	}
    }

    PutL (&io, s->numsectors);
    /* index, floorheight, ceilingheight, floorpic, ceilingpic, */
    /*  lightlevel */
    PutN (&io, &s->sectors[0].index, 6L * s->numsectors);
    PutL (&io, s->numsides);
    /* index, textureoffset, rowoffset, top-, bottom-, midtexture */
    PutN (&io, &s->sides[0].index, 6L * s->numsides);
    PutL (&io, s->numanim);
    PutN (&io, &s->anim[0].flat, 3L * s->numanim);	/* flat, index, value */
    PutL (&io, s->nummobjs);
    /* sector, x, y, z, angle, sprite, frame, flags */
    PutN (&io, &s->mobjs[0].sector, 8L * s->nummobjs);
    PutL (&io, s->playermobj);

    if (io.bad)
	return -1;
    return max - io.left;
}

int RS_Decode (rsnap_t* s, const unsigned char* buf, long len)
{
    rs_io_t	io;
    int		i, j, n;

    io.p = 0;
    io.q = buf;
    io.left = len;
    io.bad = 0;
    /* every field is 4 bytes: aligned all along if the buffer is (a T800 */
    /*  reads an unaligned word wrong, without an error) */
    io.word = ((unsigned long) buf & 3) == 0;

    if (GetL (&io) != RS_MAGIC)
	return 0;
    s->frame = GetL (&io);
    s->framecount = GetL (&io);
    s->episode = GetL (&io);
    s->map = GetL (&io);
    s->skill = GetL (&io);
    s->skytexture = GetL (&io);
    s->skyflatnum = GetL (&io);
    s->borderafter = GetL (&io);
    s->levelserial = GetL (&io);
    s->deathmatch = GetL (&io);
    s->netgame = GetL (&io);
    s->consoleplayer = GetL (&io);
    s->displayplayer = GetL (&io);
    if (s->consoleplayer < 0 || s->consoleplayer >= RS_MAXPLAYERS
	|| s->displayplayer < 0 || s->displayplayer >= RS_MAXPLAYERS)
	io.bad = 1;

    s->viewx = GetL (&io);
    s->viewy = GetL (&io);
    s->viewangle = GetL (&io);
    s->viewz = GetL (&io);
    s->extralight = GetL (&io);
    s->fixedcolormap = GetL (&io);
    GetN (&io, s->powers, RS_NUMPOWERS);
    for (i = 0; i < RS_NUMPSPRITES; i++)
    {
	s->psp[i].state = GetL (&io);
	s->psp[i].sx = GetL (&io);
	s->psp[i].sy = GetL (&io);
    }

    s->health = GetL (&io);
    s->armorpoints = GetL (&io);
    s->armortype = GetL (&io);
    s->readyweapon = GetL (&io);
    GetN (&io, s->ammo, RS_NUMAMMO);
    GetN (&io, s->maxammo, RS_NUMAMMO);
    GetN (&io, s->cards, RS_NUMCARDS);
    GetN (&io, s->weaponowned, RS_NUMWEAPONS);
    s->damagecount = GetL (&io);
    s->bonuscount = GetL (&io);
    s->cheats = GetL (&io);
    GetN (&io, s->frags, RS_MAXPLAYERS);
    GetN (&io, s->st_powers, RS_NUMPOWERS);

    s->st_faceindex = GetL (&io);
    GetN (&io, s->st_keyboxes, 3);
    GetN (&io, s->st_armsmask, 6);

    s->hu_on = GetL (&io);
    s->hu_cl = GetL (&io);
    for (i = 0; i < RS_HULINES; i++)
    {
	n = (int) GetCount (&io, RS_HULEN - 1);
	for (j = 0; j < RS_HULEN; j++)
	    s->hu_lines[i][j] = 0;
	for (j = 0; j < n; j += 4)
	{
	    unsigned long	w = (unsigned long) GetL (&io);
	    int			k;

	    for (k = 0; k < 4 && j + k < n; k++)
		s->hu_lines[i][j+k] = (char) ((w >> (8*k)) & 255);
	}
    }

    s->numsectors = GetCount (&io, RS_MAXSECTORS);
    GetN (&io, &s->sectors[0].index, 6L * s->numsectors);
    s->numsides = GetCount (&io, RS_MAXSIDES);
    GetN (&io, &s->sides[0].index, 6L * s->numsides);
    s->numanim = GetCount (&io, RS_MAXANIM);
    GetN (&io, &s->anim[0].flat, 3L * s->numanim);
    s->nummobjs = GetCount (&io, RS_MAXMOBJS);
    GetN (&io, &s->mobjs[0].sector, 8L * s->nummobjs);
    s->playermobj = GetL (&io);
    if (s->playermobj < -1 || s->playermobj >= s->nummobjs)
	io.bad = 1;

    return !io.bad && io.left == 0;
}
