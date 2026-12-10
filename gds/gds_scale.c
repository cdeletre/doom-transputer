/* gds_scale.c -- see gds_scale.h. Strict C89. */
#include <string.h>
#include "gds_scale.h"

void GDS_DoubleH (const unsigned char* src, unsigned char* dst, int width)
{
    int		i;
    unsigned char c;

    for (i = 0; i < width; i++)
    {
	c = src[i];
	dst[2*i] = c;
	dst[2*i+1] = c;
    }
}

void GDS_ScaleV (const unsigned char* src, unsigned char* dst, long dst_pitch)
{
    int		y;
    int		prev = -1;
    int		s;
    unsigned char* line;
    unsigned char* prevline = NULL;

    for (y = 0; y < GDS_OUT_H; y++)
    {
	line = dst + (long) y * dst_pitch;
	s = GDS_SRCLINE (y);
	if (s == prev)
	    /* repeated line: on the GDS-II this is a VRAM-to-VRAM block move */
	    memcpy (line, prevline, GDS_OUT_W);
	else
	    memcpy (line, src + (long) s * GDS_OUT_W, GDS_OUT_W);
	prev = s;
	prevline = line;
    }
}

void GDS_ScaleFull (const unsigned char* src, unsigned char* dst)
{
    static unsigned char wide[GDS_OUT_W * GDS_SRC_H];
    int		y;

    for (y = 0; y < GDS_SRC_H; y++)
	GDS_DoubleH (src + y*GDS_SRC_W, wide + y*GDS_OUT_W, GDS_SRC_W);
    GDS_ScaleV (wide, dst, GDS_OUT_W);
}
