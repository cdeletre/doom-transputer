/* test_placestrip.c -- GDS_PlaceStrip (doubled strips) and
   GDS_PlaceStripSingle (strips as rendered) for every strip of a frame must
   give the same 640x480 page as GDS_ScaleV on the assembled image; and
   GDS_PlaceFull320 (gdsrecv -w320), each pixel doubled, too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gds_scale.h"

static unsigned char src[GDS_SRC_W * GDS_SRC_H];
static unsigned char wide[GDS_OUT_W * GDS_SRC_H];
/* word aligned, so that the 16-bit table path is the one tested */
static unsigned int stripw[GDS_OUT_W * GDS_SRC_H / 4];
static unsigned int bw[GDS_OUT_W * GDS_OUT_H / 4];
#define strip ((unsigned char *) stripw)
#define b ((unsigned char *) bw)
static unsigned char a[GDS_OUT_W * GDS_OUT_H];

static int check (const int* cuts, int n, int single)
{
    int i, y;
    memset (b, 0x5a, sizeof bw);
    for (i = 0; i < n; i++)
    {
	int x0 = cuts[i], w = cuts[i+1] - cuts[i];
	if (single)
	{
	    for (y = 0; y < GDS_SRC_H; y++)
		memcpy (strip + (long) y*w, src + y*GDS_SRC_W + x0, (size_t) w);
	    GDS_PlaceStripSingle (strip, x0, w, b, GDS_OUT_W);
	    continue;
	}
	for (y = 0; y < GDS_SRC_H; y++)
	    GDS_DoubleH (src + y*GDS_SRC_W + x0, strip + (long) y*2*w, w);
	GDS_PlaceStrip (strip, x0, w, b, GDS_OUT_W);
    }
    return memcmp (a, b, sizeof a) == 0;
}

int main (void)
{
    static const int one[] = { 0, 320 };
    static const int four[] = { 0, 80, 160, 240, 320 };
    static const int odd[] = { 0, 2, 106, 214, 318, 320 };
    int i, y;

    srand (1);
    for (i = 0; i < GDS_SRC_W * GDS_SRC_H; i++)
	src[i] = (unsigned char) rand ();
    for (y = 0; y < GDS_SRC_H; y++)
	GDS_DoubleH (src + y*GDS_SRC_W, wide + y*GDS_OUT_W, GDS_SRC_W);
    GDS_ScaleV (wide, a, GDS_OUT_W);
    if (!check (one, 1, 0) || !check (four, 4, 0) || !check (odd, 5, 0))
    {
	printf ("GDS_PlaceStrip: DIFFERENT from GDS_ScaleV\n");
	return 1;
    }
    if (!check (one, 1, 1) || !check (four, 4, 1) || !check (odd, 5, 1))
    {
	printf ("GDS_PlaceStripSingle: DIFFERENT from GDS_ScaleV\n");
	return 1;
    }
    /* again with the 16-bit table (used for the aligned strips) */
    if (!GDS_InitDouble16 ())
	return 1;
    if (!check (one, 1, 1) || !check (four, 4, 1) || !check (odd, 5, 1))
    {
	printf ("GDS_PlaceStripSingle (table): DIFFERENT from GDS_ScaleV\n");
	return 1;
    }
    /* -w320: rows of 324 bytes, the image from column 4 (the first 4 */
    /*  left as they were); doubled, the same 640x480 page */
    {
	static unsigned char	p320[324 * GDS_OUT_H];

	memset (p320, 0x5a, sizeof p320);
	GDS_PlaceFull320 (src, p320 + 4, 324);
	for (y = 0; y < GDS_OUT_H; y++)
	    if (p320[y * 324] != 0x5a || p320[y * 324 + 3] != 0x5a)
		break;
	    else
		GDS_DoubleH (p320 + y * 324 + 4, b + y * GDS_OUT_W, GDS_SRC_W);
	if (y < GDS_OUT_H || memcmp (a, b, sizeof a))
	{
	    printf ("GDS_PlaceFull320: DIFFERENT from GDS_ScaleV\n");
	    return 1;
	}
    }
    printf ("GDS_PlaceStrip, GDS_PlaceStripSingle (with and without the "
	    "table): same page as GDS_ScaleV (1, 4 and 5 strips); "
	    "GDS_PlaceFull320 too\n");
    return 0;
}
