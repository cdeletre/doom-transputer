/*
 * stripmsg.h -- message sent by a render node to the GDS-II for each frame.
 *
 *   header (STRIPMSG_HDRSIZE bytes, 32-bit little-endian fields):
 *     magic 'DSTR', frame number, x0 (source column), width (source
 *     columns), flags (bit 0: a 768-byte palette follows the header)
 *   [palette, 768 bytes RGB, already gamma-corrected]
 *   pixels: 200 rows of 2*width bytes (strip doubled horizontally)
 *
 * Strict C89; the same layout will be used on the transputer links.
 */
#ifndef STRIPMSG_H
#define STRIPMSG_H

#define STRIPMSG_MAGIC		0x52545344UL	/* "DSTR" */
#define STRIPMSG_HDRSIZE	20
#define STRIPMSG_PALETTE	1

typedef struct
{
    long	frame;
    int		x0;
    int		width;
    int		flags;
} stripmsg_t;

void StripMsg_PutHeader (unsigned char* buf, long frame, int x0, int width,
			 int haspalette);
/* returns 0 if the magic is wrong */
int StripMsg_GetHeader (const unsigned char* buf, stripmsg_t* msg);

#endif
