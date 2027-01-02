/* Emacs style mode select   -*- C++ -*- */
/*----------------------------------------------------------------------------- */
/* */
/* $Id:$ */
/* */
/* Copyright (C) 1993-1996 by id Software, Inc. */
/* */
/* This source is available for distribution and/or modification */
/* only under the terms of the DOOM Source Code License as */
/* published by id Software. All rights reserved. */
/* */
/* The source is distributed in the hope that it will be useful, */
/* but WITHOUT ANY WARRANTY; without even the implied warranty of */
/* FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License */
/* for more details. */
/* */
/* DESCRIPTION: */
/*	System specific interface stuff. */
/* */
/*----------------------------------------------------------------------------- */


#ifndef __I_VIDEO__
#define __I_VIDEO__


#include "doomtype.h"

#ifdef __GNUG__
#pragma interface
#endif


/* Called by D_DoomMain, */
/* determines the hardware configuration */
/* and sets up the video mode */
void I_InitGraphics (void);


void I_ShutdownGraphics(void);

/* Takes full 8 bit values. */
void I_SetPalette (byte* palette);

void I_UpdateNoBlit (void);
void I_FinishUpdate (void);
boolean I_FrameMine (void);	/* -interleave: this node renders the coming frame */
void I_MarkView (void);		/* -interleave: before the view, to find its holes */

/* central logic node (d_logic.c) */
void I_SetDelegate (int node);	/* -logic: this frame is drawn by that node */
void I_SetFrameNumber (long f);	/* -renderonly: frame number from the snapshot */
long I_GetFrameNumber (void);
void I_SendWantScreen (void);	/* -logic: displayed image, please */
/* links to the other nodes (platform/pc/i_link.c): 0 at end of file */
int I_LinkWrite (int fd, const void* buf, long len);
int I_LinkRead (int fd, void* buf, long len);
/* i_lasync.c: a write handed to a writer process per slot (0-31) on */
/*  Helios, done at once elsewhere; buf unchanged until the wait */
int I_LinkWriteAsync (int slot, int fd, const void* buf, long len);
int I_LinkAsyncWait (int slot);
/* i_dlink.c: LOGIC's traffic on links in dumb mode (-nodelink, -snaplink, */
/*  -snapfwd); I_LinkRead and I_LinkWrite go there for those descriptors */
void I_DLinkInit (long maxmsg, int snapin, int retout, int tonode0,
		  int fromnode0);
int I_DLinkRead (int fd, void* buf, long len);
int I_DLinkWrite (int fd, const void* buf, long len);
void I_DLinkEnd (void);
void I_DLinkNodeEnd (void);

/* Wait for vertical retrace or pause a bit. */
void I_WaitVBL(int count);

void I_ReadScreen (byte* scr);

void I_BeginRead (void);
void I_EndRead (void);



#endif
/*----------------------------------------------------------------------------- */
/* */
/* $Log:$ */
/* */
/*----------------------------------------------------------------------------- */
