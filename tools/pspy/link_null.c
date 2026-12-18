/* Couche lien nulle : aucun materiel. OpenLink echoue (ER_NO_LINK).
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include "inmos.h"
#include "linkio.h"
#include "cklib.h"

LINK OpenLink(char *Name) { (void)Name; return ER_NO_LINK; }
int CloseLink(LINK LinkId) { (void)LinkId; return SUCCEEDED; }
int ReadLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{ (void)LinkId; (void)Buffer; (void)Count; (void)Timeout; return ER_LINK_CANT; }
int WriteLink(LINK LinkId, unsigned char *Buffer, unsigned int Count, int Timeout)
{ (void)LinkId; (void)Buffer; (void)Count; (void)Timeout; return ER_LINK_CANT; }
int ResetLink(LINK LinkId) { (void)LinkId; return SUCCEEDED; }
int AnalyseLink(LINK LinkId) { (void)LinkId; return SUCCEEDED; }
int TestError(LINK LinkId) { (void)LinkId; return 0; }
