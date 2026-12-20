/*{{{  header */
/*
 * --------------------------------------------------
 *
 * check.c  --  check program
 * 
 * renamed to ispy - cos its a better name
 *
 * Andy Rabagliati INMOS
 * 
 * Modified by Jeremy Thorp
 *
 * Adapted for Autronica, TRONDHEIM, Norway, under contract to
 * 0yvind Teig <teig@autronica.no> for link on their boards.
 *
 *
 * Copyright andyr@wizzy.com (Andy Rabagliati)         30 August 1994
 *                                                    18 January 1995
 * 
 * 3.24 - Updated November 2014 John Snowdon <john.snowdon@newcastle.ac.uk)
 *			- Several fixes to work within Linux 3.x.x
 * 3.25 - Updated January 2016 John Snowdon <john.snowdon@newcastle.ac.uk)
 *			- Start to tidy up code in prep for development of Python version
 *
 * This code may be freely used, provided above credits remain intact
 * the CREDITS #define below is kept. Any modifications must be
 * distributed in source.
 * 
 * --------------------------------------------------
 */

char *PROGRAM_NAME = "pspy";

#define VERSION_NUMBER  "1.0"            /* pspy */
#define VERSION_DATE    "December 2026"  /* pspy (ispy 3.25 de philpem : January 2016) */
#define CREDITS         "by Andy Rabagliati <andyr@wizzy.com>\nchanges to work with Linux 3.x.x by John Snowdon <john.snowdon@newcastle.ac.uk>\n"
#define WWW             "<URL https://github.com/megatron-uk/>"
#define AUTRONICA       "originally for AUTRONICA, Trondheim, Norway"
#define MyBanner "   # Part rate Link# [  Link0  Link1  Link2  Link3 ]"

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include "linkio.h"

#ifdef RISCOS
#ifndef DEFAULTLINK
#define DEFAULTLINK "TMB"
#endif
#else
/* for isatty */
#ifdef MSDOS
#include <io.h>
#else
#ifndef isatty
#include <unistd.h>
#endif
#endif
#endif /* !RISCOS */
#include <ctype.h>
#include <string.h>

#include "inmos.h"
#include "iserver.h"
#undef PROGRAM_NAME         /* remove one defined in iserver.h */
#include "checklib.h"
#include "cklib.h"
#include "parsytec.h"           /* pspy : mode Parsytec /pa */
#include "plage.h"              /* pspy : /t, test d'une plage d'adresses */
#include "dsccmp.h"             /* pspy : comparaison au .dsc (/d) */

#include "type16.h"
#include "type32.h"
#include "check16.h"
#include "check32.h"
#include "c00416.h"
#include "c00432.h"

#define SWITCHAR 	'-'
#define SEGSIZE  	511
#define MAXLENGTH 	1024          /* maximum route length */
#define PERLINE 	9
#define CocoPops        0
#define VerboseSwitch   1

#define DEBUG(x) { if (CocoPops) { fputs("(", stdout); printf x; fputs(")", stdout); fputc((VerboseSwitch ? '\n' : ' '), stdout); fflush(stdout); } }
#define INFO(x) { if (VerboseSwitch) printf x ; fflush(stdout); }

void Usage(void)
{
	printf("\nUsage:  %s [%coption...] [ < file ]    --  version %s of %s.\n\n", PROGRAM_NAME, SWITCHAR, VERSION_NUMBER, VERSION_DATE);
	printf("        This tests the network connectivity\n");
	printf("        and can compare this to a file from a previous run\n\n");
	printf("Options:\n");
	printf(" %cn        :  do not reset the root transputer\n", SWITCHAR);
	printf(" %cr        :  reset the root transputer subsystem\n", SWITCHAR);
	printf(" %cc4       :  read the state of all C004s found\n", SWITCHAR);
	printf(" %ccl       :  read the state of C004s, long form\n", SWITCHAR);
	printf(" %ccr       :  reset all C004s found\n", SWITCHAR);
	printf(" %ccs       :  set all C004s in filename\n", SWITCHAR);
	printf(" %cl <name> :  use this link, else TRANSPUTER envr. var, else %s\n", SWITCHAR, DEFAULTLINK);
	printf(" %cf <file> :  read the network template from this file\n", SWITCHAR);
	printf(" %cp        :  read the network template from stdin\n", SWITCHAR);
	/* pspy : options /pa, /d, /u, /e, /j et /m */
	printf(" %cpa       :  mode Parsytec : reset des noeuds du MC2 par leur\n", SWITCHAR);
	printf("              registre 0xC0, lettre p/i/- en fin de ligne\n");
	printf(" %cd <file> :  compare le reseau a ce plan .dsc (lignes # a la fin)\n", SWITCHAR);
	printf(" %cu <n>    :  entree utilisateur 1 a 8 du plan (1 par defaut)\n", SWITCHAR);
	printf(" %ce        :  garde les liens du .dsc tels quels (comme ncmcfg -x)\n", SWITCHAR);
	printf(" %cj <file> :  journal : lignes de trace de pspy (# reset ...) dans ce\n", SWITCHAR);
	printf("              fichier, en plus de la sortie d'erreur avec %ci\n", SWITCHAR);
	printf(" %ct <n> <adr> <taille> :  teste la plage d'adresses (hexa) du noeud n ;\n", SWITCHAR);
	printf("              le noeud reste arrete (relancer %cr %cpa ensuite)\n", SWITCHAR, SWITCHAR);
	printf(" %cm <file> :  accepte, sans effet (fichier de carte jamais lu)\n", SWITCHAR);   /* pspy */
	printf(" %cx        :  ignore any network template\n", SWITCHAR);
#ifdef RISCOS
	printf("              Without -f or -p, discover without an input template.\n");
#endif
	printf(" %ci        :  Information - gives progress reports\n", SWITCHAR);
	printf(" %ch        :  This help page\n\n", SWITCHAR);
	printf( "                                     %s\n",     AUTRONICA);
	printf( "%s %s\n",     CREDITS, WWW);
	
	exit(0);
}

static unsigned char SSRESETHI[] =
{0,                             /* poke */
 0, 0, 0, 0,                    /* reset */
 1, 0, 0, 0};                   /* asserted */
static unsigned char SSRESETLO[] =
{0,                             /* poke */
 0, 0, 0, 0,                    /* reset */
 0, 0, 0, 0};                   /* de-asserted */
static unsigned char SSANALYSEHI[] =
{0,                             /* poke */
 1, 0, 0, 0,                    /* analyse */
 1, 0, 0, 0};                   /* asserted */
static unsigned char SSANALYSELO[] =
{0,                             /* poke */
 1, 0, 0, 0,                    /* analyse */
 0, 0, 0, 0};                   /* de-asserted */

static unsigned char BOOTSTRING[] =
{23,                            /* length of bootstrap            * ls 2 bits
				 * 1, so its a data     * packet for 1/2
				 * speed links    */
 0xB1,                          /* AJW 1, allow for Iptr store    */
 0xD1,                          /* STL 1                          */
 0x24, 0xF2,                    /* MINT                           */
 0x21, 0xFC,                    /* STHF                           */
 0x24, 0xF2,                    /* MINT                           */
 0x21, 0xF8,                    /* STLF                           */
 0xF0,                          /* REV                            */
 0x60, 0x5C,                    /* LDNLP -4                       */
 0x2A, 0x2A, 0x2A, 0x4A,        /* LDC #AAAA                      */
 0xFF,                          /* OUTWORD                        */
 0x21, 0x2F, 0xFF,              /* START                          */
 0x02, 0x00};                   /* C004 read link                 */

int             kong = TRUE, c4read = 0;
struct tpstats *root;
LINK            TheLink;
char            LinkName[64];
char            FileName[256];
static const char *TemplateFile = NULL;
static int TemplateStdin = FALSE;
/* pspy : mode Parsytec /pa */
static int pa_mode = FALSE;
/* pspy : /d fichier.dsc, /u n, /e */
static char *DscFile = NULL;
static int DscUser = 1;
static int DscExact = FALSE;
/* pspy : /j fichier, journal des lignes de trace de pspy */
static char *JournalFile = NULL;
/* pspy : /t noeud adresse taille */
static int PlageNoeud = -1;
static unsigned long PlageA, PlageT;
static FILE *pa_journal = NULL;
static dsc_net DscNet;
static route_edge DscEdges[DSC_MAXLINK];
static char DscErr[200];        /* message "# dsc : ..." de /d, ou vide */

/* pspy : lit le plan de /d et calcule ses liens physiques, avant
 * l'exploration. Une erreur est gardee dans DscErr. Rend TRUE si le plan
 * est utilisable. */
static int dsc_charge(void)
{
    FILE *f = fopen(DscFile, "r");
    char err[160];
    int r;
    if (f == NULL) {
        sprintf(DscErr, "impossible d'ouvrir %.150s", DscFile);
        return FALSE;
    }
    r = dsc_read(f, &DscNet, err, sizeof err);
    fclose(f);
    if (r != 0) {
        if (r > 0)
            sprintf(DscErr, "%.100s ligne %d : %.70s", DscFile, r, err);
        else
            sprintf(DscErr, "%.100s : %.90s", DscFile, err);
        return FALSE;
    }
    /* pspy ne voit que les liens physiques : une liaison pair - impair
     * passe par un pont entre NCU (ncmcfg -p), autant qu'il en faut. */
    if (route_assign(&DscNet, DscExact, DSC_MAXLINK, DscEdges, err,
                     sizeof err) != 0) {
        sprintf(DscErr, "%.150s", err);
        return FALSE;
    }
    return TRUE;
}
/* pspy : etat du mode /pa */
static int pa_session = 0;          /* marque de session, 1..255 */
static int pa_explorations = 0;
static int pa_temoin_lien = -1;     /* lien du temoin en cours de test */
static int pa_temoin_repondu = FALSE;
static int info_on = FALSE;         /* /i, pour readprobes() */
static void pa_rate(struct tpstats *p, int retire);

/* pspy : ligne de trace de pspy, sur la sortie d'erreur avec /i et dans le
 * journal de /j (sous DOS, COMMAND.COM ne redirige pas la sortie
 * d'erreur). */
static void pa_trace(const char *fmt, ...)
{
    va_list ap;
    if (info_on) {
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
    }
    if (pa_journal != NULL) {
        va_start(ap, fmt);
        vfprintf(pa_journal, fmt, ap);
        va_end(ap);
        fflush(pa_journal);
    }
}

const char *byte_to_binary(int x) {
    static char b[9];
    int z;
    b[0] = '\0';
    for (z = 128; z > 0; z >>= 1) {
        strcat(b, ((x & z) == z) ? "1" : "0");
    }
    return b;
}

void readC004(struct c4stats * q) {
	unsigned int    length;
	unsigned char   query[2];
	unsigned char   raw[C004_PORTS];
	int             i;

	/* Identify C004 revision */
	query[0] = 8;
	query[1] = (char) q->route;
	setroute(TheLink, q->parent, 4);
	if (!sendiserver(TheLink, 2, query)) {
		AbortExit(PROGRAM_NAME, "Failed to ask for C004 %d type", q->tpid);
	}
	if (!getiserver(TheLink, &length, query, 2)) {
		AbortExit(PROGRAM_NAME, "Failed to read C004 %d type", q->tpid);
	}
	if ((length == 1) && ((query[0] == 'a') || (query[0] == 'b'))) {
		q->tptype = C4 + query[0] - 'a';
	} else {
		/* The helper performs an A/B behavioural probe and must return a
		 * single revision byte. An invalid reply cannot identify the chip. */
		AbortExit(PROGRAM_NAME, "C004 %d returned an invalid revision reply", q->tpid);
	}

	/*
	 * Read all 32 output selections.
	 * The target-side Occam code sends the 32 enquiry results back to us.
	 */
	query[0] = 2;
	query[1] = (unsigned char) q->route;
	if (!sendiserver(TheLink, (unsigned int) 2, query)) {
		AbortExit(PROGRAM_NAME, "Failed to query C004 %d", q->tpid);
	}
	if (!getiserver(TheLink, &length, raw, sizeof(raw)) || length != C004_PORTS) {
		AbortExit(PROGRAM_NAME, "C004 %d failed to return a complete configuration", q->tpid);
	}

	for (i = 0; i < C004_PORTS; i++) {
		if (q->tptype == C4) {
			/* C004a: enquiry reports the remembered input selection. */
			q->config[i] = (signed char)(raw[i] & 0x1F);
		} else {
			/* C004b: bit 7 indicates the output is connected */
			if (raw[i] & 0x80) {
				q->config[i] = (signed char)(raw[i] & 0x1F);
			} else {
				q->config[i] = C004_EMPTY;
			}
		}
	}
}

void writeresults(struct tpstats * root, char *LinkName, int c4read, int kong)
{
	struct tpstats *p;
	int error = FALSE;
	if (LinkName[0])
		printf("Using %s ", LinkName);
	printf("%s %s (%s)\n%s", PROGRAM_NAME, VERSION_NUMBER, VERSION_DATE, MyBanner);
	if (kong)
		printf(" CHANGES \n");
	else
		printf(" \n");
	for (p = root; p != NULL; p = p->next)
	{
		if (class(p->tptype) != C4)
		{
			error = writeup(p, c4read, 0);
			putchar('\n');
		} 
		else
		{
			if (c4read == 1)
			{
				writeC4((struct c4stats *) p);
				putchar('\n');
			} 
			else
			{
				if (c4read == 2)
				{
					writeCl((struct c4stats *) p);
					putchar('\n');
				}
			}
		}
	}
}

void test_root_int_mem(const unsigned int bpw, const unsigned char byte_value)
{
/* buffer 0 1 2 3  4  5  6  7  8  9 10 11 12
   32 bit       PP <  addr  >  <   data    >
   16 bit       PP <ad>  <dt>                    */

  unsigned char   buffer[30];
  int i, j;

  buffer[3] = 0;
  buffer[4] = buffer[5] = buffer[6] = 0;
  i = 3 + bpw;
  buffer[i++] = 0x80;
  for (j = 0; j < bpw; j++)
    buffer[i++] = byte_value;
  for (i = 0; i < 2048; i += bpw)
  {
    WriteLink(TheLink, &buffer[3], (2 * bpw) + 1, TIMEOUT);
      if (!(buffer[4] += bpw))
	buffer[5]++;
  }
  buffer[3] = 1;
  buffer[4] = buffer[5] = buffer[6] = 0;
  i = 3 + bpw;
  buffer[i] = 0x80;
  for (i = 0; i < 2048; i += bpw)
  {
    unsigned int byte_count;
    unsigned char mem_value[4];

    WriteLink(TheLink, &buffer[3], bpw + 1, TIMEOUT);
    readbytes(TheLink, mem_value, bpw);
    if (!(buffer[4] += bpw))
	buffer[5]++;
    for (byte_count = 0; byte_count < bpw; byte_count++)
      if (mem_value[byte_count] != byte_value)
	AbortExit(PROGRAM_NAME, "Root processor internal RAM failure");
  }
}

int findtype(void) {
	unsigned char   buffer[30];
	int             bytes, read_result, going;
	int             type = 0;
	char            bpw;
	
	bytes = WriteLink(TheLink, BOOTSTRING, sizeof(BOOTSTRING), TIMEOUT);
	if (bytes == sizeof(BOOTSTRING)) {
		int count = 0;
		bytes = 0;
		going = TRUE;
		while (going) {
			read_result = ReadLink(TheLink, &buffer[bytes], 1, 1);
			count++;
			if (count >= 30) {
				going = FALSE;
			} else if (read_result == 1) {
				bytes++;
			} else if (read_result != ER_LINK_NOSYNC) {
				going = FALSE;
			}
		}
		
		if (bytes == 0) {
			AbortExit(PROGRAM_NAME, "Failed to determine Root Transputer type (result %d)", read_result);
		}
		
		switch (bytes) {
			case 1:
				return (C4);
				break;
			case 2:
				if ((buffer[0] == 0xAA) && (buffer[1] == 0xAA))	{
					type = T16;
					bpw = 2;
				} else {
					AbortExit(PROGRAM_NAME, "Failed to determine Root Transputer type, received %d bytes", bytes);
				}
				break;
			case 4:
				if ((buffer[0] == 0xAA) && (buffer[1] == 0xAA))	{
					type = T32;
					bpw = 4;
				} else {
					AbortExit(PROGRAM_NAME, "Failed to determine Root Transputer type, received %d bytes", bytes);
				}
				break;
			default:
				AbortExit(PROGRAM_NAME, "Failed to determine Root Transputer type, received %d bytes", bytes);
		}
	} else {
		AbortExit(PROGRAM_NAME, "Failed to boot Root Transputer, only took %d byte(s)", bytes);
		/* test_root_int_mem((int) bpw, (unsigned char) 0x55);
		test_root_int_mem((int) bpw, (unsigned char) 0xAA); */
	}
	return (type);
}

void ramtest(struct tpstats * p, int link) {
	unsigned char   testcommand[3];
	setroute(TheLink, p, link);
	testcommand[0] = 0xFF;
	testcommand[1] = 0xFF;
	switch (p->linkno[link]) {
		case T16:
			testcommand[2] = TAG_TEST16;
			break;
		case T32:
			testcommand[2] = TAG_TEST32;
			break;
	}
	if (WriteLink(TheLink, testcommand, 3, TIMEOUT) != 3) {
		writeresults(root, LinkName, c4read, kong);
		AbortExit(PROGRAM_NAME, "Partial results : Timed out sending RAMTEST to processor %d", p->tpid);
	}
}       

void linkspeed(struct tpstats * p){
	static unsigned char LINKSPEED[] = {0xFF, 0xFF, TAG_LSPEED};
	setroute(TheLink, p->parent, p->route);
	if (WriteLink(TheLink, LINKSPEED, 3, TIMEOUT) == 3){
		return;
	} else {
		pa_rate(p, TRUE);   /* pspy : /pa, message clair et code 1 */
		writeresults(root, LinkName, c4read, kong);
		AbortExit(PROGRAM_NAME, "Partial results : Timed out testing link speed for processor %d", p->tpid);
	}
} 

void sendid(struct tpstats * p) {
	unsigned char   int16[2];
	int16[0] = (unsigned char) p->tpid & 0xFF;
	int16[1] = (unsigned char) p->tpid >> 8;
	if (pa_mode) {      /* pspy : numero marque (session << 8) | tpid */
		unsigned id;
		if (p->tpid > 254) {
			writeresults(root, LinkName, c4read, kong);
			fprintf(stderr, "%s : plus de 254 transputers, /pa impossible\n", PROGRAM_NAME);
			exit(1);
		}
		id = pa_id(pa_session, p->tpid);
		int16[0] = (unsigned char) (id & 0xFF);
		int16[1] = (unsigned char) ((id >> 8) & 0xFF);
	}
	setroute(TheLink, p->parent, p->route);
	if (!sendiserver(TheLink, 2, int16)) {
		pa_rate(p, FALSE);   /* pspy : /pa, message clair et code 1 */
		writeresults(root, LinkName, c4read, kong);
		AbortExit(PROGRAM_NAME, "Partial results : Failed to send Transputer id to processor %d", p->tpid);
	}
}

struct tpstats *create(struct tpstats * parent, int link) {
    struct tpstats *p;
    int             i;

    for (p = root; p->next != NULL; p = p->next);
    if (parent->linkno[link] == C4) {
	p->next = (struct tpstats *) Malloc(sizeof(struct c4stats));
	p->next->tpid = p->tpid + 1;
	p = p->next;
    } else {
	p->next = (struct tpstats *) Malloc(sizeof(struct tpstats));
	p->next->tpid = p->tpid + 1;
	p = p->next;
	p->procspeed = 0;
	p->bootlink = 255;
	p->linkspeed = 0.0f;
	for (i = 0; i < 4; i++){
	    p->links[i] = NULL;
	    p->linkno[i] = UNKNOWN;
	}
    }
    p->next = NULL;
    parent->links[link] = p;
    p->routelen = parent->routelen + 1;
    p->tptype = parent->linkno[link];
    p->parent = parent;
    p->route = link;
    p->info[0] = '\0';
    return (p);
}                               /* create */


void
getstats(struct tpstats *p) {
	unsigned char   string[6];
	unsigned int    i = 0;
	int             tptype;
	if ((getiserver(TheLink, &i, string, sizeof(string))) && (i == 6)) {
		tptype = string[0] + ((char) string[1] << 8);
		if (p->tptype == T32) {
			p->tptype = tptype;
		} else if ((p->tptype == T16) && (class(tptype) == T_414)) {
			p->tptype = T_212;
		}
		p->bootlink = string[3];
		p->links[p->bootlink] = p->parent;
		if (p->parent != NULL) {
			p->linkno[p->bootlink] = p->route;
			p->parent->linkno[p->route] = p->bootlink;
		} else {
			p->linkno[p->bootlink] = HOST_TAG;
		}
		p->procspeed = string[2];
		p->linkspeed = (float) (string[4] + (string[5] << 8));
		if (p->linkspeed != 0.0f) {
			p->linkspeed = (float) (256.0E6 / p->linkspeed);
		}
	} else {
		pa_rate(p, TRUE);   /* pspy : /pa, message clair et code 1 */
		writeresults(root, LinkName, c4read, kong);
		AbortExit(PROGRAM_NAME, "%d Partial results : Error reading Transputer %d type information", i, p->tpid);
	}
}

/* Keep complete routes: packing two bits per hop loses leading zero hops
 * and overflows on long paths. There is no fixed limit on switch count. */
struct c004reset {
    struct c004reset *next;
    int length;
    unsigned char *path;
};

int firstc004reset(struct c004reset **seen, struct tpstats *p, int link)
{
    struct c004reset *record, *previous;
    struct tpstats *node;
    int length = 1, i = 1;
    for (node = p; node->parent != NULL; node = node->parent) length++;
    record = Malloc(sizeof(*record) + length);
    record->length = length;
    record->path = (unsigned char *)(record + 1);
    record->path[0] = (unsigned char)link;
    for (node = p; node->parent != NULL; node = node->parent)
        record->path[i++] = (unsigned char)node->route;
    for (previous = *seen; previous; previous = previous->next) {
        if (previous->length == length && !memcmp(previous->path, record->path, length)) {
            free(record);
            return FALSE;
        }
    }
    record->next = *seen;
    *seen = record;
    return TRUE;
}

int nextcandidate(struct tpstats ** child, struct tpstats ** parent)
{
    int             success;
    unsigned char   i;
    for (*parent = root, success = FALSE;
	 (!success) && (*parent != NULL);
	 *parent = (*parent)->next)
	if (class((*parent)->tptype) != C4)
	    for (i = 0; (!success) && (i < 4); i++)
		switch ((*parent)->linkno[i])
		{
		    case T16:
		    case T32:
		    	success = TRUE;
		    	*child = create(*parent, i);
		    	break;
		    default:
		    	success = FALSE;
		    	break;
		}
    return (success);
}

/* pspy : controle de coherence d'une reponse "noeud k, lien r" recue sur
 * le lien l de cur (spec, "Relais") : k existe, son lien r n'est relie a
 * aucun autre noeud, et son dernier resultat de sonde sur r etait T32 ou
 * T16 (cur etait alors en attente), ou il est deja relie a cur par l. */
static int pa_coherent(struct tpstats *k, int r, struct tpstats *cur, int l)
{
    if (k == NULL || r < 0 || r > 3 || class(k->tptype) == C4)
        return FALSE;
    if (k->links[r] == NULL)
        return k->linkno[r] == T32 || k->linkno[r] == T16;
    return k->links[r] == cur && k->linkno[r] == l;
}

void solve(struct tpstats * current, int length, unsigned char *buffer) {
    struct tpstats *p;
    int             id;

    /*
    printf("solve: processor %d [", current->tpid);
    for (id=0; id<length; id++) {
    	printf("%d ", buffer[id]);
	}
	printf("]\n");
	*/
	
    switch (buffer[0]) {
		case qHALF:
			if (length == 2) {
				current->linkno[buffer[1]] = HALF;
			}
			break;
		case qTXXX:
			switch (length) {
				case 2:
					current->linkno[buffer[1]] = TXXX;
					break;
				case 3: /* myself booting myself */
					current->linkno[buffer[1]] = buffer[2];
					current->linkno[buffer[2]] = buffer[1];
					current->links[buffer[1]] = current;
					current->links[buffer[2]] = current;
					break;
				case 5: /* another booted transputer */
					if (!pa_mode)   /* pspy : sans /pa, comme ispy */
						id = ((int) buffer[2] << 8) + (int) buffer[1];
					if (pa_mode) {
						/* pspy : numero en non signe (session >= 128 :
						 * deborderait un int de 16 bits sous DOS) ; une
						 * autre marque = routeur d'un appel precedent ; le
						 * tpid 255 de la session = temoin */
						unsigned uid = pa_id_octets(buffer[1], buffer[2]);
						if (pa_id_session(uid) != pa_session) {
							current->linkno[buffer[4]] = PERIME;
							current->links[buffer[4]] = NULL;
							break;
						}
						id = pa_id_tpid(uid);
						if (id == PA_TEMOIN) {
							if ((int) buffer[4] == pa_temoin_lien) {
								/* le temoin s'est remis en attente (start) */
								current->linkno[buffer[4]] = T32;
								pa_temoin_repondu = TRUE;
							} else
								current->linkno[buffer[4]] = PERIME;
							current->links[buffer[4]] = NULL;
							break;
						}
					}
					for (p = root; (p != NULL) && (p->tpid != id); p = p->next);
					if (pa_mode && !pa_coherent(p, buffer[3], current, buffer[4])) {
						/* pspy : un relais (perime sonde sur son lien de
						 * boot) peut imiter un de nos noeuds. Numero inconnu :
						 * perime, remis a zero. Noeud existant mais liaison
						 * non verifiee : ni reliee ni remise a zero, car ce
						 * peut etre vraiment ce noeud (un noeud sans registre
						 * 0xC0 n'a pas pu remettre a zero son voisin perime,
						 * et son dernier resultat sur ce lien est PERIME). */
						current->linkno[buffer[4]] = p == NULL ? PERIME : NONVERIF;
						current->links[buffer[4]] = NULL;
						break;
					}
					if (p == NULL) {
						writeresults(root, LinkName, c4read, kong);
						AbortExit(PROGRAM_NAME, " (%d:%d-%d:%d) : Check link connections", current->tpid, buffer[4], id, buffer[3]);
					}
					current->links[buffer[4]] = p;
					current->linkno[buffer[4]] = buffer[3];
					p->links[buffer[3]] = current;
					p->linkno[buffer[3]] = buffer[4];
					break;
			}
			break;
		case qDISK:
			if ((current->tptype == T_212) && (buffer[1] == 2)) {
				current->tptype = M212;
				current->linkno[2] = DISK;
				break;
			} else {
				current->linkno[buffer[1]] = UNKNOWN;
				break;
			}
			/* first look says T16, T32, C4 */
		case qT32:
			current->linkno[buffer[1]] = T32;
			break;
		case qT16:
			current->linkno[buffer[1]] = T16;
			break;
		case qC4:
			current->linkno[buffer[1]] = C4;
			break;
    }
}

/* pspy : les 3 resultats de sonde du routeur de p (boucle d'origine de
 * check(), sortie en fonction pour pa_serie). */
static int readprobes(struct tpstats *p)
{
    int success = TRUE, j = 0;
    while ((j < 3) && success) {
        unsigned int length;
        unsigned char buffer[8];
        success = getiserver(TheLink, & length,
            buffer, (unsigned) sizeof(buffer));
        if (success) {
            if (buffer[0] == qHALF) /* this always precedes qC4 */
                j--;
            solve(p, length, buffer);
            if (info_on) {
                writeup(p, 0, info_on);
                printf("\n");
            }
        }
        j++;
    }
    return success;
}

/* pspy : recharge le routeur (check16 ou check32) sur p. */
static int loadrouter(struct tpstats *p)
{
    switch (bpw(p->tptype)) {
    case 2:
        return load(TheLink, p, check16_code.CodeSize, check16_code.Offset,
                    check16_code.WorkSpace, check16_code.VectorSpace,
                    check16_code.BytesPerWord, check16_code.Code);
    case 4:
        return load(TheLink, p, check32_code.CodeSize, check32_code.Offset,
                    check32_code.WorkSpace, check32_code.VectorSpace,
                    check32_code.BytesPerWord, check32_code.Code);
    }
    return FALSE;
}

/* pspy : ce qu'est devenu le lien l de p apres le reset (trace /i). */
static const char *pa_resultat(struct tpstats *p, int l, char *buf)
{
    if (p->links[l] != NULL) {
        sprintf(buf, "%d:%d", p->links[l]->tpid, p->linkno[l]);
        return buf;
    }
    switch (p->linkno[l]) {
    case T32: return "T32";
    case T16: return "T16";
    case TXXX: return "...";
    case PERIME: return "perime";
    case NONVERIF: return "non verifie";
    }
    return tptostr(p->linkno[l]);
}

/* pspy, mode /pa : chargement rate d'un noeud (relais, octets parasites).
 * Message clair, carte trouvee jusque-la, code 1 (spec, "Relais").
 * retire : p n'a pas de statistiques (type32 rate), on le sort de la
 * carte ; son parent garde T32 sur ce lien. */
static void pa_rate(struct tpstats *p, int retire)
{
    struct tpstats *q;
    if (!pa_mode)
        return;
    if (retire && p != root && p->parent != NULL) {
        for (q = root; q != NULL && q->next != p; q = q->next);
        if (q != NULL && p->next == NULL) {
            q->next = NULL;
            p->parent->links[p->route] = NULL;
            p->parent->linkno[p->route] = p->tptype;
        }
    }
    writeresults(root, LinkName, c4read, kong);
    fflush(stdout);
    fprintf(stderr, "%s : chargement rate du noeud %d, relancer pspy\n",
            PROGRAM_NAME, p->tpid);
    if (pa_journal != NULL) {
        fprintf(pa_journal, "%s : chargement rate du noeud %d, relancer pspy\n",
                PROGRAM_NAME, p->tpid);
        fflush(pa_journal);
    }
    exit(1);
}

/* pspy, mode /pa : une serie de resets sur les liens de mask (N arrete,
 * registre 0xC0 par le parent, routeur recharge, meme numero, nouvelles
 * sondes). temoin : lien du temoin demarre par pspy, ou -1. */
static void pa_serie(struct tpstats *p, unsigned mask, int temoin)
{
    int l;
    for (l = 0; l < 4; l++)
        if (mask & (1U << l))
            pa_trace("# reset Parsytec : noeud %d lien %d\n", p->tpid, l);
    if (pa_reset_links(TheLink, p, mask) != 0)
        pa_rate(p, FALSE);
    if (!loadrouter(p))
        pa_rate(p, FALSE);
    sendid(p);
    for (l = 0; l < 4; l++)
        if (mask & (1U << l)) {
            if (p->links[l] == p) {     /* moi-meme : les deux bouts */
                int b = p->linkno[l];
                if (b >= 0 && b < 4 && p->links[b] == p) {
                    p->links[b] = NULL;
                    p->linkno[b] = UNKNOWN;
                }
            }
            p->linkno[l] = UNKNOWN;
            p->links[l] = NULL;
        }
    pa_temoin_lien = temoin;
    pa_temoin_repondu = FALSE;
    if (!readprobes(p))
        pa_rate(p, FALSE);
    pa_temoin_lien = -1;
}

/* pspy, mode /pa, apres les sondes du noeud p (spec, "Ce que pspy /pa
 * ajoute", "Relais", "Lettre INMOS / Parsytec" et "Ordre revise le
 * 2026-12-18"), avant que p ne demarre un voisin :
 * 1. premiere serie : tous les liens non-boot sauf C004, lien a moitie et
 *    noeud verifie (un T32 vu avant peut venir du bout d'un relais) ;
 * 2. si elle ne prouve rien, temoin sur le premier lien qui repond T32
 *    apres elle, puis deuxieme serie sur ce seul lien ;
 * 3. lettre. */
static void pa_noeud(struct tpstats *p)
{
    int l, temoin = -1, avant[4];
    unsigned mask = 0;
    char lettre = '-', tmp[16];
    if (p->routelen == 0) {         /* jamais de reset par la racine */
        strcpy(p->info, " -");
        return;
    }
    for (l = 0; l < 4; l++) {
        avant[l] = p->links[l] == p ? TXXX : p->linkno[l];
        if (l == p->bootlink)
            continue;
        if ((p->links[l] == NULL && pa_must_reset(p->linkno[l]))
            || p->links[l] == p)    /* moi-meme : relais possible */
            mask |= 1U << l;
    }
    if (mask != 0) {
        pa_serie(p, mask, -1);
        for (l = 0; l < 4; l++) {
            int apres = p->links[l] == NULL ? p->linkno[l] : TXXX;
            if (!(mask & (1U << l))) continue;
            pa_trace("# lien %d du noeud %d : %s\n", l, p->tpid,
                     pa_resultat(p, l, tmp));
            if ((apres == T32 || apres == T16)
                && avant[l] != T32 && avant[l] != T16)
                lettre = 'p';       /* muet, perime ou relais devenu T32 */
        }
        if (lettre != 'p')
            for (l = 0; l < 4; l++)
                if ((mask & (1U << l)) && p->links[l] == NULL
                    && p->linkno[l] == PERIME)
                    lettre = 'i';   /* un perime repond encore */
    }
    if (lettre == '-') {
        for (l = 0; l < 4 && temoin < 0; l++)
            if (l != p->bootlink && p->links[l] == NULL && p->linkno[l] == T32)
                temoin = l;
        if (temoin >= 0) {
            pa_trace("# temoin : noeud %d lien %d\n", p->tpid, temoin);
            if (pa_temoin_boot(TheLink, p, temoin, pa_session) != 0)
                pa_rate(p, FALSE);
            pa_serie(p, 1U << temoin, temoin);
            pa_trace("# lien %d du noeud %d : %s\n", temoin, p->tpid,
                     pa_temoin_repondu ? "temoin" : pa_resultat(p, temoin, tmp));
            if (pa_temoin_repondu)
                lettre = 'i';       /* le temoin tourne encore */
            else if (p->links[temoin] == NULL
                     && (p->linkno[temoin] == T32 || p->linkno[temoin] == T16))
                lettre = 'p';       /* le temoin a ete remis a zero */
        }
    }
    pa_trace("# lettre noeud %d : %c\n", p->tpid, lettre);
    sprintf(p->info, " %c", lettre);
}

void check(int subsys, int c4read, int c4reset, int information, int do_reset) {
    struct c004reset *resets = NULL;
    info_on = information;      /* pspy */
    do {
        int i, success;
        struct tpstats * parent, * p;
        /* pspy : nouvelle marque a chaque exploration (/cr, /cs) */
        if (pa_mode && pa_explorations++ > 0)
            pa_session = pa_session % 255 + 1;
        if (do_reset) {
            if (information) {
                INFO((", Reset root"));
            }
            success = ResetLink(TheLink);
            if (success < 0) {
                AbortExit(PROGRAM_NAME, "reset link failed (result = %i)", success);
            }
        }

        if (subsys) {
            long delay;
            if (information) {
                INFO((", re"));
            }
            if (WriteLink(TheLink, SSRESETLO, sizeof(SSRESETLO), TIMEOUT) != sizeof(SSRESETLO)) {
                AbortExit(PROGRAM_NAME, "Failed to reset Subsystem port");
            }
            for (delay = 0; delay < 100000; delay++) {
                /* this is a delay loop */
            }
            if (information) {
                INFO(("set"));
            }
            if (WriteLink(TheLink, SSRESETHI, sizeof(SSRESETHI), TIMEOUT) != sizeof(SSRESETHI)) {
                AbortExit(PROGRAM_NAME, "Failed to reset Subsystem port");
            }
            for (delay = 0; delay < 1000000; delay++) {
                /* this is a delay loop */
            }
            if (information) {
                INFO((" subsystem"));
            }
            if (WriteLink(TheLink, SSRESETLO, sizeof(SSRESETLO), TIMEOUT) != sizeof(SSRESETLO)) {
                AbortExit(PROGRAM_NAME, "Failed to reset Subsystem port");
            }
            for (delay = 0; delay < 100000; delay++) {
                /* this is a delay loop */
            }
        }

        root = (struct tpstats * ) Malloc(sizeof(struct tpstats));
        p = root;
        parent = NULL;
        p-> tpid = 0;
        p-> procspeed = 0;
        p-> bootlink = 255;
        p-> linkspeed = 0.0f;
        for (i = 0; i < 4; i++) {
            p-> links[i] = NULL;
            p-> linkno[i] = UNKNOWN;
        }
        p-> routelen = 0;
        p-> parent = NULL;
        p-> next = NULL;
        p-> info[0] = '\0';

        if (information) {
            INFO((", CPU type\n"));
        }

        /* printf("finding type\n"); */
        p-> tptype = findtype();
        if (information) {
            writeup(p, 0, information);
            putchar('\n');
        }

        success = TRUE;
        while (success) {
            int             c4 = FALSE;

            if (information) {
                INFO(("# CPU"));
            }
            switch (p-> tptype) {
                /*{{{  case T32:*/
            case T32:
                if (!load(TheLink, p,
                        type32_code.CodeSize,
                        type32_code.Offset,
                        type32_code.WorkSpace,
                        type32_code.VectorSpace,
                        type32_code.BytesPerWord,
                        type32_code.Code)) {
                    if (information) {
                        INFO(("\n"));
                    }
                    pa_rate(p, TRUE);   /* pspy : /pa, message clair et code 1 */
                    writeresults(root, LinkName, c4read, kong);
                    AbortExit(PROGRAM_NAME, "Partial results : Failed to load TYPE32 code on Transputer %d", p-> tpid);
                }
                break;
                /*{{{  case T16:*/
            case T16:
                if (!load(TheLink, p,
                        type16_code.CodeSize,
                        type16_code.Offset,
                        type16_code.WorkSpace,
                        type16_code.VectorSpace,
                        type16_code.BytesPerWord,
                        type16_code.Code)) {
                    if (information) {
                        INFO(("\n"));
                    }
                    pa_rate(p, TRUE);   /* pspy : /pa, message clair et code 1 */
                    writeresults(root, LinkName, c4read, kong);
                    AbortExit(PROGRAM_NAME, "Partial results : Failed to load TYPE16 code on Transputer %d", p-> tpid);
                }
                break;
            }

            if (information) {
                INFO((", link"));
            }

            if (p-> routelen == 0) {
                unsigned char * buffer;
                unsigned int tmp;
                buffer = (unsigned char * ) Malloc(257);
                tmp = WriteLink(TheLink, buffer, 257, TIMEOUT);
                if (tmp != 257) {
                    /* for link speed */
                    if (information) {
                        INFO(("\n"));
                    }
                    writeresults(root, LinkName, c4read, kong);
                    AbortExit(PROGRAM_NAME, "Partial results : Only wrote %d bytes to Transputer %d boot link\n", tmp, p-> tpid);
                }
                free(buffer);
            } else {
                linkspeed(p);
            }

            if (information) {
                INFO((" speed\n"));
            }
            getstats(p);
            if (information) {
                writeup(p, 0, information);
                printf("\n");
            }
            if (information) {
                INFO(("# Loading ispy"));
            }

            if (p-> tptype != T_414) {
                /* T414A */
                int j;
                switch (bpw(p-> tptype)) {
                    /*{{{  case 2:*/
                case 2:
                    if (!load(TheLink, p,
                            check16_code.CodeSize,
                            check16_code.Offset,
                            check16_code.WorkSpace,
                            check16_code.VectorSpace,
                            check16_code.BytesPerWord,
                            check16_code.Code)) {
                        if (information) {
                            INFO(("\n"));
                        }
                        pa_rate(p, FALSE);   /* pspy : /pa, message clair et code 1 */
                        writeresults(root, LinkName, c4read, kong);
                        AbortExit(PROGRAM_NAME, "Partial results : Failed to load CHECK16 code on Transputer %d", p-> tpid);
                    }
                    break;
                    /*{{{  case 4:*/
                case 4:
                    if (!load(TheLink, p,
                            check32_code.CodeSize,
                            check32_code.Offset,
                            check32_code.WorkSpace,
                            check32_code.VectorSpace,
                            check32_code.BytesPerWord,
                            check32_code.Code)) {
                        if (information) {
                            INFO(("\n"));
                        }
                        pa_rate(p, FALSE);   /* pspy : /pa, message clair et code 1 */
                        writeresults(root, LinkName, c4read, kong);
                        AbortExit(PROGRAM_NAME, "Partial results : Failed to load CHECK32 code on Transputer %d", p-> tpid);
                    }
                    break;
                }
                sendid(p);
                if (information) {
                    INFO((", id %d, probe\n", p-> tpid));
                }

                success = readprobes(p);    /* pspy : boucle d'origine */
                if (!success) {
                    pa_rate(p, FALSE);   /* pspy : /pa, message clair et code 1 */
                    writeresults(root, LinkName, c4read, kong);
                    AbortExit(PROGRAM_NAME, "Partial results : Failed to probe links on Transputer %d", p-> tpid);
                }
                if (pa_mode)    /* pspy : reset Parsytec, lettre */
                    pa_noeud(p);
                for (j = 0; j < 4; j++) {
                    switch (p-> linkno[j]) {
                    case C4:
                        {
                            struct tpstats * q;
                            q = create(p, j);
                            c4 = TRUE;
                        }
                        break;
                    }
                }
            }
            if (c4) {
                if (information)
                    INFO(("# C004s "));
                stop(p);
                switch (bpw(p-> tptype)) {
                case 2:
                    if (!load(TheLink, p,
                        c00416_code.CodeSize,
                        c00416_code.Offset,
                        c00416_code.WorkSpace,
                        c00416_code.VectorSpace,
                        c00416_code.BytesPerWord,
                        c00416_code.Code))
                        AbortExit(PROGRAM_NAME, "Failed to load C004 helper on processor %d", p->tpid);
                    break;
                case 4:
                    if (!load(TheLink, p,
                        c00432_code.CodeSize,
                        c00432_code.Offset,
                        c00432_code.WorkSpace,
                        c00432_code.VectorSpace,
                        c00432_code.BytesPerWord,
                        c00432_code.Code))
                        AbortExit(PROGRAM_NAME, "Failed to load C004 helper on processor %d", p->tpid);
                    break;
                }
                sendid(p);
                if (c4reset) {
                    int reset;
                    unsigned char command[2];
                    int i;
                    for (i = 0, reset = FALSE;
                        (!reset) && (i < 4); i++) {
                        if (p-> linkno[i] == C4) {
                            if (firstc004reset(&resets, p, i))
                                reset = TRUE;
                        }
                    }
                    if (reset) {
                        i--; /* undo 'for' increment */
                        if (information)
                            INFO(("# Reset C004 %d\n", p-> links[i]->tpid));
                        setroute(TheLink, p, 4); /* application */
                        command[1] = (unsigned char) i;
                        command[0] = '\4';
                        if (!sendiserver(TheLink, 2, command))
                            AbortExit(PROGRAM_NAME, "C004 reset failed on processor %d", p->tpid);
                        while (root->next != NULL) {
                            for (p = root;
                                (p-> next != NULL) && (p-> next->next != NULL); p = p-> next);
                            free(p-> next);
                            p-> next = NULL;
                        }
                        free(root);
                    }
                    success = !reset;
                }
            } else
            success = TRUE;
            if (success) {
                success = nextcandidate( & p, & parent);
                if (!success) {
                    c4reset = FALSE;
                }
            }
        } /* while */
    } while (c4reset);
    while (resets != NULL) {
        struct c004reset *next = resets->next;
        free(resets);
        resets = next;
    }
}

/*
* Strategy :- For each Transputer on the reference tree, see if we can find
* a match on the real tree.
*
* First:- mark them all as not found, ref->routelen = -1.
*
* For each ref Transputer,
*
* mark all real transputers as not yet scanned, real->extra = NULL. trace a
* path from ref TP to its root - follow same path back from real root to see
* if TPs match.
*
* skip search if we encounter unfound transputers on the way. repeat while
* there is progress
*
*/
int tpcompare(int tp1, int tp2)
{
  int res;
  int ctp1 = class(tp1);
  int ctp2 = class(tp2);
  char nametp1[8];
  char nametp2[8];

  strcpy(nametp1, tptostr(tp1));
  strcpy(nametp2, tptostr(tp2));

  res = (ctp1==ctp2);

  DEBUG(("tp1 = %d, \"%s\", tp2 = %d, \"%s\", ctp1 = %d, ctp2 = %d, res = %d", 
	 tp1, nametp1, tp2, nametp2, ctp1, ctp2, res));

  return(res);
}

void getparams(int argc, char *argv[], 
				    char *LinkName, char *FileName, 
				    int *mapfile,
				    int *subsys, int *c4read, int *c4reset,
				    int *c4set, int *kong, int *do_reset,
				    int *information)
{
    char           *c;
    c = getenv("TRANSPUTER");
    if (c != NULL)
	strcpy(LinkName, c);
    else strcpy(LinkName, DEFAULTLINK);
    while (--argc > 0)
    {
	argv++;
	c = *argv;
#ifdef MSDOS
	if ((*c != '-') && (*c != '/'))
	    Usage();
#else
	if (*c != SWITCHAR)
	    Usage();
#endif
	++c;
	switch (*c)
	{
	    case '?':
	    case 'h':
	    case 'H':
		Usage();
		break;
	    case 'l':
	    case 'L':
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, "name or hex address missing after the L option");
		++argv;
		strcpy(LinkName, *argv);
		break;
	    case 'f':
	    case 'F':
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, "file name missing after the F option");
		TemplateFile = *++argv;
		break;
	    case 'p':
	    case 'P':
		/* pspy : /pa = mode Parsytec, /p seul = modele sur stdin */
		if ((c[1] == 'a' || c[1] == 'A') && c[2] == '\0')
		    pa_mode = TRUE;
		else if (c[1] == '\0')
		    TemplateStdin = TRUE;
		else
		    Usage();
		break;
	    case 'd':
	    case 'D':
		/* pspy : /d fichier.dsc */
		if (c[1] != '\0')
		    Usage();
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, "fichier .dsc manquant apres l'option D");
		DscFile = *++argv;
		break;
	    case 'u':
	    case 'U':
		/* pspy : /u n, entree utilisateur du .dsc */
		if (c[1] != '\0')
		    Usage();
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, "numero manquant apres l'option U");
		DscUser = atoi(*++argv);
		if (DscUser < 1 || DscUser > 8)
		    AbortExit(PROGRAM_NAME, "option U : entree utilisateur de 1 a 8");
		break;
	    case 'e':
	    case 'E':
		if (c[1] != '\0')
		    Usage();
		DscExact = TRUE;
		break;
	    case 'j':
	    case 'J':
		/* pspy : /j fichier, journal de trace */
		if (c[1] != '\0')
		    Usage();
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, "nom de fichier manquant apres l'option J");
		JournalFile = *++argv;
		break;
	    case 't':
	    case 'T':
		/* pspy : /t noeud adresse taille */
		if (c[1] != '\0')
		    Usage();
		if (argc < 4)
		    AbortExit(PROGRAM_NAME, "option T : noeud, adresse et taille attendus");
		{
		    char err[120], *fin;
		    long n = strtol(argv[1], &fin, 10);
		    if (*fin != '\0' || fin == argv[1] || n < 0 || n > 32767)
			AbortExit(PROGRAM_NAME, "option T : numero de noeud invalide");
		    if (pt_args(argv[2], argv[3], &PlageA, &PlageT, err) != 0)
			AbortExit(PROGRAM_NAME, "option T : %s", err);
		    PlageNoeud = (int) n;
		}
		argv += 3;
		argc -= 3;
		break;
	    case 'x':
	    case 'X':
		*kong = FALSE;
		break;
	    case 'i':
	    case 'I':
		*information = TRUE;
		break;
	    case 'n':
	    case 'N':
		*do_reset = FALSE;
		break;
	    case 'r':
	    case 'R':
		*subsys = TRUE;
		break;
	    case 'm':
	    case 'M':
		if (argc-- == 1)
		    AbortExit(PROGRAM_NAME, 
		     "file name missing after the M option");
		++argv;
		strcpy(FileName, *argv);
		*mapfile = TRUE;
		break;
	    case 'c':
	    case 'C':
		c++;
		switch (*c)
		{
		    case 'r':
		    case 'R':
			*c4reset = TRUE;
			break;
		    case '4':
			*c4read = 1;
			break;
		    case 'L':
		    case 'l':
			*c4read = 2;
			break;
		    case 'S':
		    case 's':
			*c4set = TRUE;
			break;
		    default:
			Usage();
			break;
		}
		break;          
	    default:
		Usage();
		break;
	}
    }
}
/*}}}  */
/* Select an input template without relying on Unix stream internals. */
static FILE *template_input(void)
{
    FILE *input;
    if (TemplateFile != NULL) {
        input = fopen(TemplateFile, "r");
        if (input == NULL)
            AbortExit(PROGRAM_NAME, "cannot open network template %s", TemplateFile);
        return input;
    }
    if (TemplateStdin)
        return stdin;
#ifndef RISCOS
    if (!isatty(fileno(stdin)))
        return stdin;
#endif
    return NULL;
}

/*{{{  sort */
struct tpstats *sort(struct tpstats * root)
{
    struct tpstats **p;
    int             sorted;
    sorted = FALSE;
    while (!sorted)
    {
	sorted = TRUE;
	for (p = (&root); ((*p) != NULL) && ((*p)->next != NULL); p = (&((*p)->next)))
	    if ((*p)->tpid > (*p)->next->tpid)
	    {
		struct tpstats *temp;
		temp = *p;
		*p = temp->next;
		temp->next = temp->next->next;
		(*p)->next = temp;
		sorted = FALSE;
	    }
    }
    return (root);
}
/*}}}  */
/*{{{  follow */
struct tpstats *follow(struct tpstats * p, struct tpstats * q, int fromroot)
{
    DEBUG(("starting follow()"));

    if ((!fromroot) && (p->routelen == (-1)))   /* not located yet */
	return (p);
    if (!fromroot && class(p->tptype) == C4)
	return (NULL);
    if (p->extra != NULL)
	return (NULL);          /* been here already */
    if (p->parent == NULL)
	return (q);
    else
    {
	int             i, lno, unfound = FALSE;
	struct tpstats *r = NULL;
	if (class(p->tptype) == C4)
	{
	    for (lno = 0; (lno < 4) && p->parent->links[lno] != p; lno++);
	    if (lno > 3)
		AbortExit(PROGRAM_NAME, "Internal error in follow");
	    p->extra = p;       /* mark this one as searched */
	    r = follow(p->parent, q, FALSE);
	    p->extra = NULL;    /* done with this tree search */
	    r = r->links[lno];  /* back-tracing */
	} else
	    for (i = 0; (i < 4) && (r == NULL); i++)
		if ((fromroot) || (i == (int) p->bootlink))
		{
		    struct tpstats *temp = p->links[i];
		    lno = p->linkno[i];
		    if (temp != NULL)
		    {
			p->extra = p;   /* mark this one as searched */
			r = follow(temp, q, FALSE);
			p->extra = NULL;        /* done with this tree search */
			if (r == temp)
			{
			    unfound = TRUE;
			    r = NULL;   /* encountered unfound transputer */
			} else
			{
			    if ((r == NULL) ||  /* cant find it */
				(r->links[lno] == NULL) ||      /* bad connection */
				((int) r->linkno[lno] != i) ||  /* ditto */
			     (!tpcompare(r->links[lno]->tptype, p->tptype)))
				r = NULL;       /* keep searching */
			    if (r != NULL)
			    {
				p->bootlink = (char) i;
				r = r->links[lno];
			    }
			}
		    }
		}
	if ((r == NULL) && unfound)
	    return (p);
	else
	    return (r);
    }
}
/*}}}  */
/*}}}  */

int             compare(struct tpstats * root, struct tpstats * reference)
{
    int             progress = TRUE;
    int             same = 0, i, refmax, max = 0;
    struct tpstats *p, *q;

    DEBUG(("starting same()"));

    for (p = reference; p != NULL; p = p->next)
    {
	if (p->tpid > max)
	    max = p->tpid;
	p->routelen = (-1);     /* mark them as not found */
    }
    refmax = max;
    for (p = root; p != NULL; p = p->next)
    {
	p->extra = NULL;        /* not allocated yet */
	for (i = 0; (p->info[i + 1]) && (p->info[i] != ']'); i++);
	strcpy(p->info, &p->info[i + 1]);
    }
    for (p = root; p != NULL; p = p->next)
	p->tpid = ++max;        /* renumber them out of the way */

    /* no match if the root tp is different in root & reference */
    progress = tpcompare(root->tptype, reference->tptype);

    while (progress)
    {
	progress = 0;
	for (p = reference; p != NULL; p = p->next)
	    if (p->routelen)
	    {
		q = follow(p, root, TRUE);
		if ((q != NULL) && (q != p) && (q->extra == NULL))
		{
		    q->tpid = p->tpid;
		    p->routelen = 0;    /* found */
		    q->extra = q;       /* allocated */
		    if (class(p->tptype) == C4)
			memcpy(((struct c4stats *) q)->config,
			       ((struct c4stats *) p)->config, 32);
		    progress++;
		}
	    }
    }
    for (p = reference; p != NULL; p = p->next)
	if (p->routelen == -1)
	{
	    struct tpstats *r;
	    r = (struct tpstats *) Malloc(sizeof(struct tpstats));
	    r->next = root->next;
	    root->next = r;     /* stuff it in somewhere, it'll be sorted */
	    r->tpid = p->tpid;
	    r->routelen = -1;   /* route length from host */
	    r->tptype = p->tptype;      /* Transputer type */
	    r->procspeed = p->procspeed;        /* processor speed */
	    r->route = 0;       /* incremental route here */
	    r->bootlink = p->bootlink;
	    r->linkspeed = 0.0f;/* Mbytes/sec down boot link set to zero to
				 * mark it as not present */
	    for (i = 0; i < 4; i++)
	    {
		r->links[i] = p->links[i];      /* pointers to other
						 * Transputers */
		r->linkno[i] = p->linkno[i];    /* link numbers, or
						 * non-transputer type */
	    }
	    r->parent = NULL;
	    strcpy(r->info, " MISSING ");
	    r->extra = NULL;
	    same = -1;
	}
    for (p = reference; p != NULL; p = p->next)
    {
	q = find(root, p->tpid);
	if ((q != NULL) && (q->routelen != -1) && (class(p->tptype) != C4))
	    /* a match */
	{
	    q->info[0] = ' ';
	    q->info[1] = '\0';
	    for (i = 0; i < 4; i++)
	    {
		if ((p->links[i] != NULL) && (q->links[i] == NULL))
		{
		    sprintf(&(q->info[strlen(q->info)]), "%d-", i);
		    same = -1;
		}
		if ((p->links[i] == NULL) && (q->links[i] == NULL))
		    sprintf(&(q->info[strlen(q->info)]), "  ");
		if ((p->links[i] == NULL) && (q->links[i] != NULL))
		{
		    sprintf(&(q->info[strlen(q->info)]), "%d+", i);
		    if (!same)
			same = 1;
		}
		if ((p->links[i] != NULL) && (q->links[i] != NULL))
		{
		    if ((p->links[i]->tpid != q->links[i]->tpid) ||
			(p->linkno[i] != q->linkno[i]))
		    {
			sprintf(&(q->info[strlen(q->info)]), "%d?", i);
			same = -1;
		    } else
			sprintf(&(q->info[strlen(q->info)]), "  ");
		}
	    }
	}
    }
    max = refmax;
    for (p = root; p != NULL; p = p->next)
	if (p->tpid > refmax)
	{                       /* an extra transputer */
	    p->tpid = ++max;    /* renumber it */
	    strcpy(p->info, " -EXTRA- \0");
	}

    DEBUG(("ending same()"));
	
    return (same);
}
/*}}}  */
/*{{{  setC004 */
void            setC004(struct c4stats * p)
{
    unsigned char   command[100];
    int             i, length;
    for (i = 0, length = 0; i < C004_PORTS; i++)
    {
	int input = p->config[i];
	if (input == C004_EMPTY)
	    continue;
	if ((input < 0) || (input >= C004_PORTS))
	    AbortExit(PROGRAM_NAME, "C004 %d output %d has invalid input %d",
		      p->tpid, i, input);
	command[length++] = '\0';
	command[length++] = (unsigned char) input;
	command[length++] = (unsigned char) i;
    }
    /* Validate the entire map before changing the switch. */
    {
        unsigned char reset[2];
        reset[0] = 4;
        reset[1] = (unsigned char) p->route;
        setroute(TheLink, p->parent, 4);    /* application */
        if (!sendiserver(TheLink, 2, reset))
            AbortExit(PROGRAM_NAME, "C004 %d failed to reset", p->tpid);
    }
    /* The C004 requires configuration-complete after the connection sequence. */
    command[length++] = 3;
    tpboot(TheLink, (struct tpstats *) p);  /* raw mode */
    if (!sendiserver(TheLink, length, command))
        AbortExit(PROGRAM_NAME, "C004 %d failed to accept configuration", p->tpid);
}
/*}}}  */
/* Verify all observable selections after programming and rediscovery. */
int verifyC004(struct c4stats *actual, struct c4stats *wanted)
{
    int port, ok = TRUE;
    if (wanted == NULL) return FALSE;
    for (port = 0; port < C004_PORTS; port++) {
        /* C004A does not reveal whether an output is disconnected. */
        if (wanted->config[port] == C004_EMPTY && actual->tptype == C4) continue;
        if (actual->config[port] != wanted->config[port]) {
            fprintf(stderr, "C004 %d output %d: requested %d, read back %d\n",
                    actual->tpid, port, wanted->config[port], actual->config[port]);
            ok = FALSE;
        }
    }
    return ok;
}

/* pspy : compare() remplace p->info ; en mode /pa on remet la lettre
 * de fin de ligne apres la comparaison (noeuds trouves seulement). */
struct pa_lettre { struct tpstats *p; char c; };

static int pa_compare(struct tpstats *root, struct tpstats *reference)
{
    struct tpstats *p;
    struct pa_lettre *t = NULL;
    int n = 0, k, same;
    if (pa_mode) {
        for (p = root; p != NULL; p = p->next) n++;
        t = (struct pa_lettre *) Malloc((int) sizeof(*t) * (n + 1));
        for (n = 0, p = root; p != NULL; p = p->next)
            if (class(p->tptype) != C4 && p->info[0] == ' ' && p->info[1]
                && p->info[2] == '\0') {
                t[n].p = p;
                t[n].c = p->info[1];
                n++;
            }
    }
    same = compare(root, reference);
    if (pa_mode) {
        for (k = 0; k < n; k++) {
            size_t len = strlen(t[k].p->info);
            if (len + 3 < LINESIZE) {
                t[k].p->info[len] = ' ';
                t[k].p->info[len + 1] = t[k].c;
                t[k].p->info[len + 2] = '\0';
            }
        }
        free(t);
    }
    return same;
}

/* pspy : /t, apres l'exploration. 0 bon, 1 mots faux, 2 impossible ou
 * pas de reponse (lignes "# memoire" sur la sortie standard). */
static int plage_lance(void)
{
    struct tpstats *p = find(root, PlageNoeud);
    if (p == NULL || p->routelen < 0) {
        printf("# memoire : noeud %d absent de la carte\n", PlageNoeud);
        return 2;
    }
    if (class(p->tptype) == C4 || bpw(p->tptype) != 4) {
        printf("# memoire : noeud %d : pas un transputer 32 bits\n", PlageNoeud);
        return 2;
    }
    if (p->routelen == 0) {
        printf("# memoire : noeud %d : racine (B004), /t impossible\n", PlageNoeud);
        return 2;
    }
    return pt_teste(TheLink, p, PlageA, PlageT, pa_journal);
}

/*{{{  main */
int main(int argc, char *argv[]) {
    struct tpstats *reference = NULL;
    char            Pipe[128];
    char            Banner[128];
    int             transputers = 0;
    int             same = 0, subsys = FALSE, information = FALSE;
    int             c4reset = FALSE, c4set = FALSE, mapfile = FALSE;
    int do_reset = TRUE;
    int DscOk = FALSE, dsc_rc = 0;      /* pspy : /d */
    int plage_rc = 0;                   /* pspy : /t */

    FileName[0] = '\0';
    LinkName[0] = '\0';
    getparams(argc, argv, LinkName, FileName, &mapfile,
	      &subsys, &c4read, &c4reset, &c4set,
	      &kong, &do_reset, &information);

    if (c4set && !do_reset)
        AbortExit(PROGRAM_NAME, "-cs requires rediscovery; it cannot be combined with -n");
    if (TemplateFile != NULL && TemplateStdin)
        AbortExit(PROGRAM_NAME, "use either -f or -p for the network template");
    if (JournalFile != NULL) {  /* pspy : /j, avant toute exploration */
        pa_journal = fopen(JournalFile, "w");
        if (pa_journal == NULL) {
            fprintf(stderr, "%s : journal %s impossible a ouvrir\n",
                    PROGRAM_NAME, JournalFile);
            return 1;
        }
    }
    info_on = information;
    if (pa_mode) {      /* pspy : marque de session */
        pa_session = pa_session_new();
        pa_trace("# session Parsytec : %d\n", pa_session);
    }
    if (DscFile != NULL)        /* pspy : plan de /d, avant l'exploration */
        DscOk = dsc_charge();
    if (kong) {
        FILE *input = template_input();
        if (input != NULL) {
            if (information) {
                INFO(("# Reading input template\n"));
            }
            transputers = lex(input, &reference, Pipe, LinkName, Banner);
            if (ferror(input))
                AbortExit(PROGRAM_NAME, "error reading network template");
            if (input != stdin)
                fclose(input);
        } else {
            kong = FALSE;
            c4set = FALSE;
        }
    } else {
        c4set = FALSE;
    }

    /*  try to open link  */
    TheLink = OpenLink(LinkName);
    
    if (TheLink < 0) {
		switch (TheLink){
			case ER_LINK_BAD:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Transputer no longer available");
			case ER_LINK_CANT:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - No response from transputer");
			case ER_LINK_SOFT:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Comms software failure");
			case ER_LINK_NODATA:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Empty data packet received");
			case ER_LINK_NOSYNC:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Link syncronisation lost");
			case ER_LINK_BUSY:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Link Hardware already in use");
			case ER_NO_LINK:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - No link interface hardware");
			case ER_LINK_SYNTAX:
				AbortExit(PROGRAM_NAME, "cannot access root transputer - Bad link specifier");
			default:
				AbortExit(PROGRAM_NAME, "cannot access root transputer (result = %d)", TheLink);
		};
	}

    /*{{{  map network */
    if (information) {
		INFO(("# Test"));
    }
    check(subsys, c4read, c4reset, information, do_reset);
    
    if (kong) {
		/*{{{  try to match network to template */
		if (information) {
			INFO(("Matching network to template\n"));
			/*
			writeresults(root, LinkName, c4read, kong);
			writeresults(reference, LinkName, c4read, kong);
			*/
		}
		same = pa_compare(root, reference);   /* pspy : lettre /pa */
		if (!transputers) {
			AbortExit(PROGRAM_NAME, "No Transputers found");
		}
		root = sort(root);
	}
    
    if (c4set || c4read) {
		/*{{{  do C004 stuff */
		struct tpstats *p;
		struct c4stats *q;
		if (c4set) {
			if (information) {
				INFO(("Setting C004s "));
			}
			for (q = (struct c4stats *) root; q != NULL; q = (struct c4stats *) q->next) {
				if ((class(q->tptype) == C4) && (q->extra != NULL)) {
					if (information) {
						INFO(("%d ", q->tpid));
					}
					setC004(q);
				}
			}
			if (information) {
				INFO(("\n"));
			}

			/*
			 * Discard the discovered tree once, after every C004 has
			 * been programmed. check() rebuilds it below.
			 */
			while (root != NULL) {
				p = root;
				root = root->next;
				free(p);
			}

			if (information) {
				INFO(("Re-testing network after C004s set\n"));
			}

			if (do_reset) {
				check(subsys, c4read, FALSE, information, do_reset);
			} else {
				AbortExit(PROGRAM_NAME, "Unable to reset network due to N option");
			}

			if (information) {
				INFO(("Matching network to template\n"));
			}
			same = pa_compare(root, reference);   /* pspy : lettre /pa */

			if (!transputers) {
				AbortExit(PROGRAM_NAME, "No Transputers found");
			}
			root = sort(root);
		}

		/* Read back every C004 for /c4 and /cl, with or without /cs. */
		if (information) {
			INFO(("Reading C004 settings\n"));
		}
		for (q = (struct c4stats *) root; q != NULL; q = (struct c4stats *) q->next) {
			if (class(q->tptype) == C4) {
				readC004(q);
                if (c4set && q->extra != NULL &&
                    !verifyC004(q, (struct c4stats *)find(reference, q->tpid)))
                    same = -1;
			}
		}
	}
    
	if (!c4read && c4set) {
		c4read = 1;
	}
    writeresults(root, LinkName, c4read, kong);
    if (PlageNoeud >= 0) {      /* pspy : /t, le lien est encore ouvert */
        fflush(stdout);
        plage_rc = plage_lance();
        fflush(stdout);
    }
    CloseLink(TheLink);
    if (DscFile != NULL) {      /* pspy : rapport "# dsc" en fin de sortie */
        if (DscOk)
            dsc_rc = dsccmp(root, &DscNet, DscEdges, DscUser, stdout);
        else {
            printf("# dsc : %s\n", DscErr);
            dsc_rc = -1;
        }
        fflush(stdout);
        if (dsc_rc != 0)
            return 1;
    }
    if (plage_rc != 0)          /* pspy : /t */
        return 1;
    
    /*{{{  display result info and return() */
    switch (same) {
		case -1:
			if (information) {
				INFO(("Input Template will not load onto network\n"));
			}
			return (-1);
		case 0:
			if (information && kong) {
				INFO(("Network is identical to input template\n"));
			}
			return (0);
		case 1:
			if (information) {
				INFO(("Network is a superset of input template\n"));
			}
			return (0);
	}
    return (0);
}
