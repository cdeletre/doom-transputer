/*
 * gds_scale.h -- DOOM 320x200 -> GDS-II 640x480 (VESA 60 Hz) scaling.
 *
 * Horizontal x2 is done by the render nodes (each pixel written twice),
 * vertical x2.4 by the GDS-II T800 (each received line repeated 2 or 3
 * times). Strict C89, shared by the PC simulator and the GDS-II code.
 */
#ifndef GDS_SCALE_H
#define GDS_SCALE_H

#define GDS_SRC_W	320
#define GDS_SRC_H	200
#define GDS_OUT_W	640
#define GDS_OUT_H	480

/* Source line shown on output line y (0..479): floor(y*200/480). */
#define GDS_SRCLINE(y)	(((y) * 5) / 12)

/* Double 'width' pixels horizontally: dst receives 2*width bytes. */
void GDS_DoubleH (const unsigned char* src, unsigned char* dst, int width);

/* Vertical x2.4: src is 640x200 (already doubled), dst is 640x480.
   dst_pitch is the byte distance between two output lines (VRAM row). */
void GDS_ScaleV (const unsigned char* src, unsigned char* dst, long dst_pitch);

/* Place one strip (200 rows of 2*width bytes, already doubled) straight
   into a 640x480 page: columns 2*x0 .. 2*x0+2*width-1 of every output line,
   vertical x2.4 as GDS_ScaleV. Doing this for each strip of a frame gives
   the same page as GDS_ScaleV on the assembled 640x200 image. */
void GDS_PlaceStrip (const unsigned char* strip, int x0, int width,
		     unsigned char* dst, long dst_pitch);

/* Full reference scaling 320x200 -> 640x480 (pitch 640). */
/* Builds the table GDS_PlaceStripSingle then uses for strips that are */
/*  word aligned (width and x0 multiples of 4 and 2): 65536 words (256 */
/*  KB), two source pixels to one doubled word, so 4 pixels cost one word */
/*  read, two table reads and two word writes. Returns the table, or NULL */
/*  if out of memory (the byte by byte doubling is then used). */
const void* GDS_InitDouble16 (void);

/* Same as GDS_PlaceStrip for a strip of 200 rows of width bytes, not */
/*  doubled: each source row is doubled into its first output row, the */
/*  repeated rows are copied from the row above. */
void GDS_PlaceStripSingle (const unsigned char* strip, int x0, int width,
			   unsigned char* dst, long dst_pitch);

/* The same 480 rows for a display of 320 pixels per row (gdsrecv -w320: */
/*  the G300's pixels twice as wide): a full 320x200 image, each source */
/*  row copied once, the repeated rows copied from the row above. dst: */
/*  column 0 of row 0, rows dst_pitch bytes apart. */
void GDS_PlaceFull320 (const unsigned char* src, unsigned char* dst,
		       long dst_pitch);

/* The whole 320x200 screen to 640x480 (PC checks: -framelog, -dumpdir). */
/*  work: GDS_OUT_W*GDS_SRC_H bytes, given by the caller, so that a node */
/*  that never calls this does not carry 128 KB of static buffer. */
void GDS_ScaleFull (const unsigned char* src, unsigned char* dst,
		    unsigned char* work);

#endif
