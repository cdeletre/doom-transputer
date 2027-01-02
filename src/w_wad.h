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
/*	WAD I/O functions. */
/* */
/*----------------------------------------------------------------------------- */


#ifndef __W_WAD__
#define __W_WAD__

#include <stdio.h>


#ifdef __GNUG__
#pragma interface
#endif


/* */
/* TYPES */
/* */
typedef struct
{
    /* Should be "IWAD" or "PWAD". */
    char		identification[4];		
    int			numlumps;
    int			infotableofs;
    
} wadinfo_t;


typedef struct
{
    int			filepos;
    int			size;
    char		name[8];
    
} filelump_t;

/* */
/* WADFILE I/O related stuff. */
/* */
typedef struct
{
    char	name[8];
    FILE*	handle;	/* NULL: reloadable file, reopen on read */
    int		position;
    int		size;
} lumpinfo_t;


extern	void**		lumpcache;
extern	lumpinfo_t*	lumpinfo;
extern	int		numlumps;

/* -wadstat: lumps read since reset, and the seconds taken (w_wad.c) */
extern	double		(*w_statclock) (void);
extern	long		w_statreads;
extern	long		w_statbytes;
extern	double		w_statsecs;

void    W_InitMultipleFiles (char** filenames);
void    W_Reload (void);

int	W_CheckNumForName (char* name);
int	W_GetNumForName (char* name);

int	W_LumpLength (int lump);
void    W_ReadLump (int lump, void *dest);

/* zero padding after cached lumps and composite textures, see W_CacheLumpNum */
#define W_CACHEPAD	128

void*	W_CacheLumpNum (int lump, int tag);
void*	W_CacheLumpName (char* name, int tag);




#endif
/*----------------------------------------------------------------------------- */
/* */
/* $Log:$ */
/* */
/*----------------------------------------------------------------------------- */
