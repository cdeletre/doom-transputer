/*
 * g300mire.c -- mire de test pour la carte Parsytec GDS-II (INMOS G300)
 *
 * Copyright (c) 2026 cdeletre and contributors. Licence MIT (voir LICENSE).
 *
 * Programme le G300 en 640x480, 8 bits/pixel, adressage lineaire, puis
 * dessine une mire (bordure, coins, barres de couleur, rampes, grille,
 * cercle, motifs de 1 pixel, texte). Mesure ensuite la frequence de VSYNC
 * en lisant le registre Ident (bit 8), ce qui valide le timing sans moniteur.
 *
 * C89 strict. Aucune fonction Helios : stdio, stdlib, string, time.
 *
 * Sources des adresses et des sequences : manuel "GDS-II Graphic Display
 * Subsystem V1.1 (G300 B02)", Parsytec 1990 :
 *   ch. 3.3 / 9.7  carte memoire (G300 a 0x00400000, VRAM a 0x80200000)
 *   ch. 3.4        registres (Boot Location, Control, Mask, Top of Screen)
 *   ch. 3.2.2      adressage lineaire (MemInit + TransferDelay = 512)
 *   ch. 6          calcul d'un timing video (unites des registres)
 *   ch. 7.6        ordre d'initialisation
 *   ch. 9.2        tables de timings (EIZO 8060 / 9070)
 * et le pilote X de Perihelion newg300.c (ordre des ecritures, format CLUT).
 *
 * Compilation PC (G300 simule, image dumpee en PPM) :
 *   cc -std=c89 -pedantic -DG300_SIM -o g300mire_sim g300mire.c
 * Compilation Helios :
 *   c -o g300mire g300mire.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Carte memoire GDS-II (manuel ch. 3.3, adresses octet "hardware")    */
/* ------------------------------------------------------------------ */

#define GDS_IDENT_ADDR   0x00000000UL  /* lecture : bit0=0, bit8=VSYNC   */
#define GDS_RESET_ADDR   0x000000C0UL  /* ecriture : bits0-3 link reset, */
                                       /*            bit4 reset G300     */
#define G300_BASE_ADDR   0x00400000UL  /* registre n a BASE + 4*n        */
#define VRAM_BASE_ADDR   0x80200000UL  /* 2 Mo, juste apres la DRAM      */
#define VRAM_SIZE        0x00200000UL

/* Index des registres G300 (mots de 32 bits a partir de G300_BASE) */
#define R_CLUT           0x000  /* 256 entrees, 24 bits : R 0-7, G 8-15, B 16-23 */
#define R_HALF_SYNC      0x121
#define R_BACK_PORCH     0x122
#define R_DISPLAY        0x123
#define R_SHORT_DISPLAY  0x124
#define R_BROAD_PULSE    0x125
#define R_V_SYNC         0x126
#define R_V_BLANK        0x127
#define R_V_DISPLAY      0x128
#define R_LINE_TIME      0x129
#define R_LINE_START     0x12a
#define R_MEM_INIT       0x12b
#define R_TRANSFER_DELAY 0x12c
#define R_MASK           0x140
#define R_CONTROL        0x160
#define R_TOP_OF_SCREEN  0x180
#define R_BOOT_LOCATION  0x1a0

/* Bits du registre de controle (manuel ch. 3.4.2) */
#define CTL_VTG_ENABLE   0x00000001UL  /* bit 0 : VTG en marche            */
#define CTL_SEP_SYNC     0x00000010UL  /* bit 4 : HSYNC et VSYNC separes   */
#define CTL_NO_SYNC_RGB  0x00000020UL  /* bit 5 : pas de sync sur le vert  */
#define CTL_8BPP_B       0x00060000UL  /* bits 17-18 = 11 : 8 bpp (G300B)  */

/* Bit 5 de Boot Location : PLL active (G300B seulement, ch. 3.4.1) */
#define BOOT_PLL_ON      0x20UL

/* Geometrie de la mire */
#define W      640
#define H      480
#define PITCH  640   /* adressage lineaire : lignes contigues */

/* ------------------------------------------------------------------ */
/* Profils de timing                                                   */
/* ------------------------------------------------------------------ */
/*
 * Unites G300 (manuel ch. 6) :
 *   horizontal en mots de 4 pixels : line_time, display, back_porch ;
 *   half_sync = largeur HSYNC / 2, en mots ;
 *   vertical en demi-lignes : v_sync, v_blank, v_display = 2 * lignes.
 *   Blanking vertical total = 3 * v_sync + v_blank (pre-egalisation,
 *   VSYNC, post-egalisation, puis v_blank).
 */
typedef struct {
    const char *name;
    const char *desc;
    int pll;          /* horloge pixel = pll * 5 MHz ; 0 = horloge ext.  */
    int ext_mhz;      /* horloge externe (pll == 0), sinon 0             */
    int line_time;
    int half_sync;
    int back_porch;
    int v_sync;
    int v_blank;
    int transfer_delay;
} Profile;

static const Profile profiles[] = {
    /* VESA 640x480@60 approche avec 25 MHz (5 x 5 MHz) au lieu de 25,175.
     * 800 px/ligne -> 31,25 kHz ; 525 lignes -> 59,5 Hz. HSYNC 96 px,
     * back porch 48 px, front porch 16 px. Le manuel previent qu'en
     * dessous de 32 MHz les 4 premiers pixels peuvent manquer (ch. 3.4.1)
     * : la bordure gauche de la mire le montrera. */
    { "vesa", "VESA 640x480 60 Hz, 25 MHz (31,25 kHz)",
      5, 0, 200, 12, 12, 4, 78, 11 },
    /* Meme frequence ligne (31,25 kHz, 59,5 Hz) mais horloge 35 MHz,
     * au-dessus de la limite de 32 MHz. Image moins large (640 px dans
     * 1120 px/ligne) : agrandir avec le reglage H-size du moniteur. */
    { "vga35", "640x480 60 Hz, 35 MHz, frequences VGA (31,25 kHz)",
      7, 0, 280, 17, 49, 4, 78, 12 },
    /* Manuel ch. 9.2.1 : EIZO FlexScan 8060 mode 1, 30 MHz, 35,7 kHz,
     * 68,5 Hz. Moniteur multisync requis. */
    { "eizo30", "EIZO 8060 (manuel 9.2.1), 30 MHz, 35,7 kHz, 68,5 Hz",
      6, 0, 210, 12, 24, 6, 64, 12 },
    /* Manuel ch. 9.2.3 : EIZO FlexScan 9070 mode 1, 35 MHz, 41,2 kHz,
     * 80 Hz. */
    { "eizo35", "EIZO 9070 (manuel 9.2.3), 35 MHz, 41,2 kHz, 80 Hz",
      7, 0, 212, 12, 18, 8, 50, 10 },
    /* Manuel ch. 9.2.2 : horloge externe 32 MHz (cavalier J5 sur "ext
     * clk", J10 ferme), Boot Location = 0. 36,4 kHz, 70 Hz. */
    { "ext32", "EIZO 8060 (manuel 9.2.2), horloge ext. 32 MHz, 70 Hz",
      0, 32, 220, 12, 34, 6, 64, 11 }
};
#define NPROFILES ((int)(sizeof(profiles) / sizeof(profiles[0])))

/* Valeurs effectivement ecrites (calculees depuis le profil) */
typedef struct {
    unsigned long boot;
    unsigned long control;
    unsigned long half_sync, back_porch, display, short_display;
    unsigned long broad_pulse, v_sync, v_blank, v_display;
    unsigned long line_time, line_start, mem_init, transfer_delay;
    unsigned long top_of_screen;
} G300Regs;

/* ------------------------------------------------------------------ */
/* Acces materiel (reel ou simule)                                     */
/* ------------------------------------------------------------------ */

#ifdef G300_SIM

static unsigned long sim_reg[0x200];
static unsigned char sim_wset[0x200];
static unsigned char *sim_vram;
static int sim_boot_writes;
static unsigned long sim_reset_last;
static int sim_reset_writes;
static FILE *sim_log;
static double sim_vfreq;      /* frequence VSYNC simulee */
static clock_t sim_t0;

static void g300_wr(int idx, unsigned long v)
{
    if (idx == R_BOOT_LOCATION) {
        sim_boot_writes++;
        if (sim_boot_writes > 1 && sim_wset[idx]) {
            /* Boot Location ne se programme qu'une fois (ch. 3.4.1) */
            if (sim_log) fprintf(sim_log, "BOOT ignored %lx\n", v);
            return;
        }
    }
    if (idx >= R_HALF_SYNC && idx <= R_TRANSFER_DELAY &&
        (sim_reg[R_CONTROL] & CTL_VTG_ENABLE)) {
        fprintf(stderr, "SIM: ecriture datapath %x avec VTG en marche\n",
                (unsigned)idx);
        exit(3);
    }
    if (idx != R_BOOT_LOCATION && !sim_wset[R_BOOT_LOCATION]) {
        fprintf(stderr, "SIM: registre %x ecrit avant Boot Location\n",
                (unsigned)idx);
        exit(3);
    }
    sim_reg[idx] = v;
    sim_wset[idx] = 1;
    if (sim_log && (idx < R_CLUT + 256) == 0)
        fprintf(sim_log, "W %03x %08lx\n", (unsigned)idx, v);
}

static unsigned long g300_rd(int idx)
{
    return sim_reg[idx];
}

static unsigned long gds_ident(void)
{
    /* bit 8 actif pendant ~5 % de chaque trame si le VTG tourne */
    double t, ph;
    if (!(sim_reg[R_CONTROL] & CTL_VTG_ENABLE) || sim_vfreq <= 0.0)
        return 0;
    t = (double)(clock() - sim_t0) / CLOCKS_PER_SEC;
    ph = t * sim_vfreq;
    ph -= (double)(long)ph;
    return ph < 0.05 ? 0x100UL : 0;
}

static void gds_reset_write(unsigned long v)
{
    sim_reset_last = v;
    sim_reset_writes++;
    if (v & 0x10UL) {                 /* reset G300 : tout s'efface */
        memset(sim_reg, 0, sizeof(sim_reg));
        memset(sim_wset, 0, sizeof(sim_wset));
        sim_boot_writes = 0;
    }
}

static unsigned char *vram_ptr(void)
{
    if (!sim_vram) {
        sim_vram = (unsigned char *)malloc(VRAM_SIZE);
        if (!sim_vram) { fprintf(stderr, "SIM: malloc VRAM\n"); exit(3); }
        memset(sim_vram, 0xA5, VRAM_SIZE);   /* contenu "aleatoire" */
    }
    return sim_vram;
}

#else  /* materiel reel */

#define G300 ((volatile unsigned long *)G300_BASE_ADDR)

static void g300_wr(int idx, unsigned long v) { G300[idx] = v; }
static unsigned long g300_rd(int idx) { return G300[idx]; }

static unsigned long gds_ident(void)
{
    return *(volatile unsigned long *)GDS_IDENT_ADDR;
}

static void gds_reset_write(unsigned long v)
{
    *(volatile unsigned long *)GDS_RESET_ADDR = v;
}

static unsigned char *vram_ptr(void)
{
    return (unsigned char *)VRAM_BASE_ADDR;
}

#endif

/* ------------------------------------------------------------------ */
/* Temps                                                               */
/* ------------------------------------------------------------------ */
/*
 * Sur transputer : timer materiel (ldtimer), 1 us en haute priorite,
 * 64 us en basse priorite (cas normal d'un programme Helios). clock()
 * n'est pas utilise : sous Helios il compte le temps CPU au centieme.
 * Sur PC (simulation) : clock().
 */
#ifndef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC CLK_TCK   /* Helios : seulement CLK_TCK (100) */
#endif

#if defined(__TRAN) && !defined(G300_SIM)
#include <asm.h>
static unsigned long now_ticks(void)
{
    return (unsigned long)(unsigned int)ldtimer_();
}
static unsigned long ticks_per_sec(void)
{
    return ldpri_() ? 15625UL : 1000000UL;   /* 1 = basse priorite */
}
#else
static unsigned long now_ticks(void)
{
    return (unsigned long)clock();
}
static unsigned long ticks_per_sec(void)
{
    return (unsigned long)CLOCKS_PER_SEC;
}
#endif

/* ticks ecoules depuis t0, modulo 2^32 (le timer transputer reboucle) */
static unsigned long elapsed(unsigned long t0)
{
    return (now_ticks() - t0) & 0xffffffffUL;
}

static unsigned long ms_to_ticks(long ms)
{
    unsigned long t = (unsigned long)ms * (ticks_per_sec() / 1000UL);
    if (ticks_per_sec() < 1000UL)
        t = ((unsigned long)ms * ticks_per_sec() + 999UL) / 1000UL;
    return t ? t : 1;
}

static void wait_ms(long ms)
{
    unsigned long t0 = now_ticks(), dt = ms_to_ticks(ms);
    while (elapsed(t0) < dt)
        ;
}

/* ------------------------------------------------------------------ */
/* Calcul et verification du timing                                    */
/* ------------------------------------------------------------------ */

static double pixel_mhz(const Profile *p)
{
    return p->pll ? 5.0 * p->pll : (double)p->ext_mhz;
}

static int build_regs(const Profile *p, int g300a, int sync_on_green,
                      int row_mode, G300Regs *r)
{
    int err = 0;
    long fp;

    memset(r, 0, sizeof(*r));
    r->boot = (unsigned long)p->pll;
    if (p->pll && !g300a)
        r->boot |= BOOT_PLL_ON;

    r->control = CTL_VTG_ENABLE | CTL_SEP_SYNC;
    if (!sync_on_green)
        r->control |= CTL_NO_SYNC_RGB;
    if (!g300a)
        r->control |= CTL_8BPP_B;   /* bits 16-23 a zero sur un G300A */

    r->line_time      = (unsigned long)p->line_time;
    r->half_sync      = (unsigned long)p->half_sync;
    r->back_porch     = (unsigned long)p->back_porch;
    r->display        = W / 4;
    r->short_display  = r->display - r->line_time / 2;
    r->broad_pulse    = r->short_display + 2 * r->half_sync + r->back_porch;
    r->v_sync         = (unsigned long)p->v_sync;
    r->v_blank        = (unsigned long)p->v_blank;
    r->v_display      = 2 * H;
    r->line_start     = 0;
    r->transfer_delay = (unsigned long)p->transfer_delay;
    /* lineaire : un transfert tous les 2048 pixels (512 mots), quelle
     * que soit la ligne ; ligne : un transfert par ligne d'ecran. */
    r->mem_init = (row_mode ? r->display : 512UL) - r->transfer_delay;
    r->top_of_screen = 0;

    /* Contraintes du manuel (ch. 6, p. 71) */
    if (p->line_time & 1) {
        fprintf(stderr, "line_time doit etre pair\n"); err++;
    }
    if (p->v_blank & 1) {
        fprintf(stderr, "v_blank doit etre pair\n"); err++;
    }
    if ((long)r->display - (long)r->line_time / 2 <= (long)r->transfer_delay) {
        fprintf(stderr, "ShortDisplay <= TransferDelay\n"); err++;
    }
    if (r->back_porch <= r->transfer_delay) {
        fprintf(stderr, "BackPorch <= TransferDelay\n"); err++;
    }
    if (2 * r->half_sync + r->back_porch + r->display <= r->line_time / 2) {
        fprintf(stderr, "2*HalfSync + BackPorch + Display <= LineTime/2\n");
        err++;
    }
    fp = (long)r->line_time - (long)r->display
       - 2L * (long)r->half_sync - (long)r->back_porch;
    if (fp < 1) {
        fprintf(stderr, "front porch horizontal negatif ou nul (%ld)\n", fp);
        err++;
    }
    if (p->pll < 0 || p->pll > 31) {
        fprintf(stderr, "pll hors 0..31\n"); err++;
    }
    if (pixel_mhz(p) > 110.0) {
        fprintf(stderr, "horloge pixel > 110 MHz\n"); err++;
    }
    return err;
}

static void print_timing(const Profile *p, const G300Regs *r)
{
    double pclk = pixel_mhz(p) * 1e6;
    double hfreq = pclk / (4.0 * (double)r->line_time);
    double lines = (double)(r->v_display + r->v_blank + 3 * r->v_sync) / 2.0;
    double vfreq = hfreq / lines;
    long fp = (long)r->line_time - (long)r->display
            - 2L * (long)r->half_sync - (long)r->back_porch;

    printf("Profil %s : %s\n", p->name, p->desc);
    printf("  horloge pixel %.1f MHz (%s), ligne %lu px, %.2f kHz, "
           "%.1f lignes, %.2f Hz\n",
           pclk / 1e6, p->pll ? "PLL 5 MHz" : "externe",
           4 * r->line_time, hfreq / 1e3, lines, vfreq);
    printf("  HSYNC %lu px (%.2f us), back porch %lu px, front porch %ld px\n",
           8 * r->half_sync, 8.0 * r->half_sync / pclk * 1e6,
           4 * r->back_porch, 4 * fp);
    printf("  VSYNC %.1f lignes, blanking vertical %.1f lignes\n",
           r->v_sync / 2.0, (3 * r->v_sync + r->v_blank) / 2.0);
    if (pclk < 32e6)
        printf("  attention : < 32 MHz, les 4 premiers pixels peuvent "
               "manquer (manuel 3.4.1)\n");
}

static void print_regs(const G300Regs *r)
{
    printf("  BootLocation %02lx  Control %08lx  Mask 00 -> ff  TopOfScreen %lx\n",
           r->boot, r->control, r->top_of_screen);
    printf("  HalfSync %lu BackPorch %lu Display %lu ShortDisplay %lu "
           "BroadPulse %lu\n",
           r->half_sync, r->back_porch, r->display, r->short_display,
           r->broad_pulse);
    printf("  VSync %lu VBlank %lu VDisplay %lu LineTime %lu LineStart %lu "
           "MemInit %lu TransferDelay %lu\n",
           r->v_sync, r->v_blank, r->v_display, r->line_time, r->line_start,
           r->mem_init, r->transfer_delay);
}

/* ------------------------------------------------------------------ */
/* Palette                                                             */
/* ------------------------------------------------------------------ */

enum {
    C_BLACK, C_WHITE, C_RED, C_GREEN, C_BLUE, C_CYAN, C_MAGENTA, C_YELLOW,
    C_GREY, C_DGREY, C_BG, C_ORANGE
};
#define RAMP_N     60
#define RAMP_GREY  16
#define RAMP_RED   (RAMP_GREY + RAMP_N)
#define RAMP_GREEN (RAMP_RED + RAMP_N)
#define RAMP_BLUE  (RAMP_GREEN + RAMP_N)   /* 196..255 */

static unsigned long clut[256];

static unsigned long rgb(int r, int g, int b)
{
    return ((unsigned long)r & 0xff) | (((unsigned long)g & 0xff) << 8) |
           (((unsigned long)b & 0xff) << 16);
}

static void build_clut(void)
{
    int i, v;
    for (i = 0; i < 256; i++)
        clut[i] = rgb(255, 0, 255);   /* index inutilise : magenta vif */
    clut[C_BLACK]   = rgb(0, 0, 0);
    clut[C_WHITE]   = rgb(255, 255, 255);
    clut[C_RED]     = rgb(255, 0, 0);
    clut[C_GREEN]   = rgb(0, 255, 0);
    clut[C_BLUE]    = rgb(0, 0, 255);
    clut[C_CYAN]    = rgb(0, 255, 255);
    clut[C_MAGENTA] = rgb(255, 0, 255);
    clut[C_YELLOW]  = rgb(255, 255, 0);
    clut[C_GREY]    = rgb(128, 128, 128);
    clut[C_DGREY]   = rgb(64, 64, 64);
    clut[C_BG]      = rgb(0, 0, 72);
    clut[C_ORANGE]  = rgb(255, 128, 0);
    for (i = 0; i < RAMP_N; i++) {
        v = i * 255 / (RAMP_N - 1);
        clut[RAMP_GREY + i]  = rgb(v, v, v);
        clut[RAMP_RED + i]   = rgb(v, 0, 0);
        clut[RAMP_GREEN + i] = rgb(0, v, 0);
        clut[RAMP_BLUE + i]  = rgb(0, 0, v);
    }
}

static void load_clut(int invert)
{
    int i;
    for (i = 0; i < 256; i++)
        g300_wr(R_CLUT + i, invert ? (~clut[i] & 0xffffffUL) : clut[i]);
}

/* ------------------------------------------------------------------ */
/* Dessin                                                              */
/* ------------------------------------------------------------------ */

static unsigned char *fb;   /* debut de l'image courante en VRAM */

static void pset(int x, int y, int c)
{
    if (x >= 0 && x < W && y >= 0 && y < H)
        fb[(long)y * PITCH + x] = (unsigned char)c;
}

static void fill(int x0, int y0, int w, int h, int c)
{
    int y;
    if (x0 < 0) { w += x0; x0 = 0; }
    if (y0 < 0) { h += y0; y0 = 0; }
    if (x0 + w > W) w = W - x0;
    if (y0 + h > H) h = H - y0;
    if (w <= 0 || h <= 0) return;
    for (y = y0; y < y0 + h; y++)
        memset(fb + (long)y * PITCH + x0, c, (size_t)w);
}

static void hline(int x0, int x1, int y, int c) { fill(x0, y, x1 - x0 + 1, 1, c); }
static void vline(int x, int y0, int y1, int c) { fill(x, y0, 1, y1 - y0 + 1, c); }

static void circle(int cx, int cy, int r, int c)
{
    /* Bresenham, 8 octants */
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        pset(cx + x, cy + y, c); pset(cx - x, cy + y, c);
        pset(cx + x, cy - y, c); pset(cx - x, cy - y, c);
        pset(cx + y, cy + x, c); pset(cx - y, cy + x, c);
        pset(cx + y, cy - x, c); pset(cx - y, cy - x, c);
        y++;
        if (e < 0) e += 2 * y + 1;
        else { x--; e += 2 * (y - x) + 1; }
    }
}

/* Police 5x7, colonnes, bit 0 en haut. Caracteres ' ' a 'Z'. */
static const unsigned char font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */ {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */   {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */   {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */   {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */   {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */   {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */   {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */   {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */   {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */   {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */   {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */   {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */   {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */   {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */   {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */   {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */   {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */   {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */   {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */   {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */   {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */   {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */   {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */   {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */   {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */   {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */   {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */   {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */   {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}  /* Z */
};

static int text(int x, int y, int scale, int c, const char *s)
{
    int col, row, ch;
    for (; *s; s++) {
        ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (ch < ' ' || ch > 'Z') ch = '?';
        ch -= ' ';
        for (col = 0; col < 5; col++)
            for (row = 0; row < 7; row++)
                if (font5x7[ch][col] & (1 << row))
                    fill(x + col * scale, y + row * scale, scale, scale, c);
        x += 6 * scale;
    }
    return x;
}

/*
 * Plan de la mire (640 x 480) :
 *   y   0..479 fond bleu nuit, bordure blanche de 1 pixel sur les 4 bords
 *   coins : carres 16x16 rouge (HG), vert (HD), bleu (BG), jaune (BD)
 *   y  16..79  8 barres de couleur de 76 px (blanc..noir)
 *   y  88..103 rampe de gris (60 niveaux)
 *   y 104..111 rampe rouge, 112..119 verte, 120..127 bleue
 *   y 136..375 grille de 40 px, cercle de rayon 110 et croix au centre
 *   y 384..447 motifs de resolution : 1 px, 2 px, damier, lignes 1 px
 *   y 451..476 texte : profil et registres
 *   y 130..133 ordre des octets : rouge, vert, bleu, blanc par mot
 *              (pixel 4n dans l'octet 0 du mot de 32 bits)
 */
static void draw_mire(const Profile *p, const G300Regs *r, int page)
{
    static const int bars[8] = {
        C_WHITE, C_YELLOW, C_CYAN, C_GREEN, C_MAGENTA, C_RED, C_BLUE, C_BLACK
    };
    char buf[96];
    int i, x, y;

    fill(0, 0, W, H, C_BG);

    /* barres de couleur */
    for (i = 0; i < 8; i++)
        fill(16 + i * 76, 16, 76, 64, bars[i]);

    /* rampes */
    for (x = 16; x < W - 16; x++) {
        i = (x - 16) * RAMP_N / (W - 32);
        vline(x, 88, 103, RAMP_GREY + i);
        vline(x, 104, 111, RAMP_RED + i);
        vline(x, 112, 119, RAMP_GREEN + i);
        vline(x, 120, 127, RAMP_BLUE + i);
    }

    /* grille, croix, cercle */
    for (x = 0; x < W; x += 40)
        vline(x, 136, 375, C_DGREY);
    vline(W - 1, 136, 375, C_DGREY);
    for (y = 136; y <= 376; y += 40)
        hline(0, W - 1, y, C_DGREY);
    hline(W / 2 - 30, W / 2 + 30, 256, C_WHITE);
    vline(W / 2, 226, 286, C_WHITE);
    circle(W / 2, 256, 110, C_YELLOW);
    circle(W / 2, 256, 111, C_YELLOW);

    /* motifs de resolution */
    for (x = 16; x < 160; x++)           /* barres verticales de 1 px */
        vline(x, 384, 447, (x & 1) ? C_WHITE : C_BLACK);
    for (x = 176; x < 320; x++)          /* barres verticales de 2 px */
        vline(x, 384, 447, (x & 2) ? C_WHITE : C_BLACK);
    for (y = 384; y < 448; y++)          /* damier 1 px */
        for (x = 336; x < 480; x++)
            pset(x, y, ((x ^ y) & 1) ? C_WHITE : C_BLACK);
    for (y = 384; y < 448; y++)          /* lignes horizontales de 1 px */
        hline(496, 623, y, (y & 1) ? C_WHITE : C_BLACK);

    /* texte */
    sprintf(buf, "G300 MIRE %dX%d %s PAGE %d", W, H, p->name, page);
    for (i = 0; buf[i]; i++)
        if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] -= 'a' - 'A';
    text(24, 451, 2, C_WHITE, buf);
    sprintf(buf, "BOOT %02lX CTRL %08lX LT %lu HS %lu BP %lu VS %lu VB %lu TD %lu",
            r->boot, r->control, r->line_time, r->half_sync, r->back_porch,
            r->v_sync, r->v_blank, r->transfer_delay);
    text(24, 469, 1, C_ORANGE, buf);

    /* coins (apres le reste pour rester visibles) */
    fill(1, 1, 16, 16, C_RED);
    fill(W - 17, 1, 16, 16, C_GREEN);
    fill(1, H - 17, 16, 16, C_BLUE);
    fill(W - 17, H - 17, 16, 16, C_YELLOW);

    /* bordure de 1 pixel, par-dessus tout */
    hline(0, W - 1, 0, C_WHITE);
    hline(0, W - 1, H - 1, C_WHITE);
    vline(0, 0, H - 1, C_WHITE);
    vline(W - 1, 0, H - 1, C_WHITE);

    /* test d'ordre des octets : y 130..133, x 16..111, groupes de 4
     * pixels alignes sur un mot : rouge, vert, bleu, blanc. Si l'ordre
     * des octets etait inverse on verrait blanc, bleu, vert, rouge. */
    for (y = 130; y < 134; y++)
        for (x = 16; x < 112; x++)
            pset(x, y, (x & 3) == 0 ? C_RED : (x & 3) == 1 ? C_GREEN :
                       (x & 3) == 2 ? C_BLUE : C_WHITE);
}

/* ------------------------------------------------------------------ */
/* Programmation du G300 (manuel ch. 7.6, ordre de newg300.c)          */
/* ------------------------------------------------------------------ */

static void g300_init(const G300Regs *r, int do_reset)
{
    if (do_reset) {
        /* bit 4 du registre de reset : reset du G300 (ch. 3.3). Les bits
         * 0-3 (reset des liens) restent a 0. */
        gds_reset_write(0x10UL);
        wait_ms(10);
        gds_reset_write(0x00UL);
        wait_ms(10);
    }
    /* 1. horloge pixel. Ne se programme qu'une fois apres reset. */
    g300_wr(R_BOOT_LOCATION, r->boot);
    wait_ms(50);   /* verrouillage de la PLL */

    /* 2. controle, VTG arrete */
    g300_wr(R_CONTROL, r->control & ~CTL_VTG_ENABLE);

    /* 3. registres "datapath" */
    g300_wr(R_TOP_OF_SCREEN, r->top_of_screen);
    g300_wr(R_LINE_TIME, r->line_time);
    g300_wr(R_HALF_SYNC, r->half_sync);
    g300_wr(R_BACK_PORCH, r->back_porch);
    g300_wr(R_DISPLAY, r->display);
    g300_wr(R_SHORT_DISPLAY, r->short_display);
    g300_wr(R_BROAD_PULSE, r->broad_pulse);
    g300_wr(R_V_SYNC, r->v_sync);
    g300_wr(R_V_BLANK, r->v_blank);
    g300_wr(R_V_DISPLAY, r->v_display);
    g300_wr(R_LINE_START, r->line_start);
    g300_wr(R_MEM_INIT, r->mem_init);
    g300_wr(R_TRANSFER_DELAY, r->transfer_delay);

    /* 4. ecran noir pendant la synchronisation du moniteur */
    g300_wr(R_MASK, 0x00);
}

static void g300_start(const G300Regs *r)
{
    g300_wr(R_CONTROL, r->control);   /* bit 0 : VTG en marche */
    wait_ms(500);
    g300_wr(R_MASK, 0xff);
}

/* Attend le debut du prochain VSYNC (front montant du bit 8 de Ident).
 * Renvoie 0 si rien en timeout_ms. */
static int wait_vsync(long timeout_ms)
{
    unsigned long t0 = now_ticks(), dt = ms_to_ticks(timeout_ms);
    unsigned long prev = gds_ident() & 0x100UL, cur;
    for (;;) {
        cur = gds_ident() & 0x100UL;
        if (cur && !prev)
            return 1;
        prev = cur;
        if (elapsed(t0) > dt)
            return 0;
    }
}

/* Frequence des fronts de VSYNC mesuree sur environ ms millisecondes. */
static double measure_vsync(long ms)
{
    unsigned long t0, dt, t;
    long n = 0;
    if (!wait_vsync(1000))
        return 0.0;
    t0 = now_ticks();
    dt = ms_to_ticks(ms);
    for (;;) {
        if (!wait_vsync(1000))
            return 0.0;
        t = elapsed(t0);
        n++;
        if (t >= dt)
            return (double)n * (double)ticks_per_sec() / (double)t;
    }
}

/* ------------------------------------------------------------------ */
/* Simulation : dump PPM de ce que le G300 afficherait                 */
/* ------------------------------------------------------------------ */

#ifdef G300_SIM
static int sim_dump_ppm(const char *path, const G300Regs *r)
{
    FILE *f = fopen(path, "wb");
    unsigned long tos = g300_rd(R_TOP_OF_SCREEN);
    unsigned long mask = g300_rd(R_MASK);
    unsigned long start, off, c;
    unsigned char *v = vram_ptr();
    int x, y;

    if (!f) { perror(path); return 1; }
    /* lineaire : TopOfScreen = ligne VRAM << 2, ligne VRAM = 2048 octets */
    start = (tos >> 2) * 2048UL;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            off = (start + (unsigned long)y * (4 * r->display) + x) % VRAM_SIZE;
            c = g300_rd(R_CLUT + (v[off] & mask));
            putc((int)(c & 0xff), f);
            putc((int)((c >> 8) & 0xff), f);
            putc((int)((c >> 16) & 0xff), f);
        }
    fclose(f);
    return 0;
}
#endif

/* ------------------------------------------------------------------ */
/* Programme principal                                                 */
/* ------------------------------------------------------------------ */

static void usage(void)
{
    int i;
    printf("usage : g300mire [options] [profil]\n");
    printf("  -l          liste les profils et leurs registres, sans rien ecrire\n");
    printf("  -a          G300 revision A (bits 16-23 et bit PLL a zero)\n");
    printf("  -g          sync composite sur le vert en plus de HSYNC/VSYNC\n");
    printf("  -r          reset du G300 avant (si Boot Location deja ecrit)\n");
    printf("  -R          adressage par lignes (pas 2048) au lieu de lineaire\n");
    printf("  -d n        double buffering : alterne 2 pages n fois (1/s)\n");
    printf("  -c n        clignote la palette n fois (CLUT pendant le VBLANK)\n");
    printf("  -f          force meme si le programme tourne en VRAM\n");
    printf("profils :\n");
    for (i = 0; i < NPROFILES; i++)
        printf("  %-8s %s%s\n", profiles[i].name, profiles[i].desc,
               i == 0 ? " (defaut)" : "");
}

int main(int argc, char **argv)
{
    const Profile *p = &profiles[0];
    G300Regs r;
    int g300a = 0, sog = 0, do_reset = 0, row_mode = 0, force = 0;
    int list = 0, flips = 0, blinks = 0;
    int i, ok;
    double vf;
    unsigned char *vram;
    unsigned long page2_row, local_addr;
    char *heap;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-a")) g300a = 1;
        else if (!strcmp(argv[i], "-g")) sog = 1;
        else if (!strcmp(argv[i], "-r")) do_reset = 1;
        else if (!strcmp(argv[i], "-R")) row_mode = 1;
        else if (!strcmp(argv[i], "-f")) force = 1;
        else if (!strcmp(argv[i], "-l")) list = 1;
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) flips = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) blinks = atoi(argv[++i]);
        else if (argv[i][0] == '-') { usage(); return 1; }
        else {
            int k;
            for (k = 0; k < NPROFILES; k++)
                if (!strcmp(argv[i], profiles[k].name)) break;
            if (k == NPROFILES) { usage(); return 1; }
            p = &profiles[k];
        }
    }
    if (row_mode && flips) {
        fprintf(stderr, "-d n'est prevu qu'en adressage lineaire\n");
        return 1;
    }

    if (list) {
        for (i = 0; i < NPROFILES; i++) {
            ok = build_regs(&profiles[i], g300a, sog, row_mode, &r) == 0;
            print_timing(&profiles[i], &r);
            print_regs(&r);
            printf("  contraintes du manuel : %s\n\n", ok ? "OK" : "ECHEC");
        }
        return 0;
    }

    if (build_regs(p, g300a, sog, row_mode, &r)) {
        fprintf(stderr, "profil %s invalide\n", p->name);
        return 1;
    }
    print_timing(p, &r);
    print_regs(&r);

    /* Garde-fou : si Helios a place ce programme (code, pile ou tas) en
     * VRAM, la mire l'ecraserait. Il faut alors limiter la memoire du
     * noeud a 2 Mo (voir README). */
    heap = (char *)malloc(16);
    local_addr = (unsigned long)&i;
    if (!force &&
        (((unsigned long)heap >= VRAM_BASE_ADDR &&
          (unsigned long)heap < VRAM_BASE_ADDR + VRAM_SIZE) ||
         (local_addr >= VRAM_BASE_ADDR &&
          local_addr < VRAM_BASE_ADDR + VRAM_SIZE))) {
#ifndef G300_SIM
        fprintf(stderr, "pile (%08lx) ou tas (%08lx) en VRAM : abandon "
                "(-f pour forcer)\n", local_addr, (unsigned long)heap);
        return 2;
#endif
    }
    free(heap);

#ifdef G300_SIM
    sim_log = fopen("g300_regs.log", "w");
    sim_t0 = clock();
    sim_vfreq = pixel_mhz(p) * 1e6 / (4.0 * r.line_time)
              / ((r.v_display + r.v_blank + 3 * r.v_sync) / 2.0);
#endif

    vram = vram_ptr();
    build_clut();
    g300_init(&r, do_reset);
    load_clut(0);

    fb = vram;
    if (row_mode) {
        /* pas de 2048 octets : on dessine ligne par ligne via un tampon */
        static unsigned char line[W * H];
        unsigned char *save = fb;
        fb = line;
        draw_mire(p, &r, 1);
        for (i = 0; i < H; i++)
            memcpy(save + (long)i * 2048L, line + (long)i * W, W);
        fb = save;
    } else {
        draw_mire(p, &r, 1);
    }

    g300_start(&r);
    printf("VTG demarre, masque a ff.\n");

    vf = measure_vsync(2000);
    if (vf > 0.0)
        printf("VSYNC mesure : %.2f Hz (registre Ident, bit 8)\n", vf);
    else
        printf("VSYNC non detecte sur Ident bit 8 en 1 s : VTG arrete, "
               "ou bit non cable comme prevu.\n");

    if (flips > 0) {
        /* page 2 juste apres la page 1, alignee sur une ligne VRAM de
         * 2048 octets. TopOfScreen = ligne << 2 (manuel eq. 3.4a / 3.9). */
        page2_row = ((unsigned long)W * H + 2047UL) / 2048UL;
        fb = vram + page2_row * 2048UL;
        draw_mire(p, &r, 2);
        /* page 2 : barres inversees pour la reconnaitre de loin */
        for (i = 0; i < 8; i++)
            fill(16 + i * 76, 16, 76, 64, i == 0 ? C_BLACK : C_WHITE);
        fill(W / 2 - 60, 196, 120, 120, C_RED);
        printf("Double buffering : page 2 a la ligne VRAM %lu, "
               "TopOfScreen %lu\n", page2_row, page2_row << 2);
        for (i = 0; i < flips; i++) {
            unsigned long tos = (i & 1) ? 0UL : (page2_row << 2);
            wait_vsync(100);
            g300_wr(R_TOP_OF_SCREEN, tos);
            printf("  TopOfScreen = %lu (page %d)\n", tos, (i & 1) ? 1 : 2);
#ifdef G300_SIM
            {
                char name[32];
                sprintf(name, "mire_flip%d.ppm", i);
                sim_dump_ppm(name, &r);
            }
#endif
            wait_ms(1000);
        }
        wait_vsync(100);
        g300_wr(R_TOP_OF_SCREEN, 0UL);
    }

    for (i = 0; i < blinks; i++) {
        /* changement de palette pendant le VBLANK (manuel ch. 7.8) */
        wait_vsync(100);
        load_clut(!(i & 1));
        wait_ms(500);
    }
    if (blinks) {
        wait_vsync(100);
        load_clut(0);
    }

#ifdef G300_SIM
    if (sim_log) fclose(sim_log);
    if (row_mode) {
        /* reconstitue l'image depuis le pas 2048 pour le dump */
        unsigned char *v = vram_ptr();
        static unsigned char tmp[W * H];
        for (i = 0; i < H; i++)
            memcpy(tmp + (long)i * W, v + (long)i * 2048L, W);
        memcpy(v, tmp, sizeof(tmp));
    }
    ok = sim_dump_ppm("mire.ppm", &r);
    printf("SIM : image ecrite dans mire.ppm, registres dans g300_regs.log\n");
    return ok;
#else
    printf("Termine. Le G300 continue d'afficher la mire.\n");
    return 0;
#endif
}
