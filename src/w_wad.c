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
/* $Log:$ */
/* */
/* DESCRIPTION: */
/*	Handles WAD file header, directory, lump I/O. */
/* */
/*----------------------------------------------------------------------------- */


static const char
rcsid[] = "$Id: w_wad.c,v 1.5 1997/02/03 16:47:57 b1 Exp $";


/* C89: only ISO C library calls (stdio), so the same code runs under
   Helios (host file server or SCSI file server) and on the PC. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomtype.h"
#include "m_swap.h"
#include "i_system.h"
#include "z_zone.h"
#include "m_str.h"

#ifdef __GNUG__
#pragma implementation "w_wad.h"
#endif
#include "w_wad.h"
#include "d_logic.h"	/* -logicprof: DL_ProfStart, DL_ProfEnd */
#include "r_defs.h"
#include <stddef.h>

/* Compile-time layout checks for the structs that are still overlaid on
   WAD data (C89: a negative array size is a compile error). They fail if
   the compiler pads them differently from the file format; the map
   records are read byte by byte instead (see p_setup.c). */
#define WAD_LAYOUT_CHECK(name, cond)	typedef char name[(cond) ? 1 : -1]
WAD_LAYOUT_CHECK (check_wadinfo_size, sizeof(wadinfo_t) == 12);
WAD_LAYOUT_CHECK (check_filelump_size, sizeof(filelump_t) == 16);
WAD_LAYOUT_CHECK (check_patch_columnofs, offsetof(patch_t, columnofs) == 8);
/* Helios C pads every struct to a multiple of 4 (sizeof(post_t) == 4), but
   posts are only walked through byte pointers, never by sizeof: check the
   field offsets instead. */
WAD_LAYOUT_CHECK (check_post_length, offsetof(post_t, length) == 1);






/* */
/* GLOBALS */
/* */

/* Location of each lump on disk. */
lumpinfo_t*		lumpinfo;		
int			numlumps;

void**			lumpcache;



void strupr (char* s)
{
    while (*s) { *s = toupper(*s); s++; }
}

static int filelength (FILE* handle)
{
    long	cur, len;

    cur = ftell (handle);
    if (fseek (handle, 0L, SEEK_END) != 0)
	I_Error ("Error seeking");
    len = ftell (handle);
    fseek (handle, cur, SEEK_SET);
    return (int) len;
}


void
ExtractFileBase
( char*		path,
  char*		dest )
{
    char*	src;
    int		length;

    src = path + strlen(path) - 1;
    
    /* back up until a \ or the start */
    while (src != path
	   && *(src-1) != '\\'
	   && *(src-1) != '/')
    {
	src--;
    }
    
    /* copy up to eight characters */
    memset (dest,0,8);
    length = 0;
    
    while (*src && *src != '.')
    {
	if (++length == 9)
	    I_Error ("Filename base of %s >8 chars",path);

	*dest++ = toupper((int)*src++);
    }
}





/* */
/* LUMP BASED ROUTINES. */
/* */

/* */
/* W_AddFile */
/* All files are optional, but at least one file must be */
/*  found (PWAD, if all required lumps are present). */
/* Files with a .wad extension are wadlink files */
/*  with multiple lumps. */
/* Other files are single lumps with the base filename */
/*  for the lump name. */
/* */
/* If filename starts with a tilde, the file is handled */
/*  specially to allow map reloads. */
/* But: the reload feature is a fragile hack... */

int			reloadlump;
char*			reloadname;


void W_AddFile (char *filename)
{
    wadinfo_t		header;
    lumpinfo_t*		lump_p;
    int			i;
    FILE*		handle;
    int			length;
    int			startlump;
    filelump_t*		fileinfo;
    filelump_t*		fileinfo_mem;
    filelump_t		singleinfo;
    FILE*		storehandle;
    
    /* open the file and add to directory */

    /* handle reload indicator. */
    if (filename[0] == '~')
    {
	filename++;
	reloadname = filename;
	reloadlump = numlumps;
    }
		
    fileinfo_mem = NULL;
    if ( (handle = fopen (filename,"rb")) == NULL)
    {
	printf (" couldn't open %s\n",filename);
	return;
    }

    printf (" adding %s\n",filename);
    startlump = numlumps;
	
    if (M_StrCaseCmp (filename+strlen(filename)-3 , "wad" ) )
    {
	/* single lump file */
	fileinfo = &singleinfo;
	singleinfo.filepos = 0;
	singleinfo.size = LONG(filelength(handle));
	ExtractFileBase (filename, singleinfo.name);
	numlumps++;
    }
    else 
    {
	/* WAD file */
	if (fread (&header, sizeof(header), 1, handle) != 1)
	    I_Error ("W_AddFile: can't read header of %s", filename);
	if (strncmp(header.identification,"IWAD",4))
	{
	    /* Homebrew levels? */
	    if (strncmp(header.identification,"PWAD",4))
	    {
		I_Error ("Wad file %s doesn't have IWAD "
			 "or PWAD id\n", filename);
	    }
	    
	    /* ???modifiedgame = true; */
	}
	header.numlumps = LONG(header.numlumps);
	header.infotableofs = LONG(header.infotableofs);
	length = header.numlumps*sizeof(filelump_t);
	fileinfo = fileinfo_mem = malloc (length);
	if (!fileinfo)
	    I_Error ("W_AddFile: out of memory");
	fseek (handle, header.infotableofs, SEEK_SET);
	if (fread (fileinfo, 1, length, handle) != (size_t) length)
	    I_Error ("W_AddFile: can't read directory of %s", filename);
	numlumps += header.numlumps;
    }

    
    /* Fill in lumpinfo */
    lumpinfo = realloc (lumpinfo, numlumps*sizeof(lumpinfo_t));

    if (!lumpinfo)
	I_Error ("Couldn't realloc lumpinfo");

    lump_p = &lumpinfo[startlump];
	
    storehandle = reloadname ? NULL : handle;
	
    for (i=startlump ; i<numlumps ; i++,lump_p++, fileinfo++)
    {
	lump_p->handle = storehandle;
	lump_p->position = LONG(fileinfo->filepos);
	lump_p->size = LONG(fileinfo->size);
	strncpy (lump_p->name, fileinfo->name, 8);
    }
	
    if (fileinfo_mem)
	free (fileinfo_mem);

    if (reloadname)
	fclose (handle);
}




/* */
/* W_Reload */
/* Flushes any of the reloadable lumps in memory */
/*  and reloads the directory. */
/* */
void W_Reload (void)
{
    wadinfo_t		header;
    int			lumpcount;
    lumpinfo_t*		lump_p;
    int			i;
    FILE*		handle;
    int			length;
    filelump_t*		fileinfo;
    filelump_t*		fileinfo_mem;
	
    if (!reloadname)
	return;
		
    if ( (handle = fopen (reloadname,"rb")) == NULL)
	I_Error ("W_Reload: couldn't open %s",reloadname);

    if (fread (&header, sizeof(header), 1, handle) != 1)
	I_Error ("W_Reload: can't read header");
    lumpcount = LONG(header.numlumps);
    header.infotableofs = LONG(header.infotableofs);
    length = lumpcount*sizeof(filelump_t);
    fileinfo = fileinfo_mem = malloc (length);
    if (!fileinfo)
	I_Error ("W_Reload: out of memory");
    fseek (handle, header.infotableofs, SEEK_SET);
    if (fread (fileinfo, 1, length, handle) != (size_t) length)
	I_Error ("W_Reload: can't read directory");
    
    /* Fill in lumpinfo */
    lump_p = &lumpinfo[reloadlump];
	
    for (i=reloadlump ;
	 i<reloadlump+lumpcount ;
	 i++,lump_p++, fileinfo++)
    {
	if (lumpcache[i])
	    Z_Free (lumpcache[i]);

	lump_p->position = LONG(fileinfo->filepos);
	lump_p->size = LONG(fileinfo->size);
    }
	
    free (fileinfo_mem);
    fclose (handle);
}



/* */
/* W_InitMultipleFiles */
/* Pass a null terminated list of files to use. */
/* All files are optional, but at least one file */
/*  must be found. */
/* Files with a .wad extension are idlink files */
/*  with multiple lumps. */
/* Other files are single lumps with the base filename */
/*  for the lump name. */
/* Lump names can appear multiple times. */
/* The name searcher looks backwards, so a later file */
/*  does override all earlier ones. */
/* */
void W_InitMultipleFiles (char** filenames)
{	
    int		size;
    
    /* open all the files, load headers, and count lumps */
    numlumps = 0;

    /* will be realloced as lumps are added */
    lumpinfo = malloc(1);	

    for ( ; *filenames ; filenames++)
	W_AddFile (*filenames);

    if (!numlumps)
	I_Error ("W_InitFiles: no files found");
    
    /* set up caching */
    size = numlumps * sizeof(*lumpcache);
    lumpcache = malloc (size);
    
    if (!lumpcache)
	I_Error ("Couldn't allocate lumpcache");

    memset (lumpcache,0, size);
}




/* */
/* W_InitFile */
/* Just initialize from a single file. */
/* */
void W_InitFile (char* filename)
{
    char*	names[2];

    names[0] = filename;
    names[1] = NULL;
    W_InitMultipleFiles (names);
}



/* */
/* W_NumLumps */
/* */
int W_NumLumps (void)
{
    return numlumps;
}



/* */
/* W_CheckNumForName */
/* Returns -1 if name not found. */
/* */

int W_CheckNumForName (char* name)
{
    union {
	char	s[9];
	int	x[2];
	
    } name8;
    
    int		v1;
    int		v2;
    lumpinfo_t*	lump_p;

    /* make the name into two integers for easy compares */
    strncpy (name8.s,name,8);

    /* in case the name was a fill 8 chars */
    name8.s[8] = 0;

    /* case insensitive */
    strupr (name8.s);		

    v1 = name8.x[0];
    v2 = name8.x[1];


    /* scan backwards so patch lump files take precedence */
    lump_p = lumpinfo + numlumps;

    while (lump_p-- != lumpinfo)
    {
	if ( *(int *)lump_p->name == v1
	     && *(int *)&lump_p->name[4] == v2)
	{
	    return lump_p - lumpinfo;
	}
    }

    /* TFB. Not found. */
    return -1;
}




/* */
/* W_GetNumForName */
/* Calls W_CheckNumForName, but bombs out if not found. */
/* */
int W_GetNumForName (char* name)
{
    int	i;

    i = W_CheckNumForName (name);
    
    if (i == -1)
      I_Error ("W_GetNumForName: %s not found!", name);
      
    return i;
}


/* */
/* W_LumpLength */
/* Returns the buffer size needed to load the given lump. */
/* */
int W_LumpLength (int lump)
{
    if (lump >= numlumps)
	I_Error ("W_LumpLength: %i >= numlumps",lump);

    return lumpinfo[lump].size;
}



/* */
/* W_ReadLump */
/* Loads the lump into the given buffer, */
/*  which must be >= W_LumpLength(). */
/* */
void
W_ReadLump
( int		lump,
  void*		dest )
{
    int		c;
    lumpinfo_t*	l;
    FILE*	handle;
    double	t0 = w_statclock ? w_statclock () : 0.0;

    DL_ProfStart (21);
	
    if (lump >= numlumps)
	I_Error ("W_ReadLump: %i >= numlumps",lump);

    l = lumpinfo+lump;
	
    /* ??? I_BeginRead (); */
	
    if (l->handle == NULL)
    {
	/* reloadable file, so use open / read / close */
	if ( (handle = fopen (reloadname,"rb")) == NULL)
	    I_Error ("W_ReadLump: couldn't open %s",reloadname);
    }
    else
	handle = l->handle;
		
    fseek (handle, l->position, SEEK_SET);
    c = (int) fread (dest, 1, l->size, handle);

    if (c < l->size)
	I_Error ("W_ReadLump: only read %i of %i on lump %i",
		 c,l->size,lump);	

    if (l->handle == NULL)
	fclose (handle);
		
    /* ??? I_EndRead (); */
    DL_ProfEnd (21);
    if (w_statclock)
    {
	w_statreads++;
	w_statbytes += l->size;
	w_statsecs += w_statclock () - t0;
    }
}

/* -wadstat (d_logic.c, render nodes): lumps read, and the time taken */
double	(*w_statclock) (void);
long	w_statreads;
long	w_statbytes;
double	w_statsecs;




/* */
/* W_CacheLumpNum */
/* */
void*
W_CacheLumpNum
( int		lump,
  int		tag )
{
    byte*	ptr;

    if ((unsigned)lump >= numlumps)
	I_Error ("W_CacheLumpNum: %i >= numlumps",lump);
		
    if (!lumpcache[lump])
    {
	/* read the lump in */
	
	/*printf ("cache miss on lump %i\n",lump); */
	/* W_CACHEPAD zero bytes after the lump: the column drawer reads up
	   to 127 bytes past short wall columns ("tutti-frutti"). Without the
	   pad it reads whatever block follows in the zone, which differs
	   between render nodes and breaks bit-exact strip rendering. */
	ptr = Z_Malloc (W_LumpLength (lump) + W_CACHEPAD, tag, &lumpcache[lump]);
	W_ReadLump (lump, lumpcache[lump]);
	memset (ptr + W_LumpLength (lump), 0, W_CACHEPAD);
    }
    else
    {
	/*printf ("cache hit on lump %i\n",lump); */
	/* Z_ChangeTag2 only stores the tag: skip the call when the block */
	/*  already has it (R_GetColumn asks for PU_CACHE on every wall */
	/*  column). A bad block id still goes through Z_ChangeTag's check. */
	memblock_t*	block = (memblock_t *) ((byte *) lumpcache[lump]
						- sizeof (memblock_t));

	if (block->id != 0x1d4a11 || block->tag != tag)
	    Z_ChangeTag (lumpcache[lump],tag);
    }
	
    return lumpcache[lump];
}



/* */
/* W_CacheLumpName */
/* */
void*
W_CacheLumpName
( char*		name,
  int		tag )
{
    return W_CacheLumpNum (W_GetNumForName(name), tag);
}


/* */
/* W_Profile */
/* Never called (see p_setup.c); its table takes 100 KB, so it is */
/*  compiled only with -DW_PROFILE. */
/* */
#ifdef W_PROFILE
int		info[2500][10];
int		profilecount;

void W_Profile (void)
{
    int		i;
    memblock_t*	block;
    void*	ptr;
    char	ch;
    FILE*	f;
    int		j;
    char	name[9];
	
	
    for (i=0 ; i<numlumps ; i++)
    {	
	ptr = lumpcache[i];
	if (!ptr)
	{
	    ch = ' ';
	    continue;
	}
	else
	{
	    block = (memblock_t *) ( (byte *)ptr - sizeof(memblock_t));
	    if (block->tag < PU_PURGELEVEL)
		ch = 'S';
	    else
		ch = 'P';
	}
	info[i][profilecount] = ch;
    }
    profilecount++;
	
    f = fopen ("waddump.txt","w");
    name[8] = 0;

    for (i=0 ; i<numlumps ; i++)
    {
	memcpy (name,lumpinfo[i].name,8);

	for (j=0 ; j<8 ; j++)
	    if (!name[j])
		break;

	for ( ; j<8 ; j++)
	    name[j] = ' ';

	fprintf (f,"%s ",name);

	for (j=0 ; j<profilecount ; j++)
	    fprintf (f,"    %c",info[i][j]);

	fprintf (f,"\n");
    }
    fclose (f);
}
#endif /* W_PROFILE */


