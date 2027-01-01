/*
 * test_snapshot.c -- format of the central-logic snapshot (src/r_snap.c):
 * encode then decode gives back every field, sizes and bounds are checked.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r_snap.h"

static int		failures;
static unsigned char	buf[RS_MAXBYTES + 64];
static rsnap_t		a, b;

#define CHECK(c) do { if (!(c)) { printf ("FAIL %s:%d: %s\n", \
    __FILE__, __LINE__, #c); failures++; } } while (0)

static unsigned long	seed = 12345;

static long Rnd (void)
{
    seed = seed * 1103515245UL + 12345UL;
    return (long) ((seed >> 8) & 0xffffff) - 0x800000L;
}

static void Fill (rsnap_t* s, int nmobjs, int nsectors, int nsides, int nanim)
{
    int	i, j;

    memset (s, 0, sizeof (*s));
    s->frame = 1234567;
    s->framecount = -1;
    s->episode = 1;
    s->map = 7;
    s->skill = 2;
    s->skytexture = 97;
    s->skyflatnum = 54;
    s->borderafter = 1;
    s->levelserial = 5;
    s->deathmatch = 2;
    s->netgame = 1;
    s->consoleplayer = 1;
    s->displayplayer = 3;
    s->viewx = -2147483647L - 1;
    s->viewy = 2147483647L;
    s->viewangle = Rnd ();
    s->viewz = Rnd ();
    s->extralight = 2;
    s->fixedcolormap = 32;
    for (i = 0; i < RS_NUMPOWERS; i++)
	s->powers[i] = Rnd ();
    for (i = 0; i < RS_NUMPSPRITES; i++)
    {
	s->psp[i].state = i ? -1 : 321;
	s->psp[i].sx = Rnd ();
	s->psp[i].sy = Rnd ();
    }
    s->health = 87;
    s->armorpoints = 100;
    s->armortype = 2;
    s->readyweapon = 3;
    for (i = 0; i < RS_NUMAMMO; i++)
    {
	s->ammo[i] = Rnd () & 511;
	s->maxammo[i] = 400;
    }
    for (i = 0; i < RS_NUMCARDS; i++)
	s->cards[i] = i & 1;
    for (i = 0; i < RS_NUMWEAPONS; i++)
	s->weaponowned[i] = !(i & 1);
    s->damagecount = 12;
    s->bonuscount = 3;
    s->cheats = 0;
    for (i = 0; i < RS_MAXPLAYERS; i++)
	s->frags[i] = -i;
    for (i = 0; i < RS_NUMPOWERS; i++)
	s->st_powers[i] = 7 * i - 3;
    s->st_faceindex = 17;
    for (i = 0; i < 3; i++)
	s->st_keyboxes[i] = i - 1;
    for (i = 0; i < 6; i++)
	s->st_armsmask[i] = i & 3;
    s->hu_on = 1;
    s->hu_cl = 2;
    for (i = 0; i < RS_HULINES; i++)
	for (j = 0; j < RS_HULEN; j++)
	    s->hu_lines[i][j] = (char) (j < 20 + i ? 'A' + (i + j) % 26 : 0);

    s->numsectors = nsectors;
    for (i = 0; i < nsectors; i++)
    {
	s->sectors[i].index = i * 3;
	s->sectors[i].floorheight = Rnd ();
	s->sectors[i].ceilingheight = Rnd ();
	s->sectors[i].floorpic = i;
	s->sectors[i].ceilingpic = i + 1;
	s->sectors[i].lightlevel = 255 - i;
    }
    s->numsides = nsides;
    for (i = 0; i < nsides; i++)
    {
	s->sides[i].index = i * 5 + 1;
	s->sides[i].textureoffset = Rnd ();
	s->sides[i].rowoffset = Rnd ();
	s->sides[i].toptexture = i;
	s->sides[i].bottomtexture = -1;
	s->sides[i].midtexture = 0;
    }
    s->numanim = nanim;
    for (i = 0; i < nanim; i++)
    {
	s->anim[i].flat = i & 1;
	s->anim[i].index = i;
	s->anim[i].value = i + 2;
    }
    s->nummobjs = nmobjs;
    for (i = 0; i < nmobjs; i++)
    {
	s->mobjs[i].sector = i / 4;
	s->mobjs[i].x = Rnd ();
	s->mobjs[i].y = Rnd ();
	s->mobjs[i].z = Rnd ();
	s->mobjs[i].angle = Rnd ();
	s->mobjs[i].sprite = i % 100;
	s->mobjs[i].frame = 0x8000 | (i & 7);
	s->mobjs[i].flags = i & 1 ? 0x40000 : 0;
    }
    s->playermobj = nmobjs ? nmobjs / 2 : -1;
}

/* the fields in use are equal: the encoding writes every field (arrays
   only up to their count), so equal encodings mean equal snapshots; a
   field that RS_Decode forgot keeps the 0x5a filler and differs */
static unsigned char	ebuf1[RS_MAXBYTES], ebuf2[RS_MAXBYTES];

static int Same (const rsnap_t* x, const rsnap_t* y)
{
    long	n1 = RS_Encode (x, ebuf1, RS_MAXBYTES);
    long	n2 = RS_Encode (y, ebuf2, RS_MAXBYTES);

    return n1 > 0 && n1 == n2 && !memcmp (ebuf1, ebuf2, (size_t) n1)
	&& !memcmp (x->hu_lines, y->hu_lines, sizeof (x->hu_lines));
}

static void test_roundtrip_full (void)
{
    long	n;

    Fill (&a, 300, 50, 20, 10);
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (n > 0);
    memset (&b, 0x5a, sizeof (b));
    CHECK (RS_Decode (&b, buf, n) == 1);
    CHECK (Same (&a, &b));
    CHECK (b.viewx == -2147483647L - 1);
    CHECK (b.viewy == 2147483647L);
    CHECK (b.skytexture == 97 && b.skyflatnum == 54 && b.borderafter == 1);
    CHECK (b.levelserial == 5 && b.deathmatch == 2 && b.netgame == 1);
    CHECK (b.consoleplayer == 1 && b.displayplayer == 3);
    CHECK (b.st_powers[5] == 32);
    CHECK (b.mobjs[299].frame == a.mobjs[299].frame);
    CHECK (!strcmp (b.hu_lines[3], a.hu_lines[3]));
}

static void test_empty (void)
{
    long	n;
    int		i;

    Fill (&a, 0, 0, 0, 0);
    for (i = 0; i < RS_NUMPSPRITES; i++)
	a.psp[i].state = -1;
    a.hu_on = 0;
    memset (a.hu_lines, 0, sizeof (a.hu_lines));
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (n > 0);
    memset (&b, 0x5a, sizeof (b));
    CHECK (RS_Decode (&b, buf, n) == 1);
    CHECK (Same (&a, &b));
    CHECK (b.playermobj == -1);
    CHECK (b.psp[0].state == -1);
}

static void test_too_big (void)
{
    long	n;

    Fill (&a, 300, 50, 20, 10);
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (n > 0);
    CHECK (RS_Encode (&a, buf, n - 1) == -1);
    CHECK (RS_Encode (&a, buf, n) == n);
}

static void test_bad (void)
{
    long	n;

    Fill (&a, 10, 5, 5, 5);
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (RS_Decode (&b, buf, n - 1) == 0);		/* truncated */
    buf[0] ^= 1;
    CHECK (RS_Decode (&b, buf, n) == 0);		/* bad magic */
    buf[0] ^= 1;
    CHECK (RS_Decode (&b, buf, n) == 1);
    /* a player number out of range */
    a.displayplayer = RS_MAXPLAYERS;
    CHECK (RS_Decode (&b, buf, RS_Encode (&a, buf, RS_MAXBYTES)) == 0);
    a.displayplayer = 0;
    /* too many objects, written by hand */
    a.nummobjs = 0;
    a.numsectors = 0;
    a.numsides = 0;
    a.numanim = 0;
    a.playermobj = -1;
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (RS_Decode (&b, buf, n) == 1);
    /* layout: ..., object count, objects, playermobj (4 bytes each) */
    buf[n-8] = (unsigned char) ((RS_MAXMOBJS + 1) & 255);
    buf[n-7] = (unsigned char) ((RS_MAXMOBJS + 1) >> 8);
    CHECK (RS_Decode (&b, buf, n) == 0);
}

static void test_size_300 (void)
{
    long	n;

    Fill (&a, 300, 100, 50, 20);
    n = RS_Encode (&a, buf, RS_MAXBYTES);
    CHECK (n > 0 && n < RS_MAXBYTES);
    printf ("test_snapshot: 300 objects, 100 sectors, 50 sides: %ld bytes\n", n);
}

int main (void)
{
    test_roundtrip_full ();
    test_empty ();
    test_too_big ();
    test_bad ();
    test_size_300 ();
    if (failures)
    {
	printf ("test_snapshot: %d failure(s)\n", failures);
	return 1;
    }
    printf ("test_snapshot: OK\n");
    return 0;
}
