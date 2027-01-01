/* gdsfast.h -- strip placement from on-chip RAM (gdsfast.c, Helios only). */
#ifndef GDSFAST_H
#define GDSFAST_H

/* Copies the gds_scale.c module into on-chip RAM and reserves an on-chip */
/*  stack; without on-chip RAM, the calls below stay plain calls. */
void GdsFast_Init (void);

/* GDS_PlaceStripSingle with its stack in on-chip RAM */
void GdsFast_PlaceStripSingle (const unsigned char* strip, int x0, int width,
			       unsigned char* dst, long dst_pitch);

#endif
