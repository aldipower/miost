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

#define CX(n) ((n) * wchar)
#define CY(n) ((n) * hchar)
#define IDOT "\372"

static int max3(int a, int b, int c)
{
	int m = a > b ? a : b;

	return m > c ? m : c;
}

static int btnw(const char *s)
{
	int n = (int)strlen(s) + 2;

	return CX(n < 10 ? 10 : n);
}

static Dlg *frame(int wc, int h, const char *title, int maxobj, int maxted)
{
	Dlg *d = d_new(maxobj, maxted + 2, CX(wc), h);

	if (d)
		d_title(d, 0, 0, 0, CX(wc), title);
	return d;
}

static void okcancel(Dlg *d, int *ok, int *cancel, const char *oktext)
{
	int W = d->t[0].ob_width, H = d->t[0].ob_height;
	int wo = btnw(oktext), wc = btnw(S(B_CANCEL));

	*ok = d_btn(d, 0, W - CX(2) - wo, H - hchar - 8, wo, oktext, OF_EXIT | OF_DEFAULT);
	*cancel = d_btn(d, 0, W - CX(4) - wo - wc, H - hchar - 8, wc, S(B_CANCEL), OF_EXIT);
	d->cancel = *cancel;
}

static void trim(char *s)
{
	int n = (int)strlen(s);

	while (n > 0 && s[n - 1] == ' ')
		s[--n] = 0;
}

static int numval(Dlg *d, int obj)
{
	return atoi(d_text(d, obj));
}

static void ip_fields(Dlg *d, int parent, int x, int y, uint32_t ip, int *obj)
{
	char buf[4];
	int i;

	for (i = 0; i < 4; i++) {
		sprintf(buf, "%u", (unsigned)((ip >> (24 - 8 * i)) & 255));
		obj[i] = d_edit(d, parent, x + CX(4 * i), y, buf, 3, "9");
		if (i < 3)
			d_str(d, parent, x + CX(4 * i + 3), y, ".");
	}
}

static int ip_read(Dlg *d, const int *obj, uint32_t *ip)
{
	char buf[20];

	sprintf(buf, "%s.%s.%s.%s", d_text(d, obj[0]), d_text(d, obj[1]), d_text(d, obj[2]),
		d_text(d, obj[3]));
	if (ip_parse(buf, ip) == 0)
		return 0;
	{
		char msg[120];
		sprintf(msg, S(NW_BADIP), buf);
		ui_info(msg);
	}
	return -1;
}

static void wrap_text(Dlg *d, int parent, int x, int y, int width, const char *s, int maxlines)
{
	char line[80];
	const char *p = s;
	int n = 0, len, cut;

	while (*p && n < maxlines) {
		while (*p == ' ')
			p++;
		len = (int)strlen(p);
		cut = len <= width ? len : width;
		if (len > width) {
			while (cut > 0 && p[cut] != ' ')
				cut--;
			if (!cut)
				cut = width;
		}
		memcpy(line, p, (size_t)cut);
		line[cut] = 0;
		d_str(d, parent, x, y + n * hchar, line);
		p += cut;
		n++;
	}
}

static int bad_number(int v, int lo, int hi)
{
	char buf[80];

	if (v >= lo && v <= hi)
		return 0;
	sprintf(buf, S(NW_BADNUM), lo, hi);
	ui_info(buf);
	return 1;
}


enum { PT_GEN, PT_FLT, PT_RMP, PT_EXTRA };

typedef struct {
	Dlg *d;
	MioPort np;
	int ntabs, cur;
	int tabobj[4], panel[4], area;
	int e_name, e_nameout, l_nameout, c_sep, e_usbd, c_active, c_in, c_out, c_rs;
	int f_in, f_out, f_dir, f_clear;
	int sys[11];
	int cell[NREMAP][16], rowh[NREMAP], colh[16];
	int r_in, r_out, r_dir, r_clear;
	int rcell[16][NREMAP], rrow[16];
	int s_en, s_resp, s_init, s_byname, s_byaddr, s_lname, s_rname, s_rip[4], s_rport;
	int sel_en[2], sel_pc[2], sel_cc[2], sel_ccnum[2], sel_push[2], sel_cont[2], sel_inv[2];
	int sel_min[2], sel_max[2], sel_on[2], sel_ch[2][16];
	int nsel;
	int ok, cancel;
} PD;

static const int evs_ids[NREMAP] = { EVS_NOTEOFF, EVS_NOTEON, EVS_POLYAT, EVS_CC, EVS_PC, EVS_CHAT, EVS_PB };
static const int ev_long[NREMAP] = { EV_NOTEOFF, EV_NOTEON, EV_POLYAT, EV_CC, EV_PC, EV_CHAT, EV_PB };
static const int sys_ids[11] = { SY_CLOCK, SY_START, SY_CONT, SY_STOP, SY_MTC, SY_SPP, SY_SONGSEL,
	SY_TUNE, SY_ASENSE, SY_RESET, SY_SYSEX };

static void flt_store(PD *p)
{
	uint8_t *sys = p->f_dir ? p->np.sysout : p->np.sysin;
	uint8_t *ch = p->f_dir ? p->np.chout : p->np.chin;
	int i, c, e;

	sys[0] = sys[1] = 0;
	for (i = 0; i < 11; i++)
		if (d_on(p->d, p->sys[i]))
			sys[i < 7 ? 0 : 1] |= (uint8_t)(1 << (i < 7 ? i : i - 7));
	for (c = 0; c < 16; c++) {
		ch[c] = 0;
		for (e = 0; e < NREMAP; e++)
			if (d_on(p->d, p->cell[e][c]))
				ch[c] |= (uint8_t)(1 << e);
	}
}

static void flt_load(PD *p)
{
	const uint8_t *sys = p->f_dir ? p->np.sysout : p->np.sysin;
	const uint8_t *ch = p->f_dir ? p->np.chout : p->np.chin;
	int i, c, e;

	for (i = 0; i < 11; i++)
		d_set(p->d, p->sys[i], (sys[i < 7 ? 0 : 1] >> (i < 7 ? i : i - 7)) & 1);
	for (c = 0; c < 16; c++)
		for (e = 0; e < NREMAP; e++)
			d_set(p->d, p->cell[e][c], (ch[c] >> e) & 1);
}

static void rmp_cells(PD *p)
{
	uint8_t (*rm)[NREMAP] = p->r_dir ? p->np.remapout : p->np.remapin;
	char buf[4];
	int c, e;

	for (c = 0; c < 16; c++)
		for (e = 0; e < NREMAP; e++) {
			int same = !rm[c][e] || rm[c][e] == c + 1;
			if (same)
				strcpy(buf, IDOT);
			else
				sprintf(buf, "%d", rm[c][e]);
			d_settext(p->d, p->rcell[c][e], buf);
			d_set(p->d, p->rcell[c][e], !same);
		}
}

static int pick_channel(int x, int y, int cur)
{
	static const char *const items[16] = { "1", "2", "3", "4", "5", "6", "7", "8",
		"9", "10", "11", "12", "13", "14", "15", "16" };
	int r = ui_popup(items, 16, 4, x, y, cur - 1);

	return r < 0 ? 0 : r + 1;
}

static void show_panel(PD *p, int i)
{
	int k;

	p->cur = i;
	for (k = 0; k < p->ntabs; k++) {
		d_hide(p->d, p->panel[k], k != i);
		d_set(p->d, p->tabobj[k], k == i);
	}
	p->d->edit = d_firstedit(p->d, ROOT);
}

static void sep_visible(PD *p)
{
	int on = d_on(p->d, p->c_sep);

	d_hide(p->d, p->e_nameout, !on);
	d_hide(p->d, p->l_nameout, !on);
}

static void obj_xy(Dlg *d, int obj, short *x, short *y)
{
	objc_offset(d->t, (short)obj, x, y);
}

static int port_cb(Dlg *d, int obj, int dbl, void *u)
{
	PD *p = (PD *)u;
	int i, c, e;
	short x, y;

	(void)dbl;
	if (obj == p->ok || obj == p->cancel)
		return obj;
	for (i = 0; i < p->ntabs; i++)
		if (obj == p->tabobj[i]) {
			if (i != p->cur) {
				show_panel(p, i);
				d_draw(d, p->area);
			}
			return 0;
		}
	if (obj == p->c_sep) {
		sep_visible(p);
		d_draw(d, p->panel[PT_GEN]);
		return 0;
	}
	if (obj == p->f_in || obj == p->f_out) {
		int nd = obj == p->f_out;
		if (nd != p->f_dir) {
			flt_store(p);
			p->f_dir = nd;
			flt_load(p);
			d_draw(d, p->panel[PT_FLT]);
		}
		return 0;
	}
	if (obj == p->f_clear) {
		for (i = 0; i < 11; i++)
			d_set(d, p->sys[i], 0);
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++)
				d_set(d, p->cell[e][c], 0);
		d_draw(d, p->panel[PT_FLT]);
		return 0;
	}
	for (e = 0; e < NREMAP; e++)
		if (obj == p->rowh[e]) {
			int all = 1;
			for (c = 0; c < 16; c++)
				all &= d_on(d, p->cell[e][c]);
			for (c = 0; c < 16; c++) {
				d_set(d, p->cell[e][c], !all);
				d_draw(d, p->cell[e][c]);
			}
			return 0;
		}
	for (c = 0; c < 16; c++)
		if (obj == p->colh[c]) {
			int all = 1;
			for (e = 0; e < NREMAP; e++)
				all &= d_on(d, p->cell[e][c]);
			for (e = 0; e < NREMAP; e++) {
				d_set(d, p->cell[e][c], !all);
				d_draw(d, p->cell[e][c]);
			}
			return 0;
		}
	if (obj == p->r_in || obj == p->r_out) {
		int nd = obj == p->r_out;
		if (nd != p->r_dir) {
			p->r_dir = nd;
			rmp_cells(p);
			d_draw(d, p->panel[PT_RMP]);
		}
		return 0;
	}
	if (obj == p->r_clear) {
		uint8_t (*rm)[NREMAP] = p->r_dir ? p->np.remapout : p->np.remapin;
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++)
				rm[c][e] = (uint8_t)(c + 1);
		rmp_cells(p);
		d_draw(d, p->panel[PT_RMP]);
		return 0;
	}
	for (c = 0; c < 16; c++) {
		uint8_t (*rm)[NREMAP] = p->r_dir ? p->np.remapout : p->np.remapin;
		if (obj == p->rrow[c]) {
			int t;
			obj_xy(d, obj, &x, &y);
			t = pick_channel(x + CX(6), y, rm[c][0]);
			d_draw(d, ROOT);
			if (t) {
				for (e = 0; e < NREMAP; e++)
					rm[c][e] = (uint8_t)t;
				rmp_cells(p);
				d_draw(d, p->panel[PT_RMP]);
			}
			return 0;
		}
		for (e = 0; e < NREMAP; e++)
			if (obj == p->rcell[c][e]) {
				int t;
				obj_xy(d, obj, &x, &y);
				t = pick_channel(x + CX(5), y, rm[c][e]);
				d_draw(d, ROOT);
				if (t) {
					rm[c][e] = (uint8_t)t;
					rmp_cells(p);
					d_draw(d, obj);
				}
				return 0;
			}
	}
	return 0;
}

static void type_text(const MioPort *pt, char *buf)
{
	switch (pt->type) {
	case PT_DIN: sprintf(buf, S(TY_DIN), pt->id1, pt->id2); break;
	case PT_USBD: sprintf(buf, S(TY_USBD), pt->id1, pt->id2); break;
	case PT_USBH: sprintf(buf, S(TY_USBH), pt->id1, pt->id2); break;
	case PT_ETH: sprintf(buf, S(TY_ETH), pt->id1, pt->id2); break;
	default: sprintf(buf, S(TY_CTRL), pt->id1);
	}
}

static void build_general(PD *p, int pan, const MioPort *pt, int lw)
{
	Dlg *d = p->d;
	char buf[80];
	int nm = M.portnamemax ? M.portnamemax : NAMELEN, y;
	int ex = CX(lw + 3);

	if (nm > 30)
		nm = 30;
	d_str(d, pan, CX(2), 0, S(PD_TYPE));
	type_text(pt, buf);
	d_str(d, pan, ex, 0, buf);
	d_str(d, pan, CX(2), 20, S(PD_STATUS));
	if (mio_is_myport(&M, pt->num))
		strcpy(buf, S(ST_MIOST));
	else if (!pt->active)
		strcpy(buf, S(ST_INACTIVE));
	else
		strcpy(buf, S(pt->connect ? ST_CONNECTED : ST_NOTCONN));
	d_str(d, pan, ex, 20, buf);
	d_str(d, pan, CX(2), 48, S(PD_NAME));
	p->e_name = d_edit(d, pan, ex, 48, pt->namein, nm, "X");
	p->c_sep = d_check(d, pan, ex, 68, S(PD_SEPNAME), strcmp(pt->namein, pt->nameout) != 0);
	p->l_nameout = d_str(d, pan, CX(2), 88, S(PD_NAMEOUT));
	p->e_nameout = d_edit(d, pan, ex, 88, pt->nameout, nm, "X");
	sep_visible(p);
	y = 116;
	p->e_usbd = -1;
	if (pt->type == PT_USBD) {
		int un = M.usbdnamemax ? M.usbdnamemax : NAMELEN;
		if (un > 30)
			un = 30;
		d_str(d, pan, CX(2), y, S(PD_USBDNAME));
		p->e_usbd = d_edit(d, pan, ex, y, pt->usbdname, un, "X");
		y += 28;
	} else {
		y += 8;
	}
	p->c_active = -1;
	if (pt->type == PT_DIN || pt->type == PT_CTRL) {
		p->c_active = d_check(d, pan, CX(2), y, S(PD_ACTIVE), pt->active);
		y += 20;
	}
	p->c_in = d_check(d, pan, CX(2), y, S(PD_INEN), (pt->enable & PSUP_IN) != 0);
	if (!(pt->support & PSUP_IN))
		d_disable(d, p->c_in, 1);
	p->c_out = d_check(d, pan, CX(26), y, S(PD_OUTEN), (pt->enable & PSUP_OUT) != 0);
	if (!(pt->support & PSUP_OUT))
		d_disable(d, p->c_out, 1);
	y += 20;
	p->c_rs = -1;
	if (pt->support & PSUP_RUNSTAT) {
		p->c_rs = d_check(d, pan, CX(26), y, S(PD_RUNSTAT), (pt->enable & PSUP_RUNSTAT) != 0);
		y += 20;
	}
	if (pt->type == PT_USBH) {
		y += 8;
		d_str(d, pan, CX(2), y, S(PD_HOSTED));
		if (pt->uh.ident) {
			sprintf(buf, "%.24s %.24s", pt->uh.vname, pt->uh.pname);
			if (pt->uh.nin > 1 || pt->uh.nout > 1)
				sprintf(buf + strlen(buf), " (%d)", pt->uhportnum);
		} else {
			strcpy(buf, S(PD_NONE));
		}
		d_str(d, pan, ex, y, buf);
		y += 20;
		d_str(d, pan, CX(2), y, S(PD_RESERVED));
		if (pt->uhreserve)
			sprintf(buf, "%.24s %.24s (%d)", pt->uhr.vname, pt->uhr.pname, pt->uhportnumr);
		else
			strcpy(buf, S(PD_NONE));
		d_str(d, pan, ex, y, buf);
	}
}

static void dir_radios(PD *p, int pan, int *rin, int *rout, const MioPort *pt, int *dir)
{
	Dlg *d = p->d;
	int g, w = CX(12);

	d_str(d, pan, CX(2), 0, S(PD_DIR));
	g = d_ibox(d, pan, CX(14), 0, 2 * w + CX(2), hchar);
	*rin = d_tab(d, g, 0, 0, w, S(PD_DIR_IN), 0);
	*rout = d_tab(d, g, w + CX(2), 0, w, S(PD_DIR_OUT), 0);
	d->kind[*rin] = K_NONE;
	d->kind[*rout] = K_NONE;
	*dir = (pt->support & PSUP_IN) ? 0 : 1;
	d_set(d, *dir ? *rout : *rin, 1);
	if (!(pt->support & PSUP_IN))
		d_disable(d, *rin, 1);
	if (!(pt->support & PSUP_OUT))
		d_disable(d, *rout, 1);
}

static void build_filters(PD *p, int pan, const MioPort *pt)
{
	Dlg *d = p->d;
	char buf[8];
	int i, c, e, x0 = CX(14);

	dir_radios(p, pan, &p->f_in, &p->f_out, pt, &p->f_dir);
	d_str(d, pan, CX(2), 22, S(PD_SYSMSG));
	for (i = 0; i < 11; i++)
		p->sys[i] = d_check(d, pan, CX(2 + 15 * (i % 4)), 40 + 18 * (i / 4), S(sys_ids[i]), 0);
	d_str(d, pan, CX(2), 100, S(PD_CHMSG));
	for (c = 0; c < 16; c++) {
		sprintf(buf, "%d", c + 1);
		p->colh[c] = d_add(d, pan, G_STRING, OF_TOUCHEXIT, OS_NORMAL, (long)d_strdup(d, buf),
			x0 + CX(3 * c) + (c < 9 ? wchar / 2 : 0), 118, CX(c < 9 ? 1 : 2), hchar);
	}
	for (e = 0; e < NREMAP; e++) {
		p->rowh[e] = d_add(d, pan, G_STRING, OF_TOUCHEXIT, OS_NORMAL,
			(long)d_strdup(d, S(ev_long[e])), CX(2), 136 + e * hchar, CX(12), hchar);
		for (c = 0; c < 16; c++)
			p->cell[e][c] = d_cell(d, pan, x0 + CX(3 * c), 137 + e * hchar, CX(2), hchar - 2, 0);
	}
	p->f_clear = d_btn(d, pan, CX(2), 136 + NREMAP * hchar + 10, 0, S(PD_CLEAR), OF_EXIT);
	flt_load(p);
}

static void build_remap(PD *p, int pan, const MioPort *pt)
{
	Dlg *d = p->d;
	char buf[12];
	int c, e, x0 = CX(10), cw = CX(7);

	dir_radios(p, pan, &p->r_in, &p->r_out, pt, &p->r_dir);
	p->r_clear = d_btn(d, pan, d->t[0].ob_width - btnw(S(PD_RESETMAP)) - CX(2), 0,
		btnw(S(PD_RESETMAP)), S(PD_RESETMAP), OF_EXIT);
	for (e = 0; e < NREMAP; e++)
		d_str(d, pan, x0 + e * cw + (cw - CX(2) - CX((int)strlen(S(evs_ids[e])))) / 2, 20,
			S(evs_ids[e]));
	for (c = 0; c < 16; c++) {
		sprintf(buf, "%s %2d \003", S(PD_CHANNEL), c + 1);
		if (strlen(buf) > 9)
			sprintf(buf, "Ch %2d \003", c + 1);
		p->rrow[c] = d_add(d, pan, G_STRING, OF_TOUCHEXIT, OS_NORMAL, (long)d_strdup(d, buf),
			CX(1), 38 + c * hchar, CX(9), hchar);
		for (e = 0; e < NREMAP; e++) {
			p->rcell[c][e] = d_tcell(d, pan, x0 + e * cw, 38 + c * hchar, cw - CX(2), hchar,
				IDOT, OF_TOUCHEXIT);
			d->t[p->rcell[c][e]].ob_spec.tedinfo->te_thickness = 0;
		}
	}
	rmp_cells(p);
}

static void build_session(PD *p, int pan, const MioPort *pt, int lw)
{
	Dlg *d = p->d;
	char buf[80], ip[20];
	int g, ex = CX(lw + 3), nm = M.ethnamemax ? M.ethnamemax : NAMELEN;

	if (nm > 31)
		nm = 31;
	p->s_en = d_check(d, pan, CX(2), 0, S(SS_ENABLE), (pt->ethflags & ETHF_ENABLE) != 0);
	d_str(d, pan, CX(2), 24, S(SS_LOCAL));
	p->s_lname = d_edit(d, pan, ex, 24, pt->ethname, nm, "X");
	g = d_ibox(d, pan, CX(2), 52, CX(40), 2 * hchar + 4);
	p->s_resp = d_btn(d, g, 0, 0, CX(38), S(SS_RESPONDER), OF_RBUTTON);
	p->s_init = d_btn(d, g, 0, hchar + 4, CX(38), S(SS_INITIATOR), OF_RBUTTON);
	d_set(d, (pt->ethflags & ETHF_INITIATOR) ? p->s_init : p->s_resp, 1);
	g = d_ibox(d, pan, CX(6), 100, CX(40), hchar);
	p->s_byname = d_btn(d, g, 0, 0, CX(17), S(SS_BYNAME), OF_RBUTTON);
	p->s_byaddr = d_btn(d, g, CX(19), 0, CX(17), S(SS_BYADDR), OF_RBUTTON);
	d_set(d, (pt->ethflags & ETHF_BYNAME) ? p->s_byname : p->s_byaddr, 1);
	d_str(d, pan, CX(6), 128, S(SS_RNAME));
	p->s_rname = d_edit(d, pan, ex + CX(4), 128, pt->ethnamer, nm, "X");
	d_str(d, pan, CX(6), 152, S(SS_RIP));
	ip_fields(d, pan, ex + CX(4), 152, pt->ethipr, p->s_rip);
	d_str(d, pan, ex + CX(21), 152, S(SS_PORT));
	sprintf(buf, "%u", pt->ethportr);
	p->s_rport = d_edit(d, pan, ex + CX(27), 152, buf, 5, "9");
	if (pt->connect) {
		ip_str(pt->ethipx, ip);
		sprintf(buf, S(SS_CONN), pt->ethnamex, ip, (unsigned)pt->ethportx);
	} else {
		strcpy(buf, S(SS_NOCONN));
	}
	d_str(d, pan, CX(2), 188, buf);
	sprintf(buf, "UDP %u", pt->ethport);
	d_str(d, pan, CX(2), 208, buf);
}

static void build_selector(PD *p, int pan, int k, int x, const Selector *s, int title)
{
	Dlg *d = p->d;
	char buf[8];
	int g, c;

	d_str(d, pan, x, 0, S(title));
	p->sel_en[k] = d_check(d, pan, x, 20, S(SL_ENABLE), (s->flags & SEL_ENABLE) != 0);
	g = d_ibox(d, pan, x, 44, CX(28), 2 * hchar + 4);
	p->sel_pc[k] = d_btn(d, g, 0, 0, CX(26), S(SL_PC), OF_RBUTTON);
	p->sel_cc[k] = d_btn(d, g, 0, hchar + 4, CX(22), S(SL_CC), OF_RBUTTON);
	d_set(d, (s->flags & SEL_CC) ? p->sel_cc[k] : p->sel_pc[k], 1);
	sprintf(buf, "%d", s->cc);
	p->sel_ccnum[k] = d_edit(d, pan, x + CX(23), 44 + hchar + 4, buf, 3, "9");
	g = d_ibox(d, pan, x, 88, CX(28), hchar);
	p->sel_push[k] = d_btn(d, g, 0, 0, CX(13), S(SL_PUSH), OF_RBUTTON);
	p->sel_cont[k] = d_btn(d, g, CX(14), 0, CX(13), S(SL_CONT), OF_RBUTTON);
	d_set(d, (s->flags & SEL_CONT) ? p->sel_cont[k] : p->sel_push[k], 1);
	p->sel_inv[k] = d_check(d, pan, x, 110, S(SL_INVERT), (s->flags & SEL_INVERT) != 0);
	d_str(d, pan, x, 132, S(SL_RANGE));
	sprintf(buf, "%d", s->min);
	p->sel_min[k] = d_edit(d, pan, x, 150, buf, 3, "9");
	sprintf(buf, "%d", s->max);
	p->sel_max[k] = d_edit(d, pan, x + CX(5), 150, buf, 3, "9");
	sprintf(buf, "%d", s->on);
	p->sel_on[k] = d_edit(d, pan, x + CX(10), 150, buf, 3, "9");
	d_str(d, pan, x, 174, S(SL_CHANNELS));
	for (c = 0; c < 16; c++) {
		sprintf(buf, "%d", c + 1);
		p->sel_ch[k][c] = d_tcell(d, pan, x + CX(3 * (c % 8)) + 1, 192 + (c / 8) * (hchar + 2),
			CX(3) - 4, hchar, buf, OF_TOUCHEXIT);
		d->kind[p->sel_ch[k][c]] = K_CELL;
		d->link[p->sel_ch[k][c]] = (short)(1000 + k);
		d_set(d, p->sel_ch[k][c], (s->chmask >> c) & 1);
	}
}

static int read_selector(PD *p, int k, Selector *s)
{
	Dlg *d = p->d;
	int c, v[4];

	v[0] = numval(d, p->sel_ccnum[k]);
	v[1] = numval(d, p->sel_min[k]);
	v[2] = numval(d, p->sel_max[k]);
	v[3] = numval(d, p->sel_on[k]);
	for (c = 0; c < 4; c++)
		if (bad_number(v[c], 0, 127))
			return -1;
	s->flags = 0;
	if (d_on(d, p->sel_en[k]))
		s->flags |= SEL_ENABLE;
	if (d_on(d, p->sel_cc[k]))
		s->flags |= SEL_CC;
	if (d_on(d, p->sel_cont[k]))
		s->flags |= SEL_CONT;
	if (d_on(d, p->sel_inv[k]))
		s->flags |= SEL_INVERT;
	s->cc = (uint8_t)v[0];
	s->min = (uint8_t)v[1];
	s->max = (uint8_t)v[2];
	s->on = (uint8_t)v[3];
	s->chmask = 0;
	for (c = 0; c < 16; c++)
		if (d_on(d, p->sel_ch[k][c]))
			s->chmask |= (uint16_t)(1 << c);
	return 0;
}

static int read_port(PD *p)
{
	Dlg *d = p->d;
	MioPort *np = &p->np;
	uint8_t en = 0;
	uint32_t ip;
	int v;

	strncpy(np->namein, d_text(d, p->e_name), NAMELEN);
	trim(np->namein);
	if (d_on(d, p->c_sep)) {
		strncpy(np->nameout, d_text(d, p->e_nameout), NAMELEN);
		trim(np->nameout);
	} else {
		strcpy(np->nameout, np->namein);
	}
	if (p->e_usbd >= 0) {
		strncpy(np->usbdname, d_text(d, p->e_usbd), NAMELEN);
		trim(np->usbdname);
	}
	if (p->c_active >= 0)
		np->active = (uint8_t)d_on(d, p->c_active);
	if ((np->support & PSUP_IN) && d_on(d, p->c_in))
		en |= PSUP_IN;
	if ((np->support & PSUP_OUT) && d_on(d, p->c_out))
		en |= PSUP_OUT;
	if (p->c_rs >= 0 && d_on(d, p->c_rs))
		en |= PSUP_RUNSTAT;
	np->enable = en;
	flt_store(p);
	if (np->type == PT_ETH) {
		uint8_t f = 0;
		if (d_on(d, p->s_en))
			f |= ETHF_ENABLE;
		if (d_on(d, p->s_init))
			f |= ETHF_INITIATOR;
		if (d_on(d, p->s_byname))
			f |= ETHF_BYNAME;
		np->ethflags = f;
		strncpy(np->ethname, d_text(d, p->s_lname), NAMELEN);
		trim(np->ethname);
		strncpy(np->ethnamer, d_text(d, p->s_rname), NAMELEN);
		trim(np->ethnamer);
		if ((f & ETHF_INITIATOR) && !(f & ETHF_BYNAME)) {
			if (ip_read(d, p->s_rip, &ip))
				return -1;
			np->ethipr = ip;
			v = numval(d, p->s_rport);
			if (bad_number(v, 0, 65535))
				return -1;
			np->ethportr = (uint16_t)v;
		}
	}
	if (np->type == PT_CTRL) {
		if (read_selector(p, 0, &np->psel))
			return -1;
		if (p->nsel > 1 && read_selector(p, 1, &np->ssel))
			return -1;
	}
	return 0;
}

int dlg_port(int port, int tab)
{
	MioPort *pt = mio_port(&M, port);
	PD *p;
	Dlg *d;
	char title[80], lab[24];
	int W = 64, H = CY(23), r, i, lw, ty;
	int names[4];

	if (!pt)
		return 0;
	if (!pt->chloaded) {
		r = 0;
		prog_open(S(PD_CHLOADING), 0);
		for (i = 1; i <= 16 && !r; i++) {
			r = mio_load_channel(&M, port, i);
			prog_set(i, 16);
		}
		prog_close();
		if (r) {
			app_err(r);
			return 0;
		}
		pt->chloaded = 1;
	}
	p = (PD *)calloc(1, sizeof(PD));
	if (!p)
		return 0;
	p->np = *pt;
	mio_port_label(&M, pt, lab);
	sprintf(title, S(PD_TITLE), port, lab);
	if (pt->namein[0] && strcmp(pt->namein, lab)) {
		strcat(title, " - ");
		strncat(title, pt->namein, 30);
	}
	d = frame(W, H, title, 520, 220);
	if (!d) {
		free(p);
		ui_info(S(ER_MEM));
		return 0;
	}
	p->d = d;
	names[0] = PD_GENERAL;
	names[1] = PD_FILTERS;
	names[2] = PD_REMAP;
	p->ntabs = 3;
	if (pt->type == PT_ETH) {
		names[3] = PD_SESSION;
		p->ntabs = 4;
	} else if (pt->type == PT_CTRL) {
		names[3] = PD_SELECTOR;
		p->ntabs = 4;
	}
	for (i = 0; i < p->ntabs; i++)
		p->tabobj[i] = d_tab(d, 0, CX(2 + 15 * i), 22, CX(14), S(names[i]), 0);
	ty = 42;
	p->area = d_add(d, 0, G_BOX, OF_NONE, OS_NORMAL, 0x00001180L, 2, ty, CX(W) - 4, H - ty - hchar - 14);
	for (i = 0; i < p->ntabs; i++)
		p->panel[i] = d_ibox(d, p->area, 0, 2, CX(W) - 4, H - ty - hchar - 16);
	lw = max3((int)strlen(S(PD_NAME)), (int)strlen(S(PD_NAMEOUT)), (int)strlen(S(PD_USBDNAME)));
	lw = max3(lw, (int)strlen(S(PD_TYPE)), (int)strlen(S(PD_RESERVED)));
	build_general(p, p->panel[PT_GEN], pt, lw);
	build_filters(p, p->panel[PT_FLT], pt);
	build_remap(p, p->panel[PT_RMP], pt);
	if (pt->type == PT_ETH) {
		lw = max3((int)strlen(S(SS_LOCAL)), (int)strlen(S(SS_RNAME)), (int)strlen(S(SS_RIP)));
		build_session(p, p->panel[PT_EXTRA], pt, lw);
	} else if (pt->type == PT_CTRL) {
		p->nsel = M.scenemax > 1 ? 2 : 1;
		build_selector(p, p->panel[PT_EXTRA], 0, CX(2), &pt->psel, SL_PRESET);
		if (p->nsel > 1)
			build_selector(p, p->panel[PT_EXTRA], 1, CX(34), &pt->ssel, SL_SCENE);
		wrap_text(d, p->panel[PT_EXTRA], CX(2), 232, W - 4, S(SL_HINT), 2);
	}
	okcancel(d, &p->ok, &p->cancel, S(B_OK));
	if (tab < 0 || tab >= p->ntabs)
		tab = 0;
	show_panel(p, tab);
	for (;;) {
		r = d_run(d, port_cb, p);
		if (r != p->ok)
			break;
		if (read_port(p) == 0)
			break;
	}
	if (r != p->ok || !app_lockout_ok(pt, &p->np)) {
		d_free(d);
		free(p);
		return 0;
	}
	d_free(d);
	prog_open(S(PD_SENDING), 0);
	r = mio_port_commit(&M, pt, &p->np);
	prog_close();
	free(p);
	if (r) {
		app_err(r);
		if (online) {
			busy(1);
			mio_load_port(&M, port);
			mio_load_channels(&M, port);
			busy(0);
		}
	}
	return 1;
}


typedef struct {
	Dlg *d;
	int n, sel;
	int item[MAXPRESETS];
	int e_name, b_load, b_save, b_rename, b_close;
	int scene[16], nscene;
	int namew;
	char text[MAXPRESETS][NAMELEN + 8];
} PR;

static void pr_texts(PR *p)
{
	char name[32];
	int i;

	for (i = 0; i < p->n; i++) {
		sprintf(name, "%-24.24s", i + 1 == M.presetnum ? M.presetname : M.presetnames[i]);
		name[p->namew] = 0;
		sprintf(p->text[i], " %c %2d  %s", i + 1 == M.presetnum ? 3 : ' ', i + 1, name);
		p->d->t[p->item[i]].ob_spec.free_string = p->text[i];
	}
}

static void pr_select(PR *p, int i, int draw)
{
	int k;

	p->sel = i;
	for (k = 0; k < p->n; k++)
		d_set(p->d, p->item[k], k == i);
	d_settext(p->d, p->e_name, i + 1 == M.presetnum ? M.presetname : M.presetnames[i]);
	if (draw)
		d_draw(p->d, ROOT);
}

static void pr_refresh(PR *p)
{
	pr_texts(p);
	pr_select(p, p->sel, 0);
	d_draw(p->d, ROOT);
}

static int pr_load(PR *p)
{
	int r;

	if ((M.dirty_preset || M.dirty_global) && ui_msg(S(PR_DISCARD), S(PR_DISCARDB), 2) != 1)
		return 0;
	busy(1);
	r = mio_load_presetnum(&M, p->sel + 1);
	busy(0);
	if (r)
		app_err(r);
	return r;
}

static int pr_cb(Dlg *d, int obj, int dbl, void *u)
{
	PR *p = (PR *)u;
	char name[NAMELEN + 1], msg[200];
	int i, r = 0, was;

	if (obj == p->b_close)
		return obj;
	for (i = 0; i < p->n; i++)
		if (obj == p->item[i]) {
			if (i != p->sel)
				pr_select(p, i, 1);
			if (dbl) {
				pr_load(p);
				if (!online)
					return p->b_close;
				pr_refresh(p);
			}
			return 0;
		}
	for (i = 0; i < p->nscene; i++)
		if (obj == p->scene[i]) {
			busy(1);
			r = mio_set_scene(&M, i + 1);
			busy(0);
			if (r)
				app_err(r);
			return online ? 0 : p->b_close;
		}
	strncpy(name, d_text(d, p->e_name), NAMELEN);
	name[NAMELEN] = 0;
	trim(name);
	if (obj == p->b_load) {
		pr_load(p);
	} else if (obj == p->b_save) {
		if (p->sel + 1 != M.presetnum) {
			sprintf(msg, S(PR_OVERWRITE), p->sel + 1, M.presetnames[p->sel]);
			if (ui_msg(msg, S(B_YESNO), 1) != 1)
				return 0;
		}
		busy(1);
		if (strcmp(name, M.presetname))
			r = mio_set_presetname(&M, name);
		if (!r)
			r = mio_save(&M, p->sel + 1);
		busy(0);
		if (r)
			app_err(r);
	} else if (obj == p->b_rename) {
		was = M.dirty_preset;
		busy(1);
		if (M.shadowmax >= 1) {
			r = mio_rename_preset(&M, p->sel + 1, name);
			if (!r && p->sel + 1 == M.presetnum) {
				r = mio_set_presetname(&M, name);
				M.dirty_preset = was;
			}
		} else if (p->sel + 1 == M.presetnum) {
			r = mio_set_presetname(&M, name);
		} else {
			busy(0);
			ui_info(S(PR_NORENAME));
			return 0;
		}
		busy(0);
		if (r)
			app_err(r);
	}
	if (!online)
		return p->b_close;
	pr_refresh(p);
	return 0;
}

void dlg_presets(void)
{
	PR *p = (PR *)calloc(1, sizeof(PR));
	Dlg *d;
	int W, rows, cols, i, y, x, H, nm, hint = 1, fixed, step;

	if (!p)
		return;
	p->n = M.presetmax;
	if (p->n > MAXPRESETS)
		p->n = MAXPRESETS;
	p->nscene = M.scenemax > 1 ? (M.scenemax > 16 ? 16 : M.scenemax) : 0;
	for (;;) {
		fixed = 28 + 12 + 24 + (hint ? 3 * hchar + 8 : 0) + (p->nscene ? 28 : 0) + hchar + 20;
		for (cols = p->n > 12 ? 2 : 1; cols < 3; cols++)
			if (fixed + (p->n + cols - 1) / cols * hchar <= desk_h - 8)
				break;
		rows = (p->n + cols - 1) / cols;
		if (fixed + rows * hchar <= desk_h - 8 || !hint)
			break;
		hint = 0;
	}
	if (cols == 3) {
		W = 78;
		step = 25;
		p->namew = 16;
	} else {
		W = cols == 2 ? 72 : 56;
		step = 35;
		p->namew = 24;
	}
	H = fixed + rows * hchar;
	d = frame(W, H, S(PR_TITLE), 140, 4);
	if (!d) {
		free(p);
		return;
	}
	p->d = d;
	for (i = 0; i < p->n; i++) {
		x = CX(2) + (i / rows) * CX(step);
		y = 28 + (i % rows) * hchar;
		p->item[i] = d_add(d, 0, G_STRING, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT,
			OS_NORMAL, (long)"", x, y, CX(step - 2), hchar);
	}
	y = 28 + rows * hchar + 12;
	d_str(d, 0, CX(2), y, S(PR_NAME));
	nm = M.presetnamemax ? M.presetnamemax : 24;
	if (nm > 30)
		nm = 30;
	p->e_name = d_edit(d, 0, CX(4 + (int)strlen(S(PR_NAME))), y, "", nm, "X");
	y += 24;
	if (hint) {
		wrap_text(d, 0, CX(2), y, W - 4, S(PR_HINT), 3);
		y += 3 * hchar + 8;
	}
	if (p->nscene) {
		int g;
		d_str(d, 0, CX(2), y, S(PR_SCENE));
		g = d_ibox(d, 0, CX(4 + (int)strlen(S(PR_SCENE))), y, CX(4 * p->nscene), hchar);
		for (i = 0; i < p->nscene; i++) {
			char buf[4];
			sprintf(buf, "%d", i + 1);
			p->scene[i] = d_btn(d, g, CX(4 * i), 0, CX(3), buf, OF_RBUTTON | OF_TOUCHEXIT);
			d->kind[p->scene[i]] = K_NONE;
			d_set(d, p->scene[i], i + 1 == M.scenenum);
		}
		y += 28;
	}
	x = CX(2);
	p->b_load = d_btn(d, 0, x, y, btnw(S(PR_LOAD)), S(PR_LOAD), OF_EXIT);
	x += btnw(S(PR_LOAD)) + CX(2);
	p->b_save = d_btn(d, 0, x, y, btnw(S(PR_SAVE)), S(PR_SAVE), OF_EXIT);
	x += btnw(S(PR_SAVE)) + CX(2);
	p->b_rename = d_btn(d, 0, x, y, btnw(S(PR_RENAME)), S(PR_RENAME), OF_EXIT);
	p->b_close = d_btn(d, 0, CX(W - 2) - btnw(S(B_CLOSE)), y, btnw(S(B_CLOSE)), S(B_CLOSE),
		OF_EXIT | OF_DEFAULT);
	d->cancel = p->b_close;
	p->sel = M.presetnum >= 1 && M.presetnum <= p->n ? M.presetnum - 1 : 0;
	pr_texts(p);
	pr_select(p, p->sel, 0);
	d->edit = p->e_name;
	d_run(d, pr_cb, p);
	d_free(d);
	free(p);
	app_changed();
}


void dlg_device(void)
{
	static const int labels[] = { DV_MODEL, DV_MFG, DV_SERIAL, DV_FW, DV_HW, DV_CONN, DV_PORTS,
		DV_PRESETS, DV_MODE, DV_SIZES, DV_NAME };
	char val[11][120], lab[24];
	Dlg *d;
	int W = 66, H, i, lw = 0, ok, cancel, e_name, r, nm;
	MioPort *mp = mio_port(&M, M.myport[0]);

	for (i = 0; i < 11; i++)
		if ((int)strlen(S(labels[i])) > lw)
			lw = (int)strlen(S(labels[i]));
	if (M.modelno[0] && strcmp(M.modelno, M.product))
		sprintf(val[0], "%s (%s)", M.product, M.modelno);
	else
		strcpy(val[0], M.product);
	strcpy(val[1], M.mfg);
	strcpy(val[2], M.serialstr);
	sprintf(val[3], "%d.%d.%d", M.fw[0], M.fw[1], M.fw[2]);
	if (M.fw[3])
		sprintf(val[3] + strlen(val[3]), "b%d", M.fw[3]);
	sprintf(val[4], "%d.%d", M.hwver[0], M.hwver[1]);
	if (mp) {
		mio_port_label(&M, mp, lab);
		sprintf(val[5], "%s (MIDI port %d)%s", lab, M.myport[0], demo ? " - DEMO" : "");
	} else {
		strcpy(val[5], demo ? "DEMO" : "?");
	}
	sprintf(val[6], S(DV_PORTSFMT), M.ndin, M.nusbd, M.nusbh, M.neth, M.nctrl);
	sprintf(val[7], "%d", M.presetmax);
	strcpy(val[8], S(M.opmode ? DV_APP : DV_BOOT));
	sprintf(val[9], S(DV_SIZESFMT), M.devinmax, M.devoutmax);
	H = 28 + 11 * 20 + 16 + hchar + 16;
	d = frame(W, H, S(DV_TITLE), 40, 4);
	if (!d)
		return;
	for (i = 0; i < 10; i++) {
		d_str(d, 0, CX(2), 28 + i * 20, S(labels[i]));
		val[i][W - lw - 6] = 0;
		d_str(d, 0, CX(lw + 4), 28 + i * 20, val[i]);
	}
	d_str(d, 0, CX(2), 28 + 10 * 20 + 6, S(DV_NAME));
	nm = M.devnamemax ? M.devnamemax : 31;
	if (nm > W - lw - 6)
		nm = W - lw - 6;
	e_name = d_edit(d, 0, CX(lw + 4), 28 + 10 * 20 + 6, M.devname, nm, "X");
	if (!mio_writable(&M, DC_DEVINFO, DI_DEVNAME))
		d_disable(d, e_name, 1);
	okcancel(d, &ok, &cancel, S(B_OK));
	r = d_run(d, NULL, NULL);
	if (r == ok) {
		char name[NAMELEN + 1];
		strncpy(name, d_text(d, e_name), NAMELEN);
		name[NAMELEN] = 0;
		trim(name);
		if (strcmp(name, M.devname)) {
			busy(1);
			r = mio_set_devname(&M, name);
			busy(0);
			if (r)
				app_err(r);
		}
	}
	d_free(d);
	app_changed();
}


void dlg_network(void)
{
	MioHw *h = &M.hw[HWT_ETH][0];
	Dlg *d;
	char buf[80], ip[3][20];
	int W = 72, H, ok, cancel, r, i, lw, ex, g, rdhcp, rstatic, ipo[3][4], e_cnt, y;
	uint32_t nip[3];
	int cnt;

	lw = max3((int)strlen(S(NW_MAC)), (int)strlen(S(NW_LINK)), (int)strlen(S(NW_CURRENT)));
	lw = max3(lw, (int)strlen(S(NW_BONJOUR)), (int)strlen(S(NW_SESSIONS)));
	ex = CX(lw + 4);
	H = 28 + 4 * 20 + 12 + 2 * 20 + 3 * 20 + 16 + 20 + 2 * hchar + 12 + hchar + 16;
	d = frame(W, H, S(NW_TITLE), 70, 20);
	if (!d)
		return;
	y = 28;
	d_str(d, 0, CX(2), y, S(NW_MAC));
	sprintf(buf, "%02X:%02X:%02X:%02X:%02X:%02X", h->mac[0], h->mac[1], h->mac[2], h->mac[3],
		h->mac[4], h->mac[5]);
	d_str(d, 0, ex, y, buf);
	y += 20;
	d_str(d, 0, CX(2), y, S(NW_LINK));
	d_str(d, 0, ex, y, S(h->ethconnect ? NW_UP : NW_DOWN));
	y += 20;
	for (i = 0; i < 3; i++)
		ip_str(h->curip[i], ip[i]);
	d_str(d, 0, CX(2), y, S(NW_CURRENT));
	sprintf(buf, "%s / %s / %s", ip[0], ip[1], ip[2]);
	d_str(d, 0, ex, y, buf);
	y += 20;
	d_str(d, 0, CX(2), y, S(NW_BONJOUR));
	d_str(d, 0, ex, y, h->ethdevname[0] ? h->ethdevname : "-");
	y += 32;
	g = d_ibox(d, 0, CX(2), y, CX(W - 4), 2 * 20);
	rdhcp = d_btn(d, g, 0, 0, CX(34), S(NW_DHCP), OF_RBUTTON);
	rstatic = d_btn(d, g, 0, 20, CX(12), S(NW_STATIC), OF_RBUTTON);
	d_set(d, h->ipmode ? rdhcp : rstatic, 1);
	y += 44;
	for (i = 0; i < 3; i++) {
		static const int lab[3] = { NW_IP, NW_MASK, NW_GW };
		d_str(d, 0, CX(6), y + i * 20, S(lab[i]));
		ip_fields(d, 0, CX(22), y + i * 20, h->staticip[i], ipo[i]);
	}
	y += 3 * 20 + 16;
	d_str(d, 0, CX(2), y, S(NW_SESSIONS));
	sprintf(buf, "%d", h->ethcount);
	e_cnt = d_edit(d, 0, ex, y, buf, 2, "9");
	sprintf(buf, S(NW_OF), h->ethmax);
	d_str(d, 0, ex + CX(3), y, buf);
	if (!mio_writable(&M, DC_HWINFO, HW_ETHPORTCOUNT))
		d_disable(d, e_cnt, 1);
	y += 24;
	wrap_text(d, 0, CX(2), y, W - 4, S(NW_EDIT), 2);
	okcancel(d, &ok, &cancel, S(B_OK));
	for (;;) {
		r = d_run(d, NULL, NULL);
		if (r != ok)
			break;
		if (d_on(d, rstatic)) {
			if (ip_read(d, ipo[0], &nip[0]) || ip_read(d, ipo[1], &nip[1])
					|| ip_read(d, ipo[2], &nip[2]))
				continue;
		}
		cnt = numval(d, e_cnt);
		if (bad_number(cnt, 1, h->ethmax ? h->ethmax : 1))
			continue;
		break;
	}
	if (r == ok) {
		int dyn = d_on(d, rdhcp);
		busy(1);
		r = mio_set_network(&M, 1, dyn, dyn ? NULL : nip);
		if (!r && cnt != h->ethcount) {
			uint8_t v = (uint8_t)cnt;
			r = mio_hw_set(&M, HWT_ETH, 1, HW_ETHPORTCOUNT, &v, 1);
		}
		busy(0);
		if (r)
			app_err(r);
		d_free(d);
		app_changed();
		app_reboot_prompt();
		return;
	}
	d_free(d);
}


typedef struct {
	Dlg *d;
	int ndev, devid[MAXUHM], devobj[MAXUHM];
	int nport, portno[MAXPORTS], portobj[MAXPORTS];
	char devtext[MAXUHM][40], porttext[MAXPORTS][40];
	int e_pnum, b_res, b_rel, ok, cancel;
	int lst_dev, lst_port;
} UH;

static void uh_texts(UH *u)
{
	char lab[24], st[40];
	int i;

	for (i = 0; i < u->ndev; i++) {
		UsbDev *ud = &M.uhm[0][u->devid[i] - 1];
		char io[24];
		sprintf(io, S(UH_INOUT), ud->nin, ud->nout);
		sprintf(u->devtext[i], " %-18.18s %s", ud->pname, io);
		u->d->t[u->devobj[i]].ob_spec.free_string = u->devtext[i];
	}
	for (i = 0; i < u->nport; i++) {
		MioPort *pt = mio_port(&M, u->portno[i]);
		mio_port_label(&M, pt, lab);
		if (pt->uhreserve)
			snprintf(st, sizeof(st), S(pt->uh.ident ? UH_RES : UH_RESOFF), pt->uhr.pname);
		else if (pt->uh.ident)
			snprintf(st, sizeof(st), S(UH_AUTO), pt->uh.pname);
		else
			snprintf(st, sizeof(st), "%s", S(UH_FREE));
		sprintf(u->porttext[i], " %-8s %-.28s", lab, st);
		u->d->t[u->portobj[i]].ob_spec.free_string = u->porttext[i];
	}
}

static int uh_sel(Dlg *d, const int *objs, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (d_on(d, objs[i]))
			return i;
	return -1;
}

static int uh_cb(Dlg *d, int obj, int dbl, void *uu)
{
	UH *u = (UH *)uu;
	int di, pi, r, pn;
	MioPort *pt;

	(void)dbl;
	if (obj == u->ok || obj == u->cancel)
		return obj;
	if (obj != u->b_res && obj != u->b_rel)
		return 0;
	pi = uh_sel(d, u->portobj, u->nport);
	di = uh_sel(d, u->devobj, u->ndev);
	if (pi < 0 || (obj == u->b_res && di < 0)) {
		ui_info(S(UH_PICK));
		return 0;
	}
	pt = mio_port(&M, u->portno[pi]);
	if (obj == u->b_res) {
		if (pt->uhreserve) {
			ui_info(S(UH_ISRES));
			return 0;
		}
		pn = numval(d, u->e_pnum);
		if (bad_number(pn, 1, 16))
			return 0;
		busy(1);
		r = mio_usbh_reserve(&M, u->portno[pi], 1, u->devid[di], pn);
		busy(0);
	} else {
		if (!pt->uhreserve) {
			ui_info(S(UH_NOTRES));
			return 0;
		}
		busy(1);
		r = mio_usbh_release(&M, u->portno[pi]);
		busy(0);
	}
	if (r)
		app_err(r);
	if (!online)
		return u->cancel;
	uh_texts(u);
	d_draw(d, ROOT);
	return 0;
}

void dlg_usbhost(void)
{
	UH *u = (UH *)calloc(1, sizeof(UH));
	MioHw *h = &M.hw[HWT_USBH][0];
	Dlg *d;
	char buf[40];
	int W = 76, H = CY(24), p, i, y, x, e_cnt, e_multi, c_route, r, cnt, mm, lr;

	if (!u)
		return;
	if (H > desk_h - 8)
		H = desk_h - 8;
	busy(1);
	mio_load_hw(&M);
	busy(0);
	for (i = 1; i <= h->uhcount && i <= MAXUHM; i++)
		if (M.uhm[0][i - 1].ident)
			u->devid[u->ndev++] = i;
	for (p = 1; p <= M.nports; p++) {
		MioPort *pt = mio_port(&M, p);
		if (pt->type == PT_USBH && pt->active && u->nport < 16)
			u->portno[u->nport++] = p;
	}
	d = frame(W, H, S(UH_TITLE), 90, 8);
	if (!d) {
		free(u);
		return;
	}
	u->d = d;
	d_str(d, 0, CX(2), 24, S(UH_DEVICES));
	d_str(d, 0, CX(38), 24, S(UH_PORTS));
	u->lst_dev = d_box(d, 0, CX(2), 44, CX(34), 16 * hchar + 2);
	u->lst_port = d_box(d, 0, CX(38), 44, CX(36), 16 * hchar + 2);
	for (i = 0; i < u->ndev; i++)
		u->devobj[i] = d_add(d, u->lst_dev, G_STRING, OF_SELECTABLE | OF_RBUTTON, OS_NORMAL,
			(long)"", 1, 1 + i * hchar, CX(34) - 2, hchar);
	if (!u->ndev)
		d_str(d, u->lst_dev, CX(1), 1, S(UH_NODEV));
	for (i = 0; i < u->nport; i++)
		u->portobj[i] = d_add(d, u->lst_port, G_STRING, OF_SELECTABLE | OF_RBUTTON, OS_NORMAL,
			(long)"", 1, 1 + i * hchar, CX(36) - 2, hchar);
	uh_texts(u);
	y = 44 + 16 * hchar + 10;
	d_str(d, 0, CX(2), y, S(UH_DEVPORT));
	x = CX(3 + (int)strlen(S(UH_DEVPORT)));
	u->e_pnum = d_edit(d, 0, x, y, "1", 2, "9");
	x += CX(5);
	u->b_res = d_btn(d, 0, x, y, btnw(S(UH_RESERVE)), S(UH_RESERVE), OF_EXIT);
	x += btnw(S(UH_RESERVE)) + CX(2);
	u->b_rel = d_btn(d, 0, x, y, btnw(S(UH_RELEASE)), S(UH_RELEASE), OF_EXIT);
	y += 22;
	d_str(d, 0, CX(2), y, S(UH_COUNT));
	x = CX(3 + (int)strlen(S(UH_COUNT)));
	sprintf(buf, "%d", h->uhcount);
	e_cnt = d_edit(d, 0, x, y, buf, 2, "9");
	sprintf(buf, S(NW_OF), h->uhmax);
	d_str(d, 0, x + CX(3), y, buf);
	x += CX(6 + (int)strlen(buf));
	d_str(d, 0, x, y, S(UH_MULTIMAX));
	x += CX(1 + (int)strlen(S(UH_MULTIMAX)));
	sprintf(buf, "%d", h->uhmultimax);
	e_multi = d_edit(d, 0, x, y, buf, 2, "9");
	if (!mio_writable(&M, DC_HWINFO, HW_USBHPORTCOUNT))
		d_disable(d, e_cnt, 1);
	if (!mio_writable(&M, DC_HWINFO, HW_USBHMULTIMAX))
		d_disable(d, e_multi, 1);
	c_route = d_check(d, 0, CX(2), H - hchar - 8, S(UH_MULTIROUTE), h->uhmultiroute);
	if (!mio_writable(&M, DC_HWINFO, HW_USBHMULTIROUTE))
		d_disable(d, c_route, 1);
	okcancel(d, &u->ok, &u->cancel, S(B_OK));
	for (;;) {
		r = d_run(d, uh_cb, u);
		if (r != u->ok)
			break;
		cnt = numval(d, e_cnt);
		mm = numval(d, e_multi);
		if (bad_number(cnt, 1, h->uhmax ? h->uhmax : 1) || bad_number(mm, 1, cnt))
			continue;
		break;
	}
	if (r == u->ok) {
		uint8_t v;
		lr = d_on(d, c_route);
		r = 0;
		busy(1);
		if (cnt != h->uhcount) {
			v = (uint8_t)cnt;
			r = mio_hw_set(&M, HWT_USBH, 1, HW_USBHPORTCOUNT, &v, 1);
		}
		if (!r && mm != h->uhmultimax) {
			v = (uint8_t)mm;
			r = mio_hw_set(&M, HWT_USBH, 1, HW_USBHMULTIMAX, &v, 1);
		}
		if (!r && lr != h->uhmultiroute) {
			v = (uint8_t)lr;
			r = mio_hw_set(&M, HWT_USBH, 1, HW_USBHMULTIROUTE, &v, 1);
		}
		busy(0);
		if (r)
			app_err(r);
	}
	d_free(d);
	free(u);
	app_changed();
	app_reboot_prompt();
}


void dlg_usbdev(void)
{
	MioHw *h = &M.hw[HWT_USBD][0];
	Dlg *d;
	char buf[40];
	int W = 56, H = 28 + 4 * 22 + 16 + hchar + 16, ok, cancel, e_name, e_cnt, r, cnt, lw, nm, y;

	busy(1);
	mio_load_hw(&M);
	busy(0);
	d = frame(W, H, S(UD_TITLE), 20, 6);
	if (!d)
		return;
	lw = max3((int)strlen(S(PD_NAME)), (int)strlen(S(UD_PORTS)), 0);
	y = 28;
	d_str(d, 0, CX(2), y, S(PD_NAME));
	nm = M.hwnamemax ? M.hwnamemax : 20;
	if (nm > 30)
		nm = 30;
	e_name = d_edit(d, 0, CX(lw + 4), y, h->name, nm, "X");
	if (!mio_writable(&M, DC_HWINFO, HW_NAME))
		d_disable(d, e_name, 1);
	y += 22;
	d_str(d, 0, CX(2), y, S(h->usbdconnect ? UD_CONNECTED : UD_NOTCONN));
	y += 22;
	d_str(d, 0, CX(2), y, S((h->usbdflags & 2) ? UD_SPEED : UD_FULL));
	y += 22;
	d_str(d, 0, CX(2), y, S(UD_PORTS));
	sprintf(buf, "%d", h->usbdcount);
	e_cnt = d_edit(d, 0, CX(lw + 4), y, buf, 2, "9");
	sprintf(buf, S(NW_OF), h->usbdmax);
	d_str(d, 0, CX(lw + 7), y, buf);
	if (!mio_writable(&M, DC_HWINFO, HW_USBDPORTCOUNT))
		d_disable(d, e_cnt, 1);
	okcancel(d, &ok, &cancel, S(B_OK));
	for (;;) {
		r = d_run(d, NULL, NULL);
		if (r != ok)
			break;
		cnt = numval(d, e_cnt);
		if (!bad_number(cnt, 1, h->usbdmax ? h->usbdmax : 1))
			break;
	}
	if (r == ok) {
		char name[NAMELEN + 1];
		strncpy(name, d_text(d, e_name), NAMELEN);
		name[NAMELEN] = 0;
		trim(name);
		r = 0;
		busy(1);
		if (strcmp(name, h->name))
			r = mio_hw_setname(&M, HWT_USBD, 1, name);
		if (!r && cnt != h->usbdcount) {
			uint8_t v = (uint8_t)cnt;
			r = mio_hw_set(&M, HWT_USBD, 1, HW_USBDPORTCOUNT, &v, 1);
		}
		busy(0);
		if (r)
			app_err(r);
		d_free(d);
		app_changed();
		app_reboot_prompt();
		return;
	}
	d_free(d);
}


void dlg_reset(void)
{
	static const int labels[6] = { RS_ENABLE, RS_ROUTES, RS_IN, RS_OUT, RS_USBH, RS_ETH };
	Dlg *d;
	int W = 56, H = 28 + 6 * 20 + 12 + 2 * hchar + 12 + hchar + 16, c[6], i, ok, cancel, r;
	uint8_t f1 = 0, f2 = 0;

	d = frame(W, H, S(RS_TITLE), 24, 10);
	if (!d)
		return;
	for (i = 0; i < 6; i++)
		c[i] = d_check(d, 0, CX(2), 28 + i * 20, S(labels[i]), 0);
	wrap_text(d, 0, CX(2), 28 + 6 * 20 + 12, W - 4, S(RS_HINT), 2);
	okcancel(d, &ok, &cancel, S(RS_DO));
	r = d_run(d, NULL, NULL);
	if (r == ok) {
		if (d_on(d, c[0]))
			f1 |= SGR1_PORTS_ON;
		if (d_on(d, c[1]))
			f1 |= SGR1_NOROUTES;
		if (d_on(d, c[2]))
			f1 |= SGR1_NOINPROC;
		if (d_on(d, c[3]))
			f1 |= SGR1_NOOUTPROC;
		if (d_on(d, c[4]))
			f2 |= SGR2_USBH;
		if (d_on(d, c[5]))
			f2 |= SGR2_ETH;
	}
	d_free(d);
	if (r != ok)
		return;
	if (!f1 && !f2) {
		ui_info(S(RS_NOTHING));
		return;
	}
	prog_open(S(PG_WORKING), 0);
	r = mio_setgroup_reset(&M, f1, f2);
	prog_close();
	if (r)
		app_err(r);
	app_changed();
}


static int fsel(char *out, const char *title, const char *defname)
{
	static char path[128];
	char name[16];
	short button = 0;
	char *bs;

	if (!path[0]) {
		cur_dir(path);
		strcat(path, "*.SYX");
	}
	strcpy(name, defname);
	if (aes_global[0] >= 0x0140)
		fsel_exinput(path, name, &button, (char *)title);
	else
		fsel_input(path, name, &button);
	if (ui_idle && !depth_open())
		ui_idle();
	if (!button || !name[0])
		return 0;
	strcpy(out, path);
	bs = strrchr(out, '\\');
	if (bs)
		bs[1] = 0;
	else
		out[0] = 0;
	strcat(out, name);
	return 1;
}

typedef struct {
	long fh;
	long bytes;
	int chap, nchap;
} BkCtx;

static int bk_sink(void *u, const uint8_t *sx, int n)
{
	BkCtx *b = (BkCtx *)u;

	if (Fwrite((short)b->fh, n, sx) != n)
		return -1;
	b->bytes += n;
	return 0;
}

static void bk_progress(void *u, int done, int total)
{
	char buf[64];

	(void)u;
	sprintf(buf, S(BK_RUN), done, total);
	prog_text(buf);
	prog_set(done, total);
}

void dlg_backup(void)
{
	Dlg *d;
	char buf[80], file[160], defname[16];
	int W = 58, H = 28 + 20 + 4 * 20 + 16 + hchar + 16, g, o[4], e_pre, ok, cancel, r, i, what, pre;
	BkCtx b;

	if (M.dirty_preset || M.dirty_global) {
		int c = ui_msg(S(BK_UNSAVED), S(BK_UNSAVEDB), 1);
		if (c == 3 || c == 0)
			return;
		if (c == 1) {
			busy(1);
			r = mio_save(&M, M.presetnum ? M.presetnum : 1);
			busy(0);
			if (r) {
				app_err(r);
				return;
			}
			app_changed();
		}
	}
	d = frame(W, H, S(BK_TITLE), 20, 4);
	if (!d)
		return;
	d_str(d, 0, CX(2), 28, S(BK_WHAT));
	g = d_ibox(d, 0, CX(2), 48, CX(W - 4), 4 * 20);
	o[0] = d_btn(d, g, 0, 0, CX(50), S(BK_ALL), OF_RBUTTON);
	o[1] = d_btn(d, g, 0, 20, CX(24), S(BK_PRESETS), OF_RBUTTON);
	o[2] = d_btn(d, g, 0, 40, CX(30), S(BK_GLOBAL), OF_RBUTTON);
	o[3] = d_btn(d, g, 0, 60, CX(18), S(BK_ONE), OF_RBUTTON);
	d_set(d, o[0], 1);
	sprintf(buf, "%d", M.presetnum ? M.presetnum : 1);
	e_pre = d_edit(d, 0, CX(22), 48 + 60, buf, 2, "9");
	for (i = 0; i < 4; i++) {
		static const uint8_t br[4] = { BR_ALL, BR_PRESETALL, BR_GLOBAL, BR_PRESET };
		if (!mio_cmdok(&M, CMD_BULKREQ, br[i]))
			d_disable(d, o[i], 1);
	}
	okcancel(d, &ok, &cancel, S(BK_GO));
	for (;;) {
		r = d_run(d, NULL, NULL);
		if (r != ok)
			break;
		pre = numval(d, e_pre);
		if (!d_on(d, o[3]) || !bad_number(pre, 1, M.presetmax))
			break;
	}
	what = d_on(d, o[0]) ? BR_ALL : d_on(d, o[1]) ? BR_PRESETALL : d_on(d, o[2]) ? BR_GLOBAL : BR_PRESET;
	d_free(d);
	if (r != ok)
		return;
	sprintf(defname, "%.8s.SYX", mio_model(M.pid));
	for (i = 0; defname[i]; i++)
		if (defname[i] >= 'a' && defname[i] <= 'z')
			defname[i] = (char)(defname[i] - 32);
	if (!fsel(file, S(BK_FSEL), defname))
		return;
	memset(&b, 0, sizeof(b));
	b.fh = Fcreate(file, 0);
	if (b.fh < 0) {
		snprintf(buf, sizeof(buf), S(ER_WRITE), file);
		ui_info(buf);
		return;
	}
	prog_open(S(BK_TITLE), 1);
	prog_text("");
	r = mio_backup(&M, (uint8_t)what, (uint8_t)pre, bk_sink, &b, bk_progress, app_abort, NULL);
	prog_close();
	Fclose((short)b.fh);
	if (r) {
		Fdelete(file);
		app_err(r);
		return;
	}
	{
		char *bs = strrchr(file, '\\');
		sprintf(buf, S(BK_DONE), bs ? bs + 1 : file, b.bytes);
		ui_info(buf);
	}
}

typedef struct {
	const uint8_t *buf;
	long len, pos;
} RsCtx;

static int rs_next(const uint8_t *buf, long len, long *pos, long *start)
{
	long p = *pos, s;

	while (p < len && buf[p] != 0xF0)
		p++;
	if (p >= len)
		return 0;
	s = p;
	while (p < len && buf[p] != 0xF7)
		p++;
	if (p >= len)
		return -1;
	*start = s;
	*pos = p + 1;
	return (int)(p + 1 - s);
}

static int rs_source(void *u, uint8_t *out, int cap)
{
	RsCtx *c = (RsCtx *)u;
	long start;
	int n = rs_next(c->buf, c->len, &c->pos, &start);

	if (n <= 0)
		return n;
	if (n > cap)
		return -1;
	memcpy(out, c->buf + start, (size_t)n);
	return n;
}

static void rs_progress(void *u, int done, int total)
{
	char buf[64];

	(void)u;
	sprintf(buf, S(RE_RUN), done, total);
	prog_text(buf);
	prog_set(done, total);
}

void dlg_restore(void)
{
	char file[160], buf[320], ser[16];
	uint8_t *data, ptype, fw[4], nchap = 0;
	uint16_t pid = 0;
	uint32_t seq, serial = 0;
	long len, pos = 0, start;
	int n, count = 0, first = 1, r, bad = 0;
	RsCtx c;

	if (!fsel(file, S(RE_FSEL), ""))
		return;
	data = file_read_all(file, &len);
	if (!data) {
		sprintf(buf, S(ER_READ), file);
		ui_info(buf);
		return;
	}
	while ((n = rs_next(data, len, &pos, &start)) > 0) {
		if (bulk_info(data + start, n, &ptype, &seq, first ? &pid : NULL,
				first ? &serial : NULL, fw, first ? &nchap : NULL)) {
			bad = 1;
			break;
		}
		if (first && ptype != BP_START) {
			bad = 1;
			break;
		}
		first = 0;
		count++;
	}
	if (n < 0 || bad || !count) {
		file_free(data);
		ui_info(S(RE_BADFILE));
		return;
	}
	if (serial == SIM_SERIAL && !demo) {
		file_free(data);
		ui_info(S(RE_DEMO));
		return;
	}
	if (pid != M.pid) {
		sprintf(buf, S(RE_OTHERMODEL), mio_model(pid), mio_model(M.pid));
		if (ui_msg(buf, S(RE_DO), 2) != 1) {
			file_free(data);
			return;
		}
	} else if (serial != M.serial) {
		if (ui_msg(S(RE_OTHERDEV), S(RE_DO), 2) != 1) {
			file_free(data);
			return;
		}
	}
	sprintf(ser, "%lX", (unsigned long)serial);
	{
		char *bs = strrchr(file, '\\');
		sprintf(buf, S(RE_CONFIRM), bs ? bs + 1 : file, count, nchap, mio_model(pid), ser);
	}
	if (ui_msg(buf, S(RE_DO), 2) != 1) {
		file_free(data);
		return;
	}
	c.buf = data;
	c.len = len;
	c.pos = 0;
	prog_open(S(RE_FSEL), 1);
	prog_text("");
	r = mio_restore(&M, rs_source, &c, count, rs_progress, app_abort, NULL);
	prog_close();
	file_free(data);
	if (r) {
		app_err(r);
		return;
	}
	ui_info(S(RE_DONE));
	app_reload();
}


void dlg_about(void)
{
	static const int lines[4] = { AB_LINE1, AB_LINE2, AB_LINE3, AB_LINE4 };
	Dlg *d;
	int W = 62, H = 28 + 6 * 20 + hchar + 16, i, ok, cancel;
	char buf[40];

	d = frame(W, H, S(AB_TITLE), 16, 2);
	if (!d)
		return;
	sprintf(buf, "MioST %s", VERSION);
	d_str(d, 0, CX(2), 28, buf);
	for (i = 0; i < 4; i++)
		d_str(d, 0, CX(2), 56 + i * 20, S(lines[i]));
	okcancel(d, &ok, &cancel, S(B_OK));
	d_hide(d, cancel, 1);
	d->cancel = ok;
	d_run(d, NULL, NULL);
	d_free(d);
}
