#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
#include "proto.h"
#include "mio.h"
#include "sim.h"
#include "atari.h"
#include "lang.h"
#include "ui.h"
#include "app.h"

Mio M;
int online;
int demo;
Cfg cfg = { 0, 0, 1, 1 };

static Sim *sim;
static MioLink link_midi = { midi_send, midi_recv, NULL };

enum { TAB_PORTS, TAB_ROUTING, TAB_FILTERS, NTABS };

enum {
	A_NONE, A_ABOUT, A_CONNECT, A_DEMO, A_BACKUP, A_RESTORE, A_QUIT, A_INFO,
	A_PRESETS, A_SAVE, A_REVERT, A_NETWORK, A_USBHOST, A_USBDEV, A_RESET, A_REBOOT,
	A_FACTORY, A_BOOTLOADER, A_SHUTDOWN, A_PORTS, A_ROUTING, A_FILTERS, A_RELOAD,
	A_INACTIVE, A_ACTIVITY, A_LIVE, A_ENGLISH, A_GERMAN, A_COUNT
};

typedef struct {
	short str;
	short act;
	const char *key;
} MItem;

#define SEP { -1, A_NONE, "" }
#define END { 0, -1, NULL }

static const MItem mi_file[] = {
	{ MI_CONNECT, A_CONNECT, "^K" }, { MI_DEMO, A_DEMO, "" }, SEP,
	{ MI_BACKUP, A_BACKUP, "^B" }, { MI_RESTORE, A_RESTORE, "" }, SEP,
	{ MI_QUIT, A_QUIT, "^Q" }, END
};
static const MItem mi_dev[] = {
	{ MI_INFO, A_INFO, "^I" }, { MI_PRESETS, A_PRESETS, "^P" }, { MI_SAVE, A_SAVE, "^S" },
	{ MI_REVERT, A_REVERT, "" }, SEP,
	{ MI_NETWORK, A_NETWORK, "^N" }, { MI_USBHOST, A_USBHOST, "^U" },
	{ MI_USBDEV, A_USBDEV, "" }, SEP,
	{ MI_RESET, A_RESET, "" }, { MI_REBOOT, A_REBOOT, "" }, { MI_FACTORY, A_FACTORY, "" },
	{ MI_BOOTLOADER, A_BOOTLOADER, "" }, { MI_SHUTDOWN, A_SHUTDOWN, "" }, END
};
static const MItem mi_view[] = {
	{ MI_PORTS, A_PORTS, "^1" }, { MI_ROUTING, A_ROUTING, "^2" },
	{ MI_FILTERS, A_FILTERS, "^3" }, SEP, { MI_RELOAD, A_RELOAD, "^R" }, END
};
static const MItem mi_opt[] = {
	{ MI_INACTIVE, A_INACTIVE, "" }, { MI_ACTIVITY, A_ACTIVITY, "" },
	{ MI_LIVE, A_LIVE, "" }, SEP, { MI_ENGLISH, A_ENGLISH, "" },
	{ MI_GERMAN, A_GERMAN, "" }, END
};

static Dlg *mdlg;
static short *menu_act;
static short menu_obj[A_COUNT];

static short win = -1;
static short wx, wy, ww, wh;
static char wtitle[80], winfo[200];
static int tab;
static int vpos[NTABS], hpos;
static int quit;

typedef struct {
	short port;
	short type;
} Row;
static Row rows[MAXPORTS + 8];
static int nrows;
static int sel_port;

static short srcs[MAXPORTS], dsts[MAXPORTS];
static int nsrc, ndst;
static int hv_row = -1, hv_col = -1;
static int rt_swap;

#define FLTEXT 100

typedef struct {
	short port;
	char out;
	char remap;
	char text[FLTEXT];
} FLine;
static FLine *fl;
static int nfl, capfl;

static int bg_port, bg_ch = 1, bg_wait;
static GRECT clipr;
static long last_mon;

#define TABH (hchar + 8)
#define HDRH (hchar + 4)
#define RLW (19 * swchar + 6)
#define RHH (3 * shchar + 8)
#define CELL (shchar + 3)

static const short col[] = { 0, 3, 14, 35, 39, 43, 51, 59 };

static void font_small(void)
{
	short a, b, c, d;

	vst_height(vh, 6, &a, &b, &c, &d);
}

static void font_normal(void)
{
	short a, b, c, d;

	vst_height(vh, hchar >= 16 ? 13 : 6, &a, &b, &c, &d);
}

static void fill(int x, int y, int w, int h, int color)
{
	short p[4];

	if (w <= 0 || h <= 0)
		return;
	vsf_interior(vh, FIS_SOLID);
	vsf_color(vh, color);
	p[0] = (short)x;
	p[1] = (short)y;
	p[2] = (short)(x + w - 1);
	p[3] = (short)(y + h - 1);
	vr_recfl(vh, p);
}

static void dither(int x, int y, int w, int h, int style)
{
	short p[4];

	if (w <= 0 || h <= 0)
		return;
	vsf_interior(vh, FIS_PATTERN);
	vsf_style(vh, style);
	vsf_color(vh, 1);
	p[0] = (short)x;
	p[1] = (short)y;
	p[2] = (short)(x + w - 1);
	p[3] = (short)(y + h - 1);
	vr_recfl(vh, p);
}

static void line(int x1, int y1, int x2, int y2)
{
	short p[4];

	p[0] = (short)x1;
	p[1] = (short)y1;
	p[2] = (short)x2;
	p[3] = (short)y2;
	v_pline(vh, 2, p);
}

static void frame(int x, int y, int w, int h)
{
	short p[10];

	p[0] = p[6] = p[8] = (short)x;
	p[1] = p[3] = p[9] = (short)y;
	p[2] = p[4] = (short)(x + w - 1);
	p[5] = p[7] = (short)(y + h - 1);
	v_pline(vh, 5, p);
}

static void text(int x, int y, const char *s)
{
	v_gtext(vh, (short)x, (short)y, (char *)s);
}

static void textn(int x, int y, const char *s, int max)
{
	char buf[100];

	if (max <= 0)
		return;
	if (max > 99)
		max = 99;
	strncpy(buf, s, (size_t)max);
	buf[max] = 0;
	text(x, y, buf);
}

static int rc_isect(const GRECT *a, GRECT *b)
{
	int x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
	int y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
	int x2 = a->g_x + a->g_w < b->g_x + b->g_w ? a->g_x + a->g_w : b->g_x + b->g_w;
	int y2 = a->g_y + a->g_h < b->g_y + b->g_h ? a->g_y + a->g_h : b->g_y + b->g_h;

	b->g_x = (short)x1;
	b->g_y = (short)y1;
	b->g_w = (short)(x2 - x1);
	b->g_h = (short)(y2 - y1);
	return x2 > x1 && y2 > y1;
}

void app_portname(int p, char *buf, int max)
{
	MioPort *pt = mio_port(&M, p);
	char lab[24];

	if (!pt) {
		buf[0] = 0;
		return;
	}
	mio_port_label(&M, pt, lab);
	if (pt->namein[0] && strcmp(pt->namein, lab))
		snprintf(buf, (size_t)max + 1, "%s '%s'", lab, pt->namein);
	else
		snprintf(buf, (size_t)max + 1, "%s", lab);
}

static int type_group(int type)
{
	switch (type) {
	case PT_DIN: return G_DIN;
	case PT_USBD: return G_USBD;
	case PT_USBH: return G_USBH;
	case PT_ETH: return G_ETH;
	}
	return G_CTRL;
}

static int port_visible(const MioPort *pt)
{
	return pt->active || pt->type == PT_DIN || pt->type == PT_CTRL || cfg.inactive;
}

static void build_rows(void)
{
	int p, last = -1;

	nrows = 0;
	if (!online)
		return;
	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (!port_visible(pt))
			continue;
		if (pt->type != last) {
			rows[nrows].port = 0;
			rows[nrows].type = pt->type;
			nrows++;
			last = pt->type;
		}
		rows[nrows].port = (short)p;
		rows[nrows].type = pt->type;
		nrows++;
	}
}

static void build_routes(void)
{
	int p;

	nsrc = ndst = 0;
	if (!online)
		return;
	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (!pt->active)
			continue;
		if (pt->support & PSUP_IN)
			srcs[nsrc++] = (short)p;
		if (pt->support & PSUP_OUT)
			dsts[ndst++] = (short)p;
	}
	if (hv_row >= (rt_swap ? ndst : nsrc))
		hv_row = -1;
	if (hv_col >= (rt_swap ? nsrc : ndst))
		hv_col = -1;
}

static short *rt_rows(void)
{
	return rt_swap ? dsts : srcs;
}

static short *rt_cols(void)
{
	return rt_swap ? srcs : dsts;
}

static int rt_nr(void)
{
	return rt_swap ? ndst : nsrc;
}

static int rt_nc(void)
{
	return rt_swap ? nsrc : ndst;
}

static int rt_src(int ri, int ci)
{
	return rt_swap ? rt_cols()[ci] : rt_rows()[ri];
}

static int rt_dst(int ri, int ci)
{
	return rt_swap ? rt_rows()[ri] : rt_cols()[ci];
}

static FLine *fl_add(int port, int out, int remap)
{
	FLine *f;

	if (nfl >= capfl) {
		int nc = capfl ? capfl * 2 : 64;
		FLine *n = (FLine *)realloc(fl, (size_t)nc * sizeof(FLine));
		if (!n)
			return NULL;
		fl = n;
		capfl = nc;
	}
	f = &fl[nfl++];
	f->port = (short)port;
	f->out = (char)out;
	f->remap = (char)remap;
	f->text[0] = 0;
	return f;
}

static void fl_prefix(FLine *f, const MioPort *pt, int out)
{
	char lab[24], name[16];

	mio_port_label(&M, pt, lab);
	strncpy(name, out ? pt->nameout : pt->namein, 14);
	name[14] = 0;
	sprintf(f->text, "%-9s %-14s %-4s ", lab, name, S(out ? FL_OUT : FL_IN));
}

static void fl_cat(char *d, const char *s)
{
	size_t n = strlen(d);

	if (n < FLTEXT - 1)
		strncat(d, s, FLTEXT - 1 - n);
}

static void cat_names(char *d, uint8_t bits, const int *ids, int n)
{
	int i, first = 1;

	for (i = 0; i < n; i++)
		if (bits & (1 << i)) {
			if (!first)
				fl_cat(d, ", ");
			fl_cat(d, S(ids[i]));
			first = 0;
			if (strlen(d) > 90)
				return;
		}
}

static const int ev_ids[NREMAP] = { EV_NOTEOFF, EV_NOTEON, EV_POLYAT, EV_CC, EV_PC, EV_CHAT, EV_PB };
static const int sys1_ids[7] = { SY_CLOCK, SY_START, SY_CONT, SY_STOP, SY_MTC, SY_SPP, SY_SONGSEL };
static const int sys2_ids[4] = { SY_TUNE, SY_ASENSE, SY_RESET, SY_SYSEX };

static void fl_port(const MioPort *pt, int out)
{
	const uint8_t *sys = out ? pt->sysout : pt->sysin;
	const uint8_t *ch = out ? pt->chout : pt->chin;
	uint8_t feat = out ? pt->featout : pt->featin;
	FLine *f;
	char rng[32], tmp[48];
	int c, c2, e, t;

	if (sys[0] || sys[1]) {
		f = fl_add(pt->num, out, 0);
		if (!f)
			return;
		fl_prefix(f, pt, out);
		fl_cat(f->text, S(FL_SYS));
		fl_cat(f->text, " ");
		cat_names(f->text, sys[0], sys1_ids, 7);
		if (sys[0] && sys[1])
			fl_cat(f->text, ", ");
		cat_names(f->text, sys[1], sys2_ids, 4);
		if (!(feat & FEAT_SYSFLT) && strlen(f->text) < 80)
			fl_cat(f->text, S(FL_OFF));
	}
	for (c = 0; c < 16; c = c2) {
		c2 = c + 1;
		if (!ch[c])
			continue;
		while (c2 < 16 && ch[c2] == ch[c])
			c2++;
		f = fl_add(pt->num, out, 0);
		if (!f)
			return;
		fl_prefix(f, pt, out);
		if (c2 - c > 1)
			sprintf(rng, "%d-%d", c + 1, c2);
		else
			sprintf(rng, "%d", c + 1);
		sprintf(tmp, S(FL_CH), rng);
		fl_cat(f->text, tmp);
		fl_cat(f->text, " ");
		cat_names(f->text, ch[c], ev_ids, NREMAP);
		if (!(feat & FEAT_CHFLT) && strlen(f->text) < 80)
			fl_cat(f->text, S(FL_OFF));
	}
	for (c = 0; c < 16; c++) {
		const uint8_t *rm = out ? pt->remapout[c] : pt->remapin[c];
		uint8_t done = 0;
		for (e = 0; e < NREMAP; e++) {
			uint8_t bits = 0;
			int k;
			t = rm[e];
			if (!t || t == c + 1 || (done & (1 << e)))
				continue;
			for (k = e; k < NREMAP; k++)
				if (rm[k] == t)
					bits |= (uint8_t)(1 << k);
			done |= bits;
			f = fl_add(pt->num, out, 1);
			if (!f)
				return;
			fl_prefix(f, pt, out);
			sprintf(tmp, S(FL_REMAP), c + 1, t);
			fl_cat(f->text, tmp);
			fl_cat(f->text, " ");
			if (bits == 0x7F)
				fl_cat(f->text, S(FL_ALLEV));
			else
				cat_names(f->text, bits, ev_ids, NREMAP);
			if (!(feat & FEAT_REMAP) && strlen(f->text) < 80)
				fl_cat(f->text, S(FL_OFF));
		}
	}
}

static void build_filters(void)
{
	int p;

	nfl = 0;
	if (!online)
		return;
	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (!pt->active)
			continue;
		if (pt->support & PSUP_IN)
			fl_port(pt, 0);
		if (pt->support & PSUP_OUT)
			fl_port(pt, 1);
	}
}

static int channels_wanted(const MioPort *pt)
{
	return pt->active && (pt->support & (PSUP_IN | PSUP_OUT)) && mio_port_chactive(pt);
}

static int channels_pending(int *done, int *total)
{
	int p, d = 0, t = 0;

	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (!channels_wanted(pt))
			continue;
		t++;
		if (pt->chloaded)
			d++;
	}
	if (done)
		*done = d;
	if (total)
		*total = t;
	return d < t;
}

static int bg_next_port(void)
{
	int p;

	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (channels_wanted(pt) && !pt->chloaded)
			return p;
	}
	return 0;
}

static void content(int *x, int *y, int *w, int *h)
{
	*x = wx;
	*y = wy + TABH;
	*w = ww;
	*h = wh - TABH;
}

static int ports_visible(void)
{
	int cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	return (ch - HDRH) / hchar;
}

static void rt_visible(int *cols, int *rws)
{
	int cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	*cols = (cw - RLW) / CELL;
	*rws = (ch - RHH) / CELL;
	if (*cols < 1)
		*cols = 1;
	if (*rws < 1)
		*rws = 1;
}

static int fl_visible(void)
{
	int cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	return (ch - HDRH) / hchar;
}

static void totals(int *vt, int *vv, int *ht, int *hv)
{
	*ht = *hv = 1;
	switch (tab) {
	case TAB_PORTS:
		*vt = nrows;
		*vv = ports_visible();
		break;
	case TAB_ROUTING:
		rt_visible(hv, vv);
		*vt = rt_nr();
		*ht = rt_nc();
		break;
	default:
		*vt = nfl;
		*vv = fl_visible();
	}
}

static void sliders(void)
{
	int vt, vv, ht, hv, size, pos;

	if (win < 0)
		return;
	totals(&vt, &vv, &ht, &hv);
	if (vpos[tab] > vt - vv)
		vpos[tab] = vt - vv;
	if (vpos[tab] < 0)
		vpos[tab] = 0;
	if (hpos > ht - hv)
		hpos = ht - hv;
	if (hpos < 0)
		hpos = 0;
	size = vt > vv ? (int)(1000L * vv / vt) : 1000;
	pos = vt > vv ? (int)(1000L * vpos[tab] / (vt - vv)) : 0;
	wind_set(win, WF_VSLSIZE, (short)size, 0, 0, 0);
	wind_set(win, WF_VSLIDE, (short)pos, 0, 0, 0);
	size = (tab == TAB_ROUTING && ht > hv) ? (int)(1000L * hv / ht) : 1000;
	pos = (tab == TAB_ROUTING && ht > hv) ? (int)(1000L * hpos / (ht - hv)) : 0;
	wind_set(win, WF_HSLSIZE, (short)size, 0, 0, 0);
	wind_set(win, WF_HSLIDE, (short)pos, 0, 0, 0);
}

static void draw_tabs(void)
{
	static const int names[NTABS] = { T_PORTS, T_ROUTING, T_FILTERS };
	int i, x = wx + 4, w;

	dither(wx, wy, ww, TABH, 2);
	line(wx, wy + TABH - 1, wx + ww - 1, wy + TABH - 1);
	for (i = 0; i < NTABS; i++) {
		const char *s = S(names[i]);
		w = ((int)strlen(s) + 4) * wchar;
		fill(x, wy + 3, w, TABH - 3, 0);
		frame(x, wy + 3, w, TABH - 3 + (i == tab ? 1 : 0));
		if (i == tab) {
			fill(x + 1, wy + TABH - 1, w - 2, 1, 0);
			vst_effects(vh, 1);
		}
		text(x + 2 * wchar, wy + 6, s);
		vst_effects(vh, 0);
		x += w + 2;
	}
}

static int tab_at(int mx, int my)
{
	static const int names[NTABS] = { T_PORTS, T_ROUTING, T_FILTERS };
	int i, x = wx + 4, w;

	if (my < wy || my >= wy + TABH)
		return -1;
	for (i = 0; i < NTABS; i++) {
		w = ((int)strlen(S(names[i])) + 4) * wchar;
		if (mx >= x && mx < x + w)
			return i;
		x += w + 2;
	}
	return -1;
}

static void draw_nodev(void)
{
	int cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	vst_effects(vh, 1);
	text(cx + 3 * wchar, cy + 2 * hchar, S(W_NODEV));
	vst_effects(vh, 0);
	text(cx + 3 * wchar, cy + 3 * hchar + 4, S(W_NODEV2));
}

static void port_status(const MioPort *pt, char *buf)
{
	buf[0] = 0;
	if (mio_is_myport(&M, pt->num)) {
		strcpy(buf, S(ST_MIOST));
		return;
	}
	if (!pt->active) {
		strcpy(buf, S(ST_INACTIVE));
		return;
	}
	switch (pt->type) {
	case PT_USBD:
		strcpy(buf, S(pt->connect ? ST_CONNECTED : ST_NOTCONN));
		break;
	case PT_USBH:
		if (pt->uh.ident) {
			if (pt->uh.nin > 1 || pt->uh.nout > 1)
				sprintf(buf, "%s %d", pt->uh.pname, pt->uhportnum);
			else
				strcpy(buf, pt->uh.pname);
		} else if (pt->uhreserve) {
			sprintf(buf, S(ST_RESERVED), pt->uhr.pname);
		}
		break;
	case PT_ETH:
		if (pt->connect)
			sprintf(buf, S(ST_SESSION), pt->ethnamex[0] ? pt->ethnamex : "?");
		else if (pt->ethflags & ETHF_ENABLE)
			strcpy(buf, S(ST_NOTCONN));
		else
			strcpy(buf, "-");
		break;
	case PT_CTRL:
		strcpy(buf, S(ST_PRESETSEL));
		break;
	}
}

static const char *dirmark(const MioPort *pt, int bit)
{
	static const char on[2] = { CHECKMARK, 0 };

	if (!(pt->support & bit))
		return " ";
	return (pt->enable & bit) ? on : "-";
}

static void inout_text(int in, int out, char *buf)
{
	if (in && out)
		sprintf(buf, "%s+%s", S(H_IN), S(H_OUT));
	else if (in)
		strcpy(buf, S(H_IN));
	else if (out)
		strcpy(buf, S(H_OUT));
	else
		buf[0] = 0;
}

static void draw_leds(const MioPort *pt, int x, int y)
{
	if (!cfg.activity || !pt->active)
		return;
	fill(x + 2, y + 5, 6, 6, pt->monin ? 1 : 0);
	frame(x + 2, y + 5, 6, 6);
	fill(x + 11, y + 5, 6, 6, pt->monout ? 1 : 0);
	frame(x + 11, y + 5, 6, 6);
}

static void draw_port_row(const Row *r, int x, int y, int w)
{
	MioPort *pt;
	char lab[24], buf[64];
	int sel, maxc = w / wchar;

	if (r->port && clipr.g_x >= x && clipr.g_x + clipr.g_w <= x + 20) {
		pt = mio_port(&M, r->port);
		fill(x, y, 20, hchar, 0);
		draw_leds(pt, x, y);
		if (r->port == sel_port) {
			vswr_mode(vh, MD_XOR);
			fill(x + col[1] * wchar - 4, y, w - col[1] * wchar + 4, hchar, 1);
			vswr_mode(vh, MD_REPLACE);
		}
		return;
	}

	if (!r->port) {
		dither(x, y, w, hchar, 1);
		vswr_mode(vh, MD_REPLACE);
		vst_effects(vh, 1);
		sprintf(buf, " %s ", S(type_group(r->type)));
		text(x + 2 * wchar, y, buf);
		vst_effects(vh, 0);
		return;
	}
	pt = mio_port(&M, r->port);
	sel = r->port == sel_port;
	fill(x, y, w, hchar, 0);
	if (!pt->active)
		vst_effects(vh, 2);
	mio_port_label(&M, pt, lab);
	draw_leds(pt, x, y);
	textn(x + col[1] * wchar, y, lab, 10);
	textn(x + col[2] * wchar, y, pt->namein, 20);
	text(x + col[3] * wchar + wchar, y, dirmark(pt, PSUP_IN));
	text(x + col[4] * wchar + wchar, y, dirmark(pt, PSUP_OUT));
	inout_text(mio_port_hasflt(pt, 0), mio_port_hasflt(pt, 1), buf);
	if (!pt->chloaded && !buf[0] && channels_wanted(pt))
		strcpy(buf, "...");
	text(x + col[5] * wchar, y, buf);
	inout_text(mio_port_hasremap(pt, 0), mio_port_hasremap(pt, 1), buf);
	if (!pt->chloaded && channels_wanted(pt))
		strcpy(buf, "...");
	text(x + col[6] * wchar, y, buf);
	port_status(pt, buf);
	if (mio_is_myport(&M, pt->num))
		vst_effects(vh, 1);
	if (maxc > col[7])
		textn(x + col[7] * wchar, y, buf, maxc - col[7]);
	vst_effects(vh, 0);
	if (sel) {
		vswr_mode(vh, MD_XOR);
		fill(x + col[1] * wchar - 4, y, w - col[1] * wchar + 4, hchar, 1);
		vswr_mode(vh, MD_REPLACE);
	}
}

static void draw_ports(void)
{
	static const int hdr[] = { H_PORT, H_NAME, H_IN, H_OUT, H_FILTER, H_REMAP, H_STATUS };
	int cx, cy, cw, ch, i, y, n;

	content(&cx, &cy, &cw, &ch);
	cx += 4;
	cw -= 4;
	vst_effects(vh, 1);
	for (i = 0; i < 7; i++)
		text(cx + col[i + 1] * wchar, cy + 1, S(hdr[i]));
	vst_effects(vh, 0);
	line(cx - 4, cy + HDRH - 2, cx + cw, cy + HDRH - 2);
	n = ports_visible();
	y = cy + HDRH;
	for (i = vpos[TAB_PORTS]; i < nrows && i < vpos[TAB_PORTS] + n; i++) {
		if (y + hchar > clipr.g_y && y < clipr.g_y + clipr.g_h)
			draw_port_row(&rows[i], cx, y, cw);
		y += hchar;
	}
}

static const char *grp_short(int type)
{
	switch (type) {
	case PT_DIN: return "DIN";
	case PT_USBD: return "USB";
	case PT_USBH: return "Host";
	case PT_ETH: return "RTP";
	}
	return "Ctl";
}

static int port_no(const MioPort *pt, int out)
{
	if (pt->type == PT_DIN)
		return out ? (pt->id2 ? pt->id2 : pt->id1) : (pt->id1 ? pt->id1 : pt->id2);
	if (pt->type == PT_CTRL)
		return pt->id1;
	return pt->id2;
}

static void swap_button(int cx, int cy, int *x, int *y, int *w, int *h)
{
	*x = cx + 2;
	*y = cy + 1;
	*w = ((int)strlen(S(RT_SWAP)) + 4) * swchar;
	*h = shchar + 2;
}

static int in_clip_x(int x, int w)
{
	return x < clipr.g_x + clipr.g_w && x + w > clipr.g_x;
}

static int in_clip_y(int y, int h)
{
	return y < clipr.g_y + clipr.g_h && y + h > clipr.g_y;
}

static void draw_routing(void)
{
	int cx, cy, cw, ch, cols, rws, i, j, x, y, gx, bx, by, bw, bh;
	int mx0, my0, mw, mh, nr = rt_nr(), nc = rt_nc();
	short *rows_ = rt_rows(), *cols_ = rt_cols();
	char buf[48], lab[24];

	content(&cx, &cy, &cw, &ch);
	rt_visible(&cols, &rws);
	if (!nsrc || !ndst) {
		text(cx + 2 * wchar, cy + hchar, S(W_NOPORTS));
		return;
	}
	if (cols > nc - hpos)
		cols = nc - hpos;
	if (rws > nr - vpos[TAB_ROUTING])
		rws = nr - vpos[TAB_ROUTING];
	mx0 = cx + RLW;
	my0 = cy + RHH;
	mw = cols * CELL;
	mh = rws * CELL;
	font_small();
	if (in_clip_x(cx, RLW) && in_clip_y(cy, RHH)) {
		swap_button(cx, cy, &bx, &by, &bw, &bh);
		frame(bx, by, bw, bh);
		line(bx + 1, by + bh, bx + bw, by + bh);
		line(bx + bw, by + 1, bx + bw, by + bh);
		sprintf(buf, "\004\003 %s", S(RT_SWAP));
		text(bx + swchar, by + 1, buf);
		sprintf(buf, "%s \003", S(rt_swap ? H_IN : H_OUT));
		text(mx0 - 4 - (int)strlen(buf) * swchar, cy + 2 + shchar, buf);
		sprintf(buf, "%s \002", S(rt_swap ? H_OUT : H_IN));
		text(cx + 2, cy + 2 + 2 * shchar, buf);
	}
	for (j = 0; j < cols; j++) {
		MioPort *pc = mio_port(&M, cols_[hpos + j]);
		int n = port_no(pc, !rt_swap);
		x = mx0 + j * CELL + (CELL - swchar) / 2;
		if (j == 0 || mio_port(&M, cols_[hpos + j - 1])->type != pc->type) {
			gx = mx0 + j * CELL;
			if (in_clip_y(cy, RHH) && in_clip_x(gx, 6 * swchar))
				text(gx + 2, cy + 2, grp_short(pc->type));
			if (in_clip_x(gx, 2)) {
				line(gx, cy + 2, gx, my0 + mh);
				line(gx + 1, cy + 2, gx + 1, my0 + mh);
			}
		}
		if (!in_clip_x(mx0 + j * CELL, CELL) || !in_clip_y(cy, RHH))
			continue;
		buf[1] = 0;
		if (n >= 10) {
			buf[0] = (char)('0' + (n / 10) % 10);
			text(x, cy + 2 + shchar, buf);
		}
		buf[0] = (char)('0' + n % 10);
		text(x, cy + 2 + 2 * shchar, buf);
	}
	for (i = 0; i < rws; i++) {
		MioPort *pr = mio_port(&M, rows_[vpos[TAB_ROUTING] + i]);
		y = my0 + i * CELL;
		if (!in_clip_y(y, CELL))
			continue;
		if (in_clip_x(cx, RLW)) {
			if (pr->type == PT_DIN)
				sprintf(lab, "DIN %d", port_no(pr, rt_swap));
			else
				mio_port_label(&M, pr, lab);
			sprintf(buf, "%-8.8s%-11.11s", lab, rt_swap ? pr->nameout : pr->namein);
			text(cx + 2, y + 2, buf);
		}
		if (i == 0 || mio_port(&M, rows_[vpos[TAB_ROUTING] + i - 1])->type != pr->type) {
			line(cx, y, mx0 + mw, y);
			line(cx, y + 1, mx0 + mw, y + 1);
		}
	}
	for (i = 0; i <= rws; i++)
		if (in_clip_y(my0 + i * CELL, 1))
			line(mx0, my0 + i * CELL, mx0 + mw, my0 + i * CELL);
	for (j = 0; j <= cols; j++)
		if (in_clip_x(mx0 + j * CELL, 1))
			line(mx0 + j * CELL, my0, mx0 + j * CELL, my0 + mh);
	for (i = 0; i < rws; i++) {
		int ri = vpos[TAB_ROUTING] + i;
		y = my0 + i * CELL;
		if (!in_clip_y(y, CELL + 1))
			continue;
		for (j = 0; j < cols; j++) {
			int ci = hpos + j, sp = rt_src(ri, ci), dp = rt_dst(ri, ci);
			x = mx0 + j * CELL;
			if (!in_clip_x(x, CELL + 1))
				continue;
			if (sp == dp)
				dither(x + 1, y + 1, CELL - 1, CELL - 1, 2);
			if (mio_route_get(mio_port(&M, sp), dp))
				fill(x + 2, y + 2, CELL - 3, CELL - 3, 1);
		}
	}
	font_normal();
}

static void draw_filters(void)
{
	int cx, cy, cw, ch, i, y, n, d, t;
	char buf[80];

	content(&cx, &cy, &cw, &ch);
	cx += 6;
	if (channels_pending(&d, &t)) {
		sprintf(buf, S(FL_LOADING), d, t);
		vst_effects(vh, 2);
		text(cx, cy + 2, buf);
	} else {
		vst_effects(vh, 2);
		text(cx, cy + 2, S(nfl ? FL_HINT : FL_NONE));
	}
	vst_effects(vh, 0);
	line(cx - 6, cy + HDRH - 2, cx + cw, cy + HDRH - 2);
	n = fl_visible();
	y = cy + HDRH;
	for (i = vpos[TAB_FILTERS]; i < nfl && i < vpos[TAB_FILTERS] + n; i++) {
		textn(cx, y, fl[i].text, (cw - 8) / wchar);
		y += hchar;
	}
}

static void draw(const GRECT *clip)
{
	short p[4];

	clipr = *clip;
	p[0] = clip->g_x;
	p[1] = clip->g_y;
	p[2] = (short)(clip->g_x + clip->g_w - 1);
	p[3] = (short)(clip->g_y + clip->g_h - 1);
	vs_clip(vh, 1, p);
	vswr_mode(vh, MD_REPLACE);
	vsl_color(vh, 1);
	vsl_type(vh, 1);
	vst_color(vh, 1);
	vst_effects(vh, 0);
	fill(clip->g_x, clip->g_y, clip->g_w, clip->g_h, 0);
	if (clip->g_y < wy + TABH)
		draw_tabs();
	if (!online) {
		draw_nodev();
	} else {
		switch (tab) {
		case TAB_PORTS: draw_ports(); break;
		case TAB_ROUTING: draw_routing(); break;
		default: draw_filters();
		}
	}
	vs_clip(vh, 0, p);
}

static void redraw(const GRECT *r)
{
	GRECT t, area;

	if (win < 0)
		return;
	area = *r;
	t.g_x = wx;
	t.g_y = wy;
	t.g_w = ww;
	t.g_h = wh;
	if (!rc_isect(&t, &area))
		return;
	wind_update(BEG_UPDATE);
	graf_mouse(M_OFF, NULL);
	wind_get(win, WF_FIRSTXYWH, &t.g_x, &t.g_y, &t.g_w, &t.g_h);
	while (t.g_w && t.g_h) {
		if (rc_isect(&area, &t))
			draw(&t);
		wind_get(win, WF_NEXTXYWH, &t.g_x, &t.g_y, &t.g_w, &t.g_h);
	}
	graf_mouse(M_ON, NULL);
	wind_update(END_UPDATE);
}

static void redraw_xywh(int x, int y, int w, int h)
{
	GRECT r;

	r.g_x = (short)x;
	r.g_y = (short)y;
	r.g_w = (short)w;
	r.g_h = (short)h;
	redraw(&r);
}

static void redraw_all(void)
{
	redraw_xywh(wx, wy, ww, wh);
}

static void redraw_content(void)
{
	redraw_xywh(wx, wy + TABH, ww, wh - TABH);
}

static void set_info(void)
{
	char via[40], lab[24];
	int n;

	if (win < 0)
		return;
	if (!online) {
		strcpy(winfo, S(INFO_OFFLINE));
	} else {
		MioPort *mp = mio_port(&M, M.myport[0]);
		if (mp)
			mio_port_label(&M, mp, lab);
		else
			strcpy(lab, "?");
		strcpy(via, demo ? S(INFO_DEMO) : lab);
		n = sprintf(winfo, " ");
		sprintf(winfo + n, S(INFO_FMT), M.devname[0] ? M.devname : M.product,
			M.presetnum, M.presetname, (M.dirty_preset || M.dirty_global) ? S(INFO_MOD) : "",
			via);
		if (M.need_reboot)
			strcat(winfo, S(INFO_REBOOT));
	}
	wind_set_str(win, WF_INFO, winfo);
}

static void set_title(void)
{
	if (win < 0)
		return;
	if (online)
		sprintf(wtitle, " MioST - %s%s ", mio_model(M.pid), demo ? " (DEMO)" : "");
	else
		strcpy(wtitle, " MioST ");
	wind_set_str(win, WF_NAME, wtitle);
}

static void menu_update(void);

void app_changed(void)
{
	build_rows();
	build_routes();
	build_filters();
	M.changed = 0;
	M.notified = 0;
	memset(M.notifiedports, 0, sizeof(M.notifiedports));
	set_title();
	set_info();
	sliders();
	menu_update();
	redraw_all();
}

static void set_tab(int t)
{
	if (t == tab || t < 0 || t >= NTABS)
		return;
	tab = t;
	hv_row = hv_col = -1;
	sliders();
	set_info();
	redraw_all();
}

static void scroll_to(int v, int h)
{
	int ov = vpos[tab], oh = hpos;

	vpos[tab] = v;
	hpos = h;
	sliders();
	if (vpos[tab] != ov || hpos != oh)
		redraw_content();
}

static void arrowed(int what)
{
	int vt, vv, ht, hv;

	totals(&vt, &vv, &ht, &hv);
	switch (what) {
	case WA_UPPAGE: scroll_to(vpos[tab] - vv, hpos); break;
	case WA_DNPAGE: scroll_to(vpos[tab] + vv, hpos); break;
	case WA_UPLINE: scroll_to(vpos[tab] - 1, hpos); break;
	case WA_DNLINE: scroll_to(vpos[tab] + 1, hpos); break;
	case WA_LFPAGE: scroll_to(vpos[tab], hpos - hv); break;
	case WA_RTPAGE: scroll_to(vpos[tab], hpos + hv); break;
	case WA_LFLINE: scroll_to(vpos[tab], hpos - 1); break;
	case WA_RTLINE: scroll_to(vpos[tab], hpos + 1); break;
	}
}

static void update_work(void)
{
	wind_get(win, WF_WORKXYWH, &wx, &wy, &ww, &wh);
}

static void win_open(void)
{
	short kind = NAME | CLOSER | FULLER | MOVER | INFO | SIZER | UPARROW | DNARROW
		| VSLIDE | LFARROW | RTARROW | HSLIDE;

	win = wind_create(kind, desk_x, desk_y, desk_w, desk_h);
	if (win < 0)
		return;
	set_title();
	set_info();
	wind_open(win, desk_x, desk_y, desk_w, desk_h);
	update_work();
	sliders();
}

static Dlg *build_menu(void)
{
	static const int titles[5] = { M_DESK, M_FILE, M_DEVICE, M_VIEW, M_OPTIONS };
	static const MItem *lists[5] = { NULL, mi_file, mi_dev, mi_view, mi_opt };
	Dlg *d;
	int i, k, nitems = 8, bar, active, screen, x, tx[5], tw[5], maxh = 0;
	char buf[64];
	short sw, sh;

	for (i = 1; i < 5; i++)
		for (k = 0; lists[i][k].act >= 0; k++)
			nitems++;
	sw = (short)(desk_x + desk_w);
	sh = (short)(desk_y + desk_h);
	d = d_new(nitems + 20, 0, sw, sh);
	if (!d)
		return NULL;
	d->t[0].ob_type = G_IBOX;
	d->t[0].ob_state = OS_NORMAL;
	d->t[0].ob_spec.index = 0L;
	bar = d_add(d, 0, G_BOX, OF_NONE, OS_NORMAL, 0x00001100L, 0, 0, sw, hchar + 3);
	active = d_add(d, bar, G_IBOX, OF_NONE, OS_NORMAL, 0L, 2 * wchar, 0, 10, hchar + 3);
	x = 0;
	for (i = 0; i < 5; i++) {
		sprintf(buf, " %s ", S(titles[i]));
		tx[i] = x;
		tw[i] = (int)strlen(buf) * wchar;
		d_add(d, active, G_TITLE, OF_NONE, OS_NORMAL, (long)d_strdup(d, buf), x, 0, tw[i], hchar + 3);
		x += tw[i];
	}
	d->t[active].ob_width = (short)x;
	screen = d_add(d, 0, G_IBOX, OF_NONE, OS_NORMAL, 0L, 0, hchar + 3, sw, 10);
	for (i = 0; i < 5; i++) {
		int box, w = 0, cnt, lw = 0, kw = 0, bx;
		const MItem *l = lists[i];
		if (!l) {
			cnt = 8;
			w = ((int)strlen(S(MI_ABOUT)) + 4) * wchar;
			if (w < 22 * wchar)
				w = 22 * wchar;
		} else {
			for (cnt = 0; l[cnt].act >= 0; cnt++) {
				if (l[cnt].str < 0)
					continue;
				if ((int)strlen(S(l[cnt].str)) > lw)
					lw = (int)strlen(S(l[cnt].str));
				if ((int)strlen(l[cnt].key) > kw)
					kw = (int)strlen(l[cnt].key);
			}
			w = (lw + kw + 6) * wchar;
		}
		bx = 2 * wchar + tx[i];
		if (bx + w > sw - 2)
			bx = sw - w - 2;
		box = d_add(d, screen, G_BOX, OF_NONE, OS_NORMAL, 0x00FF1100L, bx, 0, w, cnt * hchar);
		if (cnt * hchar > maxh)
			maxh = cnt * hchar;
		for (k = 0; k < cnt; k++) {
			int o, state = OS_NORMAL, act = A_NONE;
			if (!l) {
				if (k == 0) {
					sprintf(buf, "  %s", S(MI_ABOUT));
					act = A_ABOUT;
				} else if (k == 1) {
					memset(buf, '-', (size_t)(w / wchar));
					buf[w / wchar] = 0;
					state = OS_DISABLED;
				} else {
					sprintf(buf, "  Desk Accessory %d ", k - 1);
				}
			} else if (l[k].str < 0) {
				memset(buf, '-', (size_t)(w / wchar));
				buf[w / wchar] = 0;
				state = OS_DISABLED;
			} else {
				int len;
				sprintf(buf, "  %s", S(l[k].str));
				len = (int)strlen(buf);
				while (len < w / wchar - kw - 1)
					buf[len++] = ' ';
				strcpy(buf + len, l[k].key);
				act = l[k].act;
			}
			o = d_add(d, box, G_STRING, OF_NONE, state, (long)d_strdup(d, buf), 0, k * hchar, w, hchar);
			if (o >= 0) {
				menu_act[o] = (short)act;
				if (act)
					menu_obj[act] = (short)o;
			}
		}
	}
	d->t[screen].ob_height = (short)maxh;
	return d;
}

static void menu_install(void)
{
	if (mdlg) {
		menu_bar(mdlg->t, MENU_REMOVE);
		d_free(mdlg);
	}
	free(menu_act);
	menu_act = (short *)calloc(256, sizeof(short));
	memset(menu_obj, 0, sizeof(menu_obj));
	mdlg = build_menu();
	ui_menu = mdlg ? mdlg->t : NULL;
	if (mdlg) {
		menu_update();
		menu_bar(mdlg->t, MENU_INSTALL);
	}
}

static void menu_en(int act, int on)
{
	if (mdlg && menu_obj[act])
		menu_ienable(mdlg->t, menu_obj[act], (short)on);
}

static void menu_ck(int act, int on)
{
	if (mdlg && menu_obj[act])
		menu_icheck(mdlg->t, menu_obj[act], (short)on);
}

static void menu_update(void)
{
	static const int devacts[] = { A_BACKUP, A_RESTORE, A_INFO, A_PRESETS, A_SAVE, A_REVERT,
		A_NETWORK, A_USBHOST, A_USBDEV, A_RESET, A_REBOOT, A_FACTORY, A_BOOTLOADER,
		A_SHUTDOWN, A_RELOAD };
	unsigned i;

	for (i = 0; i < sizeof(devacts) / sizeof(devacts[0]); i++)
		menu_en(devacts[i], online);
	if (online) {
		menu_en(A_NETWORK, M.hwcount[HWT_ETH] > 0);
		menu_en(A_USBHOST, M.hwcount[HWT_USBH] > 0);
		menu_en(A_USBDEV, M.hwcount[HWT_USBD] > 0);
		menu_en(A_SAVE, M.presetnum > 0);
		menu_en(A_BACKUP, mio_cmdok(&M, CMD_BULKREQ, BR_ALL));
		menu_en(A_RESET, mio_cmdok(&M, CMD_SETGROUP, SG_RESET));
		menu_en(A_SHUTDOWN, mio_cmdok(&M, CMD_DEVMODE, DM_SHUTDOWN));
		menu_en(A_BOOTLOADER, mio_cmdok(&M, CMD_DEVMODE, DM_BOOTLOADER));
		menu_en(A_FACTORY, mio_cmdok(&M, CMD_DEVMODE, DM_ERASE));
	}
	menu_ck(A_PORTS, tab == TAB_PORTS);
	menu_ck(A_ROUTING, tab == TAB_ROUTING);
	menu_ck(A_FILTERS, tab == TAB_FILTERS);
	menu_ck(A_INACTIVE, cfg.inactive);
	menu_ck(A_ACTIVITY, cfg.activity);
	menu_ck(A_LIVE, cfg.live);
	menu_ck(A_ENGLISH, cfg.lang == 0);
	menu_ck(A_GERMAN, cfg.lang == 1);
	menu_ck(A_DEMO, demo);
}

static void cfg_load(void)
{
	long n;
	uint8_t *p = file_read_all("MIOST.INF", &n);
	char buf[256];
	char *s;

	if (!p)
		return;
	if (n > 255)
		n = 255;
	memcpy(buf, p, (size_t)n);
	buf[n] = 0;
	file_free(p);
	if ((s = strstr(buf, "lang=")) != NULL)
		cfg.lang = s[5] == '1';
	if ((s = strstr(buf, "inactive=")) != NULL)
		cfg.inactive = s[9] == '1';
	if ((s = strstr(buf, "activity=")) != NULL)
		cfg.activity = s[9] == '1';
	if ((s = strstr(buf, "live=")) != NULL)
		cfg.live = s[5] == '1';
}

static void cfg_save(void)
{
	char buf[128];

	sprintf(buf, "lang=%d\r\ninactive=%d\r\nactivity=%d\r\nlive=%d\r\n",
		cfg.lang, cfg.inactive, cfg.activity, cfg.live);
	file_write_all("MIOST.INF", (const uint8_t *)buf, (long)strlen(buf));
}

const char *app_ackstr(int code)
{
	static char buf[32];

	if (code >= 1 && code <= 0x13)
		return S(AE_01 + code - 1);
	sprintf(buf, S(AE_UNKNOWN), code);
	return buf;
}

static void go_offline(void)
{
	if (sim) {
		sim_free(sim);
		sim = NULL;
	}
	mio_free(&M);
	online = 0;
	demo = 0;
	sel_port = 0;
	app_changed();
}

static int load_all(void)
{
	int r;

	prog_open(S(CN_LOADING), 0);
	r = mio_load(&M, app_progress, NULL);
	prog_close();
	if (r) {
		app_err(r);
		if (r == E_TIMEOUT || r == E_LINK)
			return r;
		go_offline();
		return r;
	}
	online = 1;
	bg_port = 0;
	bg_wait = 0;
	if (cfg.live && M.notifytimeout && mio_cmdok(&M, CMD_NOTIFY, NT_REGISTER))
		mio_notify(&M, 1);
	if (!sel_port || !mio_port(&M, sel_port))
		sel_port = 0;
	app_changed();
	return 0;
}

void app_reload(void)
{
	load_all();
}

static int after_connect(void)
{
	char buf[200];

	if (M.opmode == 0) {
		if (ui_msg(S(CN_BOOTLOADER), S(B_YESNO), 1) == 1) {
			mio_devmode(&M, DM_REBOOT);
			app_reconnect();
			return 0;
		}
		go_offline();
		return E_NODEV;
	}
	if (M.pid < 0x0E || M.pid > 0x10) {
		sprintf(buf, S(CN_UNKNOWN), M.pid);
		if (ui_msg(buf, S(B_YESNO), 2) != 1) {
			go_offline();
			return E_NODEV;
		}
	}
	return load_all();
}

static int keep_trying(Mio *m);

static void start_demo(void)
{
	MioLink l;
	int r;

	go_offline();
	sim = sim_new();
	if (!sim) {
		ui_info(S(ER_MEM));
		return;
	}
	l.send = sim_send;
	l.recv = sim_recv;
	l.ctx = sim;
	mio_init(&M, &l);
	M.keep_trying = keep_trying;
	r = mio_connect(&M, 1);
	if (r) {
		app_err(r);
		go_offline();
		return;
	}
	demo = 1;
	after_connect();
}

static void do_connect(void)
{
	int r, c;

	for (;;) {
		go_offline();
		mio_init(&M, &link_midi);
		M.keep_trying = keep_trying;
		midi_flush();
		prog_open(S(CN_SEARCH), 0);
		r = mio_connect(&M, 3);
		prog_close();
		if (r == 0) {
			after_connect();
			return;
		}
		if (IS_ACKERR(r)) {
			app_err(r);
			return;
		}
		c = ui_msg(S(CN_NOTFOUND), S(CN_NOTFOUNDB), 1);
		if (c == 2) {
			start_demo();
			return;
		}
		if (c != 1)
			return;
	}
}

void app_reconnect(void)
{
	long t0 = plat_ms();
	int r = E_NODEV;

	if (demo || sim) {
		M.connected = 0;
	} else {
		midi_flush();
	}
	prog_open(S(CN_WAIT), 1);
	while (plat_ms() - t0 < 45000L) {
		prog_set((int)((plat_ms() - t0) / 100), 450);
		evnt_timer(800);
		if (prog_cancelled())
			break;
		r = mio_connect(&M, 1);
		if (r == 0)
			break;
	}
	prog_close();
	if (r) {
		go_offline();
		return;
	}
	after_connect();
}

static void req_text(char *buf)
{
	const MioRequest *q = &M.req;
	MioPort *pt = mio_port(&M, q->port);
	char lab[24];
	int id;

	switch (q->mclass) {
	case MC_GETPARMVAL:
		switch (q->dclass) {
		case DC_PORTINFO: id = q->channel ? RQ_CHANNEL : RQ_PORT; break;
		case DC_MIDIINFO: id = (q->id == MI_MONIN || q->id == MI_MONOUT) ? RQ_MONITOR : RQ_MIDIINFO; break;
		case DC_DEVINFO: id = RQ_DEVINFO; break;
		case DC_DEVFEAT: id = RQ_PRESET; break;
		case DC_HWINFO: id = RQ_HW; break;
		default: id = RQ_READ; break;
		}
		break;
	case MC_SETPARMVAL: id = RQ_WRITE; break;
	case MC_GETPARMDEF: id = RQ_PARMDEF; break;
	case MC_GETCMDDEF: id = RQ_CMDDEF; break;
	case MC_SETCMDVAL: id = RQ_COMMAND; break;
	case MC_BULK: id = RQ_BULK; break;
	case MC_PING: id = RQ_PING; break;
	default: id = RQ_OTHER; break;
	}
	sprintf(buf, S(id), q->mclass);
	if (pt) {
		mio_port_label(&M, pt, lab);
		sprintf(buf + strlen(buf), ", %s", lab);
		if (pt->namein[0] || pt->nameout[0])
			sprintf(buf + strlen(buf), " (%s)", pt->namein[0] ? pt->namein : pt->nameout);
	}
	if (q->channel)
		sprintf(buf + strlen(buf), S(RQ_IN_CHANNEL), q->channel);
	if (q->preset)
		sprintf(buf + strlen(buf), S(RQ_IN_PRESET), q->preset);
}

static void noanswer_text(char *buf)
{
	static const int labels[5] = { LT_DAMAGED, LT_NOTIFICATIONS, LT_LATE, LT_ECHOES, LT_FOREIGN };
	const MioRequest *q = &M.req;
	int counts[5], i, any = 0;
	char what[160];

	counts[0] = q->damaged;
	counts[1] = q->notifications;
	counts[2] = q->late;
	counts[3] = q->echoes;
	counts[4] = q->foreign;
	if (q->attempts > 1)
		sprintf(buf, S(LT_NOANSWERN), q->attempts);
	else
		strcpy(buf, S(LT_NOANSWER));
	req_text(what);
	strcat(buf, "\n\n");
	sprintf(buf + strlen(buf), S(LT_REQUEST), what);
	strcat(buf, "\n\n");
	for (i = 0; i < 5; i++) {
		if (!counts[i])
			continue;
		if (any++) {
			strcat(buf, ", ");
		} else {
			strcat(buf, S(LT_RECEIVED));
			strcat(buf, " ");
		}
		sprintf(buf + strlen(buf), S(labels[i]), counts[i]);
	}
	strcat(buf, any ? "." : S(LT_NOTHING));
}

static int keep_trying(Mio *m)
{
	static char text[640];

	(void)m;
	busy(0);
	noanswer_text(text);
	return ui_msg(text, S(CN_LOADB), 1) == 1;
}

void app_err(int r)
{
	static char text[640];
	char buf[160];

	if (!r)
		return;
	busy(0);
	if (r == E_TIMEOUT && M.req.abandoned) {
		go_offline();
		return;
	}
	if (r == E_TIMEOUT || r == E_LINK) {
		if (r == E_TIMEOUT)
			noanswer_text(text);
		else
			strcpy(text, S(CN_LINK));
		if (ui_msg(text, S(CN_LOSTB), 1) != 1)
			go_offline();
		return;
	}
	if (IS_ACKERR(r)) {
		sprintf(buf, S(ER_ACK), app_ackstr(ACKCODE(r)));
		ui_info(buf);
		return;
	}
	switch (r) {
	case E_ABORT: ui_info(S(ER_ABORT)); break;
	case E_DEVABORT: ui_info(S(RE_DEVABORT)); break;
	case E_FILE: ui_info(S(ER_FILE)); break;
	default: ui_info(S(ER_PROTO));
	}
}

void app_progress(void *u, int done, int total)
{
	(void)u;
	prog_set(done, total);
}

int app_abort(void *u)
{
	(void)u;
	return prog_cancelled();
}

static int blocks(const MioPort *p, int bit)
{
	const uint8_t *sys = bit == PSUP_IN ? p->sysin : p->sysout;

	if (!(p->support & bit))
		return 0;
	return !p->active || !(p->enable & bit) || (sys[1] & SYS2_SYSEX);
}

int app_lockout_ok(const MioPort *cur, const MioPort *nw)
{
	char buf[240], lab[24];

	if (!online || !mio_is_myport(&M, cur->num))
		return 1;
	if ((!blocks(nw, PSUP_IN) || blocks(cur, PSUP_IN))
			&& (!blocks(nw, PSUP_OUT) || blocks(cur, PSUP_OUT)))
		return 1;
	mio_port_label(&M, cur, lab);
	sprintf(buf, S(LO_WARN), lab);
	return ui_msg(buf, S(LO_WARNB), 1) == 2;
}

void app_reboot_prompt(void)
{
	int r;

	if (!online || !M.need_reboot)
		return;
	if (ui_msg(S(RB_NEEDED), S(RB_NEEDEDB), 2) != 2)
		return;
	busy(1);
	r = mio_save(&M, M.presetnum ? M.presetnum : 1);
	if (!r)
		r = mio_devmode(&M, DM_REBOOT);
	busy(0);
	if (r && r != E_TIMEOUT) {
		app_err(r);
		return;
	}
	app_reconnect();
}

static void act_save(void)
{
	int r;

	if (!online)
		return;
	busy(1);
	r = mio_save(&M, M.presetnum ? M.presetnum : 1);
	busy(0);
	if (r)
		app_err(r);
	app_changed();
	app_reboot_prompt();
}

static void act_revert(void)
{
	int r;

	if (!online)
		return;
	if ((M.dirty_preset || M.dirty_global) && ui_msg(S(PR_DISCARD), S(PR_DISCARDB), 2) != 1)
		return;
	prog_open(S(CN_LOADING), 0);
	r = mio_load_presetnum(&M, M.presetnum ? M.presetnum : 1);
	prog_close();
	if (r)
		app_err(r);
	bg_port = 0;
	bg_wait = 0;
	app_changed();
}

static void act_devmode(int act)
{
	int r;

	if (!online)
		return;
	switch (act) {
	case A_REBOOT:
		if (ui_msg(S(CF_REBOOT), S(CF_REBOOTB), 2) != 1)
			return;
		r = mio_devmode(&M, DM_REBOOT);
		break;
	case A_FACTORY:
		if (ui_msg(S(CF_FACTORY), S(CF_FACTORYB), 2) != 1)
			return;
		if (ui_msg(S(CF_FACTORY2), S(CF_FACTORYB), 2) != 1)
			return;
		r = mio_devmode(&M, DM_ERASE);
		break;
	case A_BOOTLOADER:
		if (ui_msg(S(CF_BOOTLOADER), S(B_YESNO), 2) != 1)
			return;
		r = mio_devmode(&M, DM_BOOTLOADER);
		break;
	default:
		if (ui_msg(S(CF_SHUTDOWN), S(CF_SHUTDOWNB), 2) != 1)
			return;
		r = mio_devmode(&M, DM_SHUTDOWN);
		go_offline();
		ui_info(S(CF_OFFLINE));
		return;
	}
	if (r && r != E_TIMEOUT) {
		app_err(r);
		return;
	}
	app_reconnect();
}

static int ask_quit(void)
{
	char buf[200];
	int c;

	if (!online || (!M.dirty_preset && !M.dirty_global))
		return 1;
	sprintf(buf, S(QU_UNSAVED), M.presetnum, M.presetname);
	c = ui_msg(buf, S(QU_UNSAVEDB), 1);
	if (c == 1) {
		act_save();
		return !M.dirty_preset && !M.dirty_global;
	}
	return c == 2;
}

static void set_lang(int l)
{
	cfg.lang = l;
	lang = l;
	cfg_save();
	menu_install();
	app_changed();
}

static void action(int act)
{
	switch (act) {
	case A_ABOUT: dlg_about(); break;
	case A_CONNECT: do_connect(); break;
	case A_DEMO: start_demo(); break;
	case A_BACKUP: if (online) dlg_backup(); break;
	case A_RESTORE: if (online) dlg_restore(); break;
	case A_QUIT: if (ask_quit()) quit = 1; break;
	case A_INFO: if (online) dlg_device(); break;
	case A_PRESETS: if (online) dlg_presets(); break;
	case A_SAVE: act_save(); break;
	case A_REVERT: act_revert(); break;
	case A_NETWORK: if (online && M.hwcount[HWT_ETH]) dlg_network(); break;
	case A_USBHOST: if (online && M.hwcount[HWT_USBH]) dlg_usbhost(); break;
	case A_USBDEV: if (online && M.hwcount[HWT_USBD]) dlg_usbdev(); break;
	case A_RESET: if (online) dlg_reset(); break;
	case A_REBOOT:
	case A_FACTORY:
	case A_BOOTLOADER:
	case A_SHUTDOWN: act_devmode(act); break;
	case A_PORTS: set_tab(TAB_PORTS); break;
	case A_ROUTING: set_tab(TAB_ROUTING); break;
	case A_FILTERS: set_tab(TAB_FILTERS); break;
	case A_RELOAD:
		if (online)
			load_all();
		break;
	case A_INACTIVE: cfg.inactive = !cfg.inactive; cfg_save(); app_changed(); break;
	case A_ACTIVITY: cfg.activity = !cfg.activity; cfg_save(); app_changed(); break;
	case A_LIVE:
		cfg.live = !cfg.live;
		cfg_save();
		if (online && M.notifytimeout && mio_cmdok(&M, CMD_NOTIFY, NT_REGISTER))
			mio_notify(&M, cfg.live);
		menu_update();
		break;
	case A_ENGLISH: set_lang(0); break;
	case A_GERMAN: set_lang(1); break;
	}
	if (online && M.changed)
		app_changed();
	else
		menu_update();
	set_info();
}

static void after_port_loaded(int p);

static void open_port(int p, int t)
{
	MioPort *pt = mio_port(&M, p);
	int loaded;

	if (!online || !pt)
		return;
	loaded = pt->chloaded;
	if (dlg_port(p, t)) {
		app_changed();
		return;
	}
	pt = online ? mio_port(&M, p) : NULL;
	if (pt && !loaded && pt->chloaded)
		after_port_loaded(p);
	set_info();
}

static int row_at(int my)
{
	int cx, cy, cw, ch, i;

	content(&cx, &cy, &cw, &ch);
	if (my < cy + HDRH)
		return -1;
	i = vpos[tab] + (my - cy - HDRH) / hchar;
	return i;
}

static void select_port(int p)
{
	sel_port = p;
	redraw_content();
}

static void toggle_enable(int p, int bit)
{
	MioPort *pt = mio_port(&M, p), np;
	int r;

	if (!pt || !(pt->support & bit))
		return;
	np = *pt;
	np.enable ^= (uint8_t)bit;
	if (!app_lockout_ok(pt, &np))
		return;
	busy(1);
	r = mio_port_commit(&M, pt, &np);
	busy(0);
	if (r) {
		app_err(r);
		if (online)
			mio_load_port(&M, p);
	}
	app_changed();
}

static void click_ports(int mx, int my, int clicks)
{
	int i = row_at(my), cx = wx + 4, c;

	if (i < 0 || i >= nrows || !rows[i].port)
		return;
	c = (mx - cx) / wchar;
	if (clicks == 1 && rows[i].port == sel_port && c >= col[3] && c < col[4] + 3) {
		toggle_enable(rows[i].port, c < col[4] ? PSUP_IN : PSUP_OUT);
		return;
	}
	if (rows[i].port != sel_port)
		select_port(rows[i].port);
	if (clicks >= 2)
		open_port(rows[i].port, 0);
}

static void click_filters(int my, int clicks)
{
	int i = row_at(my);

	if (i < 0 || i >= nfl || clicks < 2)
		return;
	open_port(fl[i].port, fl[i].remap ? 2 : 1);
}

static int rt_cell(int mx, int my, int *si, int *di)
{
	int cx, cy, cw, ch, cols, rws, c, r;

	content(&cx, &cy, &cw, &ch);
	rt_visible(&cols, &rws);
	*si = *di = -1;
	if (my >= cy + RHH) {
		r = (my - cy - RHH) / CELL;
		if (r < rws && vpos[TAB_ROUTING] + r < rt_nr())
			*si = vpos[TAB_ROUTING] + r;
	}
	if (mx >= cx + RLW) {
		c = (mx - cx - RLW) / CELL;
		if (c < cols && hpos + c < rt_nc())
			*di = hpos + c;
	}
	return *si >= 0 && *di >= 0 && mx >= cx + RLW && my >= cy + RHH;
}

static void cell_rect(int si, int di, GRECT *r)
{
	int cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	r->g_x = (short)(cx + RLW + (di - hpos) * CELL);
	r->g_y = (short)(cy + RHH + (si - vpos[TAB_ROUTING]) * CELL);
	r->g_w = (short)(CELL + 1);
	r->g_h = (short)(CELL + 1);
}

static void hover_info(void)
{
	char a[40], b[40];

	if (hv_row >= 0 && hv_col >= 0) {
		int sp = rt_src(hv_row, hv_col), dp = rt_dst(hv_row, hv_col);
		app_portname(sp, a, 38);
		app_portname(dp, b, 38);
		sprintf(winfo, " ");
		sprintf(winfo + 1, S(RT_CELL), a, b, S(mio_route_get(mio_port(&M, sp), dp) ? RT_ON : RT_OFF));
		wind_set_str(win, WF_INFO, winfo);
	} else if (hv_row >= 0 || hv_col >= 0) {
		app_portname(hv_row >= 0 ? rt_rows()[hv_row] : rt_cols()[hv_col], a, 38);
		sprintf(winfo, " %s", a);
		wind_set_str(win, WF_INFO, winfo);
	} else {
		set_info();
	}
}

static void hover(int mx, int my)
{
	int si, di;

	if (tab != TAB_ROUTING || !online)
		return;
	rt_cell(mx, my, &si, &di);
	if (mx < wx || mx >= wx + ww || my < wy || my >= wy + wh)
		si = di = -1;
	if (si == hv_row && di == hv_col)
		return;
	hv_row = si;
	hv_col = di;
	hover_info();
}

static uint8_t rt_orig[MAXPORTS][MAXPORTS / 8];
static uint8_t rt_dirty[MAXPORTS];

static void route_paint(int si, int di)
{
	MioPort *ps = mio_port(&M, rt_src(si, di));
	int want = !mio_route_get(ps, rt_dst(si, di));
	short mx, my, mb, ks;
	int s2, d2, p, r = 0;
	GRECT cr;

	memset(rt_dirty, 0, sizeof(rt_dirty));
	wind_update(BEG_MCTRL);
	for (;;) {
		if (si >= 0 && di >= 0) {
			ps = mio_port(&M, rt_src(si, di));
			if (mio_route_get(ps, rt_dst(si, di)) != want) {
				p = rt_src(si, di);
				if (!rt_dirty[p - 1]) {
					memcpy(rt_orig[p - 1], ps->route, sizeof(ps->route));
					rt_dirty[p - 1] = 1;
				}
				mio_route_put(ps, rt_dst(si, di), want);
				cell_rect(si, di, &cr);
				redraw(&cr);
				hv_row = si;
				hv_col = di;
				hover_info();
			}
		}
		graf_mkstate(&mx, &my, &mb, &ks);
		if (!(mb & 1))
			break;
		if (!rt_cell(mx, my, &s2, &d2))
			s2 = d2 = -1;
		si = s2;
		di = d2;
		evnt_timer(10);
	}
	wind_update(END_MCTRL);
	busy(1);
	for (p = 1; p <= M.nports && !r; p++) {
		if (!rt_dirty[p - 1])
			continue;
		ps = mio_port(&M, p);
		r = mio_set_route(&M, p, ps->route);
		if (r)
			memcpy(ps->route, rt_orig[p - 1], sizeof(ps->route));
	}
	busy(0);
	if (r) {
		app_err(r);
		if (online)
			for (p = 1; p <= M.nports; p++)
				if (rt_dirty[p - 1])
					mio_load_port(&M, p);
		app_changed();
		return;
	}
	set_info();
	hover_info();
}

static long last_lbl_click;
static int last_lbl;

static void toggle_swap(void)
{
	int t = vpos[TAB_ROUTING];

	rt_swap = !rt_swap;
	vpos[TAB_ROUTING] = hpos;
	hpos = t;
	hv_row = hv_col = -1;
	sliders();
	set_info();
	redraw_content();
}

static void click_routing(int mx, int my)
{
	int si, di, id = 0, bx, by, bw, bh, cx, cy, cw, ch;

	content(&cx, &cy, &cw, &ch);
	if (rt_cell(mx, my, &si, &di)) {
		route_paint(si, di);
		return;
	}
	{
		short rx, ry, rb, rk;
		evnt_button(1, 1, 0, &rx, &ry, &rb, &rk);
	}
	swap_button(cx, cy, &bx, &by, &bw, &bh);
	if (mx >= bx && mx < bx + bw && my >= by && my < by + bh) {
		toggle_swap();
		return;
	}
	if (si >= 0 && mx < wx + RLW)
		id = rt_rows()[si];
	else if (di >= 0 && my < wy + TABH + RHH)
		id = rt_cols()[di];
	if (!id)
		return;
	if (id == last_lbl && plat_ms() - last_lbl_click < 450) {
		last_lbl = 0;
		open_port(id, 0);
		return;
	}
	last_lbl = id;
	last_lbl_click = plat_ms();
}

static void click(int mx, int my, int clicks)
{
	int t;

	if (win < 0 || wind_find(mx, my) != win)
		return;
	if (mx < wx || mx >= wx + ww || my < wy || my >= wy + wh)
		return;
	t = tab_at(mx, my);
	if (t >= 0) {
		set_tab(t);
		menu_update();
		return;
	}
	if (!online)
		return;
	switch (tab) {
	case TAB_PORTS: click_ports(mx, my, clicks); break;
	case TAB_ROUTING: click_routing(mx, my); break;
	default: click_filters(my, clicks);
	}
}

static void move_sel(int d)
{
	int i, cur = -1, n;

	for (i = 0; i < nrows; i++)
		if (rows[i].port == sel_port)
			cur = i;
	i = cur;
	do {
		i += d;
	} while (i >= 0 && i < nrows && !rows[i].port);
	if (i < 0 || i >= nrows)
		return;
	sel_port = rows[i].port;
	n = ports_visible();
	if (i < vpos[TAB_PORTS])
		vpos[TAB_PORTS] = i > 0 && !rows[i - 1].port ? i - 1 : i;
	else if (i >= vpos[TAB_PORTS] + n)
		vpos[TAB_PORTS] = i - n + 1;
	sliders();
	redraw_content();
}

static int ctrl_letter(int scan, int asc)
{
	if (asc < 1 || asc > 26)
		return 0;
	switch (scan) {
	case 0x01:
	case 0x0E:
	case 0x0F:
	case 0x1C:
	case 0x72:
		return 0;
	}
	return asc + '@';
}

static void key(int k, int ks)
{
	int scan = (k >> 8) & 0xFF, asc = k & 0xFF, cl = ctrl_letter(scan, asc);

	if ((ks & K_CTRL) && scan >= 0x02 && scan <= 0x04) {
		action(scan == 0x02 ? A_PORTS : scan == 0x03 ? A_ROUTING : A_FILTERS);
		return;
	}
	if (cl) {
		switch (cl) {
		case 'K': action(A_CONNECT); return;
		case 'B': action(A_BACKUP); return;
		case 'Q': action(A_QUIT); return;
		case 'I': action(A_INFO); return;
		case 'P': action(A_PRESETS); return;
		case 'S': action(A_SAVE); return;
		case 'N': action(A_NETWORK); return;
		case 'U': action(A_USBHOST); return;
		case 'R': action(A_RELOAD); return;
		}
		return;
	}
	switch (scan) {
	case 0x0F:
		set_tab((tab + ((ks & 3) ? NTABS - 1 : 1)) % NTABS);
		menu_update();
		return;
	case 0x48:
		if (tab == TAB_PORTS && !(ks & 3))
			move_sel(-1);
		else
			arrowed((ks & 3) ? WA_UPPAGE : WA_UPLINE);
		return;
	case 0x50:
		if (tab == TAB_PORTS && !(ks & 3))
			move_sel(1);
		else
			arrowed((ks & 3) ? WA_DNPAGE : WA_DNLINE);
		return;
	case 0x4B: arrowed((ks & 3) ? WA_LFPAGE : WA_LFLINE); return;
	case 0x4D: arrowed((ks & 3) ? WA_RTPAGE : WA_RTLINE); return;
	case 0x47: scroll_to(0, 0); return;
	case 0x1C:
	case 0x72:
		if (tab == TAB_PORTS && sel_port)
			open_port(sel_port, 0);
		return;
	case 0x62: dlg_about(); return;
	}
}

static void message(short *msg)
{
	short x, y, w, h;
	GRECT r;

	switch (msg[0]) {
	case MN_SELECTED:
		menu_tnormal(mdlg->t, msg[3], 1);
		if (menu_act && msg[4] >= 0 && msg[4] < 256)
			action(menu_act[msg[4]]);
		break;
	case WM_REDRAW:
		r.g_x = msg[4];
		r.g_y = msg[5];
		r.g_w = msg[6];
		r.g_h = msg[7];
		redraw(&r);
		break;
	case WM_TOPPED:
		wind_set(msg[3], WF_TOP, 0, 0, 0, 0);
		break;
	case WM_CLOSED:
		action(A_QUIT);
		break;
	case WM_FULLED:
		wind_get(win, WF_CURRXYWH, &x, &y, &w, &h);
		if (x == desk_x && y == desk_y && w == desk_w && h == desk_h)
			wind_get(win, WF_PREVXYWH, &x, &y, &w, &h);
		else
			wind_get(win, WF_FULLXYWH, &x, &y, &w, &h);
		wind_set(win, WF_CURRXYWH, x, y, w, h);
		update_work();
		sliders();
		redraw_all();
		break;
	case WM_SIZED:
	case WM_MOVED:
		w = msg[6] < 30 * wchar ? (short)(30 * wchar) : msg[6];
		h = msg[7] < 8 * hchar ? (short)(8 * hchar) : msg[7];
		wind_set(win, WF_CURRXYWH, msg[4], msg[5], w, h);
		update_work();
		sliders();
		if (msg[0] == WM_SIZED)
			redraw_all();
		break;
	case WM_ARROWED:
		arrowed(msg[4]);
		break;
	case WM_VSLID: {
		int vt, vv, ht, hv;
		totals(&vt, &vv, &ht, &hv);
		scroll_to((int)((long)msg[4] * (vt - vv) / 1000), hpos);
		break;
	}
	case WM_HSLID: {
		int vt, vv, ht, hv;
		totals(&vt, &vv, &ht, &hv);
		scroll_to(vpos[tab], (int)((long)msg[4] * (ht - hv) / 1000));
		break;
	}
	case AP_TERM:
		quit = 1;
		break;
	}
}

static void drain(void)
{
	short msg[8], ev, mx, my, mb, ks, kc, cl;
	GRECT r;

	for (;;) {
		ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
			msg, 0UL, &mx, &my, &mb, &ks, &kc, &cl);
		if (!(ev & MU_MESAG))
			break;
		if (msg[0] == WM_REDRAW && msg[3] == win) {
			r.g_x = msg[4];
			r.g_y = msg[5];
			r.g_w = msg[6];
			r.g_h = msg[7];
			redraw(&r);
		} else if (msg[0] == AP_TERM) {
			quit = 1;
		}
	}
}

static void redraw_port_row(int p)
{
	int cx, cy, cw, ch, i, n;

	content(&cx, &cy, &cw, &ch);
	n = ports_visible();
	for (i = vpos[TAB_PORTS]; i < nrows && i < vpos[TAB_PORTS] + n; i++)
		if (rows[i].port == p) {
			redraw_xywh(cx, cy + HDRH + (i - vpos[TAB_PORTS]) * hchar, cw, hchar);
			return;
		}
}

static void redraw_filters_from(int p)
{
	int cx, cy, cw, ch, i, first;

	content(&cx, &cy, &cw, &ch);
	redraw_xywh(cx, cy, cw, HDRH - 2);
	for (i = 0; i < nfl && fl[i].port < p; i++)
		;
	first = i > vpos[TAB_FILTERS] ? i : vpos[TAB_FILTERS];
	if (first >= vpos[TAB_FILTERS] + fl_visible())
		return;
	i = HDRH + (first - vpos[TAB_FILTERS]) * hchar;
	redraw_xywh(cx, cy + i, cw, ch - i);
}

static void filters_changed(int p, int old)
{
	int v = vpos[TAB_FILTERS];

	if (nfl != old)
		sliders();
	if (vpos[TAB_FILTERS] != v)
		redraw_content();
	else
		redraw_filters_from(p);
}

static void redraw_route_port(int p)
{
	int cx, cy, cw, ch, cols, rws, i;
	short *r = rt_rows(), *c = rt_cols();

	content(&cx, &cy, &cw, &ch);
	rt_visible(&cols, &rws);
	for (i = vpos[TAB_ROUTING]; i < rt_nr() && i < vpos[TAB_ROUTING] + rws; i++)
		if (r[i] == p)
			redraw_xywh(cx, cy + RHH + (i - vpos[TAB_ROUTING]) * CELL, cw, CELL + 1);
	for (i = hpos; i < rt_nc() && i < hpos + cols; i++)
		if (c[i] == p)
			redraw_xywh(cx + RLW + (i - hpos) * CELL, cy, CELL + 1, ch);
}

static void after_port_loaded(int p)
{
	int old = nfl;

	build_filters();
	if (tab == TAB_PORTS)
		redraw_port_row(p);
	else if (tab == TAB_FILTERS)
		filters_changed(p, old);
}

static void redraw_leds(void)
{
	int cx, cy, cw, ch, n;

	content(&cx, &cy, &cw, &ch);
	n = ports_visible();
	if (n > nrows - vpos[TAB_PORTS])
		n = nrows - vpos[TAB_PORTS];
	if (n > 0)
		redraw_xywh(cx + 4, cy + HDRH, 20, n * hchar);
}

static void show_notified(void)
{
	int what = M.notified, p, first = 0, old = nfl;

	if (!what)
		return;
	M.notified = 0;
	for (p = 1; p <= M.nports; p++) {
		if (!(M.notifiedports[(p - 1) / 8] & (1 << ((p - 1) % 8))))
			continue;
		if (!first)
			first = p;
		if (tab == TAB_PORTS && (what & NOTE_PORTS))
			redraw_port_row(p);
		else if (tab == TAB_ROUTING && (what & NOTE_ROUTES))
			redraw_route_port(p);
	}
	memset(M.notifiedports, 0, sizeof(M.notifiedports));
	if (what & NOTE_FILTERS) {
		build_filters();
		if (tab == TAB_FILTERS && first)
			filters_changed(first, old);
	}
	if ((what & NOTE_LEDS) && tab == TAB_PORTS && cfg.activity)
		redraw_leds();
	if (what & NOTE_INFO) {
		set_title();
		set_info();
		menu_update();
	}
}

static int busy_bg(void)
{
	return online && (bg_wait || bg_next_port());
}

static void bg_advance(void)
{
	MioPort *pt;

	if (++bg_ch <= 16)
		return;
	pt = mio_port(&M, bg_port);
	bg_port = 0;
	bg_ch = 1;
	if (pt) {
		pt->chloaded = 1;
		after_port_loaded(pt->num);
	}
}

static int bg_result(int r)
{
	if (r == 0) {
		bg_advance();
		return 0;
	}
	if (r == E_ABORT)
		return 0;
	if (IS_ACKERR(r)) {
		r = mio_load_channel(&M, bg_port, bg_ch);
		if (!r)
			bg_advance();
		return r;
	}
	if (r == E_TIMEOUT && M.keep_trying) {
		if (M.keep_trying(&M))
			return 0;
		M.req.abandoned = 1;
	}
	return r;
}

static void tick(void)
{
	static int gen;
	int r = 0, p;

	if (!online)
		return;
	if (gen != M.chgen) {
		gen = M.chgen;
		bg_port = 0;
	}
	if (bg_wait) {
		r = mio_channel_poll(&M);
		if (r == 1) {
			r = 0;
		} else {
			bg_wait = 0;
			r = bg_result(r);
		}
	} else {
		mio_service(&M);
	}
	if (r) {
		app_err(r);
		return;
	}
	if (M.changed) {
		app_changed();
		return;
	}
	show_notified();
	if (bg_wait)
		return;
	if (cfg.activity && tab == TAB_PORTS
			&& plat_ms() - last_mon > (busy_bg() ? 2000 : 300)) {
		last_mon = plat_ms();
		r = mio_poll_monitor(&M);
		if (r) {
			app_err(r);
			return;
		}
		redraw_leds();
	}
	p = bg_next_port();
	if (p != bg_port) {
		bg_port = p;
		bg_ch = 1;
	}
	if (!bg_port)
		return;
	r = mio_channel_start(&M, bg_port, bg_ch);
	if (r == 0) {
		bg_wait = 1;
	} else if (r == 1) {
		bg_ch = 16;
		bg_advance();
	} else {
		app_err(r);
	}
}

int main(void)
{
	short work_in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, work_out[57];
	short msg[8], mx, my, mb, ks, kc, clicks, ev, a, b, c, d;
	int m1on, m1flag;
	GRECT m1 = { 0, 0, 0, 0 };

	ap_id = appl_init();
	if (ap_id < 0)
		return 1;
	vh = graf_handle(&wchar, &hchar, &wbox, &hbox);
	v_opnvwk(work_in, &vh, work_out);
	if (!vh) {
		appl_exit();
		return 1;
	}
	vst_alignment(vh, 0, 5, &a, &b);
	vst_height(vh, 6, &a, &b, &c, &d);
	swchar = c;
	shchar = d;
	font_normal();
	wind_get(0, WF_WORKXYWH, &desk_x, &desk_y, &desk_w, &desk_h);
	cfg_load();
	lang = cfg.lang;
	ui_idle = drain;
	midi_open();
	menu_install();
	graf_mouse(ARROW, NULL);
	win_open();
	evnt_timer(50);
	do_connect();

	while (!quit) {
		m1on = online && tab == TAB_ROUTING && win >= 0;
		m1flag = 1;
		if (m1on) {
			if (hv_row >= 0 && hv_col >= 0) {
				cell_rect(hv_row, hv_col, &m1);
				m1.g_w--;
				m1.g_h--;
			} else {
				graf_mkstate(&mx, &my, &mb, &ks);
				m1.g_x = (short)(mx - 1);
				m1.g_y = (short)(my - 1);
				m1.g_w = 3;
				m1.g_h = 3;
			}
		}
		ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER | (m1on ? MU_M1 : 0),
			(short)(tab == TAB_ROUTING ? 1 : 2), 1, 1,
			(short)m1flag, m1.g_x, m1.g_y, m1.g_w, m1.g_h,
			0, 0, 0, 0, 0, msg, busy_bg() ? 20UL : 150UL,
			&mx, &my, &mb, &ks, &kc, &clicks);
		if (ev & MU_MESAG)
			message(msg);
		if (quit)
			break;
		if (ev & MU_KEYBD)
			key(kc, ks);
		if (ev & MU_BUTTON)
			click(mx, my, clicks);
		if (ev & MU_M1)
			hover(mx, my);
		if (ev & MU_TIMER)
			tick();
	}

	if (online && M.notify && !demo)
		mio_notify(&M, 0);
	go_offline();
	midi_close();
	if (win >= 0) {
		wind_close(win);
		wind_delete(win);
	}
	if (mdlg)
		menu_bar(mdlg->t, MENU_REMOVE);
	v_clsvwk(vh);
	appl_exit();
	return 0;
}
