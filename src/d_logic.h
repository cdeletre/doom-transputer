/*
 * d_logic.h -- central logic node (see d_logic.c).
 */
#ifndef D_LOGIC_H
#define D_LOGIC_H

#include "doomtype.h"

void	DL_Init (void);
boolean	DL_Logic (void);		/* -logic N */
boolean	DL_RenderOnly (void);		/* -renderonly */
boolean	DL_CanDelegate (boolean wipe);	/* LOGIC: coming frame may go out */
void	DL_Delegate (void);		/* LOGIC: its snapshot */
void	DL_Split (int k);		/* -logicprof: part of a step */
void	DL_ProfStart (int k);		/* -logicprof: part of a post */
void	DL_ProfEnd (int k);
void	DL_Send (boolean borderafter);	/* LOGIC: to the next render node */
void	DL_CollectAll (void);		/* LOGIC: all "lines seen" returns */
void	DL_WipeStart (void);		/* LOGIC: start screen of a wipe */
void	DL_OwnFrame (boolean wipe);	/* LOGIC: before drawing a frame */
void	DL_MappedLog (void);		/* -mappedlog, end of -timedemo */
void	DL_RenderLoop (void);		/* render node: never returns */

#endif
