/*
 * gem.h - GEM for native programs: the AES and the VDI
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * Names and arguments are those of gemlib, so that a source can be used for both.  What is different:
 *   - an object tree and all that it points to must be in the machine's memory: rsrc_load() and
 *     rsrc_gaddr() give such ones.  Its fields are read and written with ob_get() and ob_set()
 *   - addresses in a message are two words as ever: nv_ptr(), sprint64.h
 */
#ifndef NV_GEM_H
#define NV_GEM_H

#include "sprint64.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { short g_x, g_y, g_w, g_h; } GRECT;
typedef struct { short x, y, b, k; } EVNTDATA;
typedef struct { uint8_t raw[24]; } OBJECT;     /* as it is in the machine */
typedef struct
{
	void *fd_addr;                          /* NULL: the screen */
	short fd_w, fd_h, fd_wdwidth, fd_stand, fd_nplanes, fd_r1, fd_r2, fd_r3;
} MFDB;

/* ---- AES ---- */
extern short aes_global[15];
#define gl_apid aes_global[2]

enum { MU_KEYBD = 1, MU_BUTTON = 2, MU_M1 = 4, MU_M2 = 8, MU_MESAG = 16, MU_TIMER = 32 };
enum { MN_SELECTED = 10, WM_REDRAW = 20, WM_TOPPED, WM_CLOSED, WM_FULLED, WM_ARROWED, WM_HSLID, WM_VSLID, WM_SIZED,
       WM_MOVED, WM_NEWTOP, WM_UNTOPPED, WM_ONTOP, WM_BOTTOMED = 33, WM_ICONIFY, WM_UNICONIFY, WM_ALLICONIFY,
       AC_OPEN = 40, AC_CLOSE, AP_TERM = 50 };
enum { NAME = 1, CLOSER = 2, FULLER = 4, MOVER = 8, INFO = 16, SIZER = 32, UPARROW = 64, DNARROW = 128, VSLIDE = 256,
       LFARROW = 512, RTARROW = 1024, HSLIDE = 2048, SMALLER = 0x4000 };
enum { WF_KIND = 1, WF_NAME, WF_INFO, WF_WORKXYWH, WF_CURRXYWH, WF_PREVXYWH, WF_FULLXYWH, WF_HSLIDE, WF_VSLIDE, WF_TOP,
       WF_FIRSTXYWH, WF_NEXTXYWH, WF_RESVD, WF_NEWDESK, WF_HSLSIZE, WF_VSLSIZE, WF_SCREEN, WF_BOTTOM = 25, WF_ICONIFY,
       WF_UNICONIFY };
enum { WC_BORDER, WC_WORK };
enum { END_UPDATE, BEG_UPDATE, END_MCTRL, BEG_MCTRL };
enum { ARROW, TEXT_CRSR, BUSYBEE, POINT_HAND, FLAT_HAND, THIN_CROSS, THICK_CROSS, OUTLN_CROSS, USER_DEF = 255,
       M_OFF = 256, M_ON = 257 };
enum { FMD_START, FMD_GROW, FMD_SHRINK, FMD_FINISH };
enum { R_TREE, R_OBJECT, R_TEDINFO, R_ICONBLK, R_BITBLK, R_STRING };
enum { K_RSHIFT = 1, K_LSHIFT = 2, K_CTRL = 4, K_ALT = 8 };
#define ROOT 0
#define MAX_DEPTH 8
#define NIL (-1)

/* a field of an object: OB_SPEC is a long, and an address for most of them */
enum { OB_NEXT = 0, OB_HEAD = 2, OB_TAIL = 4, OB_TYPE = 6, OB_FLAGS = 8, OB_STATE = 10, OB_SPEC = 12, OB_X = 16, OB_Y = 18,
       OB_W = 20, OB_H = 22 };
int32_t ob_get(const OBJECT *tree, int object, int field);
void ob_set(OBJECT *tree, int object, int field, int32_t v);

short appl_init(void);
short appl_exit(void);
short appl_write(short id, short n, const void *msg);   /* words */
short appl_find(const char *name);
short appl_getinfo(short type, short *a, short *b, short *c, short *d);
short evnt_keybd(void);
short evnt_button(short clicks, short mask, short state, short *x, short *y, short *b, short *k);
short evnt_mesag(short msg[8]);
short evnt_timer(unsigned long ms);
short evnt_multi(short type, short clicks, short mask, short state,
                 short m1, short m1x, short m1y, short m1w, short m1h,
                 short m2, short m2x, short m2y, short m2w, short m2h,
                 short msg[8], unsigned long ms,
                 short *x, short *y, short *button, short *keys, short *key, short *times);
short menu_bar(OBJECT *tree, short show);
short menu_icheck(OBJECT *tree, short item, short check);
short menu_ienable(OBJECT *tree, short item, short enable);
short menu_tnormal(OBJECT *tree, short title, short normal);
short menu_register(short id, const char *name);
short objc_draw(OBJECT *tree, short start, short depth, short x, short y, short w, short h);
short objc_find(OBJECT *tree, short start, short depth, short x, short y);
short objc_offset(OBJECT *tree, short object, short *x, short *y);
short objc_change(OBJECT *tree, short object, short zero, short x, short y, short w, short h, short state, short redraw);
short form_do(OBJECT *tree, short edit);
short form_dial(short flag, short x, short y, short w, short h, short bx, short by, short bw, short bh);
short form_alert(short button, const char *text);
short form_center(OBJECT *tree, short *x, short *y, short *w, short *h);
short graf_handle(short *cw, short *ch, short *bw, short *bh);
short graf_mouse(short number, const void *form);
short graf_mkstate(short *x, short *y, short *b, short *k);
short graf_dragbox(short w, short h, short x, short y, short bx, short by, short bw, short bh, short *ex, short *ey);
short graf_rubbox(short x, short y, short minw, short minh, short *w, short *h);
short fsel_exinput(char *path, char *file, short *button, const char *title);  /* both of them 256 bytes or more */
short wind_create(short kind, short x, short y, short w, short h);
short wind_open(short w, short x, short y, short width, short height);
short wind_close(short w);
short wind_delete(short w);
short wind_get(short w, short what, short *a, short *b, short *c, short *d);
short wind_set(short w, short what, short a, short b, short c, short d);
short wind_set_str(short w, short what, const char *s);
short wind_get_grect(short w, short what, GRECT *r);
short wind_set_grect(short w, short what, const GRECT *r);
short wind_find(short x, short y);
short wind_update(short what);
short wind_calc(short type, short kind, short x, short y, short w, short h, short *ox, short *oy, short *ow, short *oh);
short rsrc_load(const char *name);
short rsrc_free(void);
short rsrc_gaddr(short type, short index, void *address);       /* a pointer to a pointer */
short shel_write(short doex, short gem, short cr, const char *name, const char *tail);
short scrp_read(char *path);                    /* 256 bytes */
short rc_intersect(const GRECT *a, GRECT *b);

/* ---- VDI ---- */
enum { MD_REPLACE = 1, MD_TRANS, MD_XOR, MD_ERASE };
enum { FIS_HOLLOW, FIS_SOLID, FIS_PATTERN, FIS_HATCH, FIS_USER };
enum { S_ONLY = 3, S_XOR_D = 6, S_OR_D = 7, ALL_WHITE = 0, ALL_BLACK = 15 };
enum { G_WHITE, G_BLACK, G_RED, G_GREEN, G_BLUE, G_CYAN, G_YELLOW, G_MAGENTA, G_LWHITE, G_LBLACK, G_LRED, G_LGREEN,
       G_LBLUE, G_LCYAN, G_LYELLOW, G_LMAGENTA };

void v_opnvwk(short in[11], short *handle, short out[57]);
void v_clsvwk(short h);
void vq_extnd(short h, short flag, short out[57]);
void vs_clip(short h, short on, const short xy[4]);
short vswr_mode(short h, short mode);
void vs_color(short h, short index, const short rgb[3]);
short vq_color(short h, short index, short flag, short rgb[3]);
void v_pline(short h, short n, const short *xy);
void v_fillarea(short h, short n, const short *xy);
void v_bar(short h, const short xy[4]);
void vr_recfl(short h, const short xy[4]);
void v_circle(short h, short x, short y, short r);
void v_ellipse(short h, short x, short y, short rx, short ry);
void v_gtext(short h, short x, short y, const char *s);
void vsl_type(short h, short type);
void vsl_width(short h, short w);
void vsl_color(short h, short c);
void vsf_interior(short h, short i);
void vsf_style(short h, short s);
void vsf_color(short h, short c);
void vsf_perimeter(short h, short on);
void vst_color(short h, short c);
void vst_effects(short h, short e);
short vst_font(short h, short id);
short vst_load_fonts(short h, short zero);
void vst_unload_fonts(short h, short zero);
void vst_height(short h, short height, short *cw, short *ch, short *bw, short *bh);
short vst_point(short h, short points, short *cw, short *ch, short *bw, short *bh);
void vst_alignment(short h, short hor, short ver, short *ohor, short *over);
void vqt_extent(short h, const char *s, short xy[8]);
void v_hide_c(short h);
void v_show_c(short h, short reset);
void vr_trnfm(short h, const MFDB *from, const MFDB *to);       /* both in the machine's memory */
/* a source that is not in the machine's memory is copied there first; a target must be there, or be the screen */
void vro_cpyfm(short h, short mode, const short xy[8], const MFDB *from, const MFDB *to);
void vrt_cpyfm(short h, short mode, const short xy[8], const MFDB *from, const MFDB *to, const short colour[2]);

#ifdef __cplusplus
}
#endif
#endif
