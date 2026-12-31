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

/* Full reference scaling 320x200 -> 640x480 (pitch 640). */
void GDS_ScaleFull (const unsigned char* src, unsigned char* dst);

#endif
