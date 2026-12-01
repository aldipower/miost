#include <stdlib.h>
#include <string.h>
#include <gem.h>
#include "ui.h"
#include "lang.h"

short vh;
short wchar, hchar, wbox, hbox;
short swchar = 8, shchar = 8;
short desk_x, desk_y, desk_w, desk_h;
short ap_id;
void (*ui_idle)(void);
OBJECT *ui_menu;

#define COL_WHITE_BOX 0x11F0L

Dlg *d_new(int maxobj, int maxted, int w, int h)
{
	Dlg *d = (Dlg *)calloc(1, sizeof(Dlg));

	if (!d)
		return NULL;
	d->cap = maxobj;
	d->capted = maxted > 0 ? maxted : 1;
	d->capmem = maxobj + maxted * 3 + 8;
	d->t = (OBJECT *)calloc((size_t)maxobj, sizeof(OBJECT));
	d->ted = (TEDINFO *)calloc((size_t)d->capted, sizeof(TEDINFO));
	d->kind = (unsigned char *)calloc((size_t)maxobj, 1);
	d->link = (short *)calloc((size_t)maxobj, sizeof(short));
	d->mem = (char **)calloc((size_t)d->capmem, sizeof(char *));
	if (!d->t || !d->ted || !d->kind || !d->link || !d->mem) {
		d_free(d);
		return NULL;
	}
	d_add(d, -1, G_BOX, OF_NONE, OS_OUTLINED, 0x00021100L, 0, 0, w, h);
	return d;
}

void d_free(Dlg *d)
{
	int i;

	if (!d)
		return;
	if (d->open)
		d_close(d);
	for (i = 0; i < d->nmem; i++)
		free(d->mem[i]);
	free(d->mem);
	free(d->t);
	free(d->ted);
	free(d->kind);
	free(d->link);
	free(d);
}

char *d_strdup(Dlg *d, const char *s)
{
	char *p;

	if (d->nmem >= d->capmem)
		return (char *)"";
	p = (char *)malloc(strlen(s) + 1);
	if (!p)
		return (char *)"";
	strcpy(p, s);
	d->mem[d->nmem++] = p;
	return p;
}

static char *d_alloc(Dlg *d, int n)
{
	char *p;

	if (d->nmem >= d->capmem)
		return NULL;
	p = (char *)calloc((size_t)n, 1);
	if (p)
		d->mem[d->nmem++] = p;
	return p;
}

int d_add(Dlg *d, int parent, int type, int flags, int state, long spec,
	int x, int y, int w, int h)
{
	OBJECT *o;
	int i;

	if (d->n >= d->cap)
		return -1;
	i = d->n++;
	o = &d->t[i];
	o->ob_next = -1;
	o->ob_head = -1;
	o->ob_tail = -1;
	o->ob_type = (unsigned short)type;
	o->ob_flags = (unsigned short)flags;
	o->ob_state = (unsigned short)state;
	o->ob_spec.index = spec;
	o->ob_x = (short)x;
	o->ob_y = (short)y;
	o->ob_width = (short)w;
	o->ob_height = (short)h;
	if (i > 0)
		d->t[i - 1].ob_flags &= (unsigned short)~OF_LASTOB;
	o->ob_flags |= OF_LASTOB;
	if (parent >= 0) {
		OBJECT *p = &d->t[parent];
		if (p->ob_head < 0) {
			p->ob_head = (short)i;
		} else {
			d->t[p->ob_tail].ob_next = (short)i;
		}
		p->ob_tail = (short)i;
		o->ob_next = (short)parent;
	}
	return i;
}

int d_box(Dlg *d, int parent, int x, int y, int w, int h)
{
	return d_add(d, parent, G_BOX, OF_NONE, OS_NORMAL, 0x00011100L, x, y, w, h);
}

int d_ibox(Dlg *d, int parent, int x, int y, int w, int h)
{
	return d_add(d, parent, G_IBOX, OF_NONE, OS_NORMAL, 0L, x, y, w, h);
}

int d_str(Dlg *d, int parent, int x, int y, const char *s)
{
	return d_add(d, parent, G_STRING, OF_NONE, OS_NORMAL, (long)d_strdup(d, s),
		x, y, (int)strlen(s) * wchar, hchar);
}

static TEDINFO *newted(Dlg *d)
{
	if (!d)
		return NULL;
	if (d->nted >= d->capted)
		return NULL;
	return &d->ted[d->nted++];
}

int d_title(Dlg *d, int parent, int x, int y, int w, const char *s)
{
	TEDINFO *t = newted(d);

	if (!t)
		return -1;
	t->te_ptext = d_strdup(d, s);
	t->te_ptmplt = (char *)"";
	t->te_pvalid = (char *)"";
	t->te_font = 3;
	t->te_just = 2;
	t->te_color = 0x1170;
	t->te_thickness = 0;
	t->te_txtlen = (short)(strlen(s) + 1);
	t->te_tmplen = 1;
	return d_add(d, parent, G_BOXTEXT, OF_NONE, OS_NORMAL, (long)t, x, y, w, hchar + 2);
}

int d_btn(Dlg *d, int parent, int x, int y, int w, const char *s, int flags)
{
	int bw = w > 0 ? w : ((int)strlen(s) + 2) * wchar;

	return d_add(d, parent, G_BUTTON, flags | OF_SELECTABLE, OS_NORMAL,
		(long)d_strdup(d, s), x, y, bw, hchar);
}

int d_tab(Dlg *d, int parent, int x, int y, int w, const char *s, int on)
{
	int o = d_add(d, parent, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT,
		on ? OS_SELECTED : OS_NORMAL, (long)d_strdup(d, s), x, y, w, hchar);

	if (o >= 0)
		d->kind[o] = K_TAB;
	return o;
}

static long boxchar(int c, int thick, long col)
{
	return ((long)(c & 0xFF) << 24) | ((long)(thick & 0xFF) << 16) | (col & 0xFFFF);
}

static TEDINFO *newted(Dlg *d);
static char *d_alloc(Dlg *d, int n);

int d_check(Dlg *d, int parent, int x, int y, const char *label, int on)
{
	TEDINFO *t = newted(d);
	char *txt = d_alloc(d, 2);
	int b, l;

	if (!t || !txt)
		return -1;
	txt[0] = (char)(on ? CHECKMARK : ' ');
	txt[1] = 0;
	t->te_ptext = txt;
	t->te_ptmplt = (char *)"";
	t->te_pvalid = (char *)"";
	t->te_font = 3;
	t->te_just = 2;
	t->te_color = 0x11F0;
	t->te_thickness = -1;
	t->te_txtlen = 2;
	t->te_tmplen = 1;
	b = d_add(d, parent, G_BOXTEXT, OF_TOUCHEXIT, OS_NORMAL, (long)t, x + 1, y, 2 * wchar - 2, hchar);
	if (b < 0)
		return -1;
	d->kind[b] = K_CHECK;
	if (label && *label) {
		l = d_add(d, parent, G_STRING, OF_TOUCHEXIT, OS_NORMAL, (long)d_strdup(d, label),
			x + 3 * wchar, y, (int)strlen(label) * wchar, hchar);
		if (l >= 0) {
			d->kind[l] = K_LABEL;
			d->link[l] = (short)b;
			d->link[b] = (short)l;
		}
	}
	return b;
}

int d_edit(Dlg *d, int parent, int x, int y, const char *init, int len, const char *valid)
{
	TEDINFO *t = newted(d);
	char *txt, *tmpl, *val;
	int i;

	if (!t)
		return -1;
	txt = d_alloc(d, len + 1);
	tmpl = d_alloc(d, len + 1);
	val = d_alloc(d, len + 1);
	if (!txt || !tmpl || !val)
		return -1;
	strncpy(txt, init, (size_t)len);
	txt[len] = 0;
	for (i = 0; i < len; i++) {
		tmpl[i] = '_';
		val[i] = valid[0] ? valid[i < (int)strlen(valid) ? i : (int)strlen(valid) - 1] : 'X';
	}
	t->te_ptext = txt;
	t->te_ptmplt = tmpl;
	t->te_pvalid = val;
	t->te_font = 3;
	t->te_just = 0;
	t->te_color = 0x1180;
	t->te_thickness = 0;
	t->te_txtlen = (short)(len + 1);
	t->te_tmplen = (short)(len + 1);
	i = d_add(d, parent, G_FTEXT, OF_EDITABLE, OS_NORMAL, (long)t, x, y, len * wchar, hchar);
	if (i >= 0)
		d->kind[i] = K_EDIT;
	return i;
}

int d_cell(Dlg *d, int parent, int x, int y, int w, int h, int on)
{
	int o = d_add(d, parent, G_BOXCHAR, OF_TOUCHEXIT, on ? OS_SELECTED : OS_NORMAL,
		boxchar(' ', 1, COL_WHITE_BOX), x, y, w, h);

	if (o >= 0) {
		d->kind[o] = K_CELL;
		d->link[o] = (short)parent;
	}
	return o;
}

int d_tcell(Dlg *d, int parent, int x, int y, int w, int h, const char *s, int flags)
{
	TEDINFO *t = newted(d);
	char *txt;

	if (!t)
		return -1;
	txt = d_alloc(d, 16);
	if (!txt)
		return -1;
	strncpy(txt, s, 15);
	t->te_ptext = txt;
	t->te_ptmplt = (char *)"";
	t->te_pvalid = (char *)"";
	t->te_font = 3;
	t->te_just = 2;
	t->te_color = 0x11F0;
	t->te_thickness = -1;
	t->te_txtlen = 16;
	t->te_tmplen = 1;
	return d_add(d, parent, G_BOXTEXT, flags, OS_NORMAL, (long)t, x, y, w, h);
}

void d_settext(Dlg *d, int obj, const char *s)
{
	OBJECT *o = &d->t[obj];

	switch (o->ob_type & 0xFF) {
	case G_TEXT:
	case G_BOXTEXT:
	case G_FTEXT:
	case G_FBOXTEXT:
		strncpy(o->ob_spec.tedinfo->te_ptext, s, (size_t)(o->ob_spec.tedinfo->te_txtlen - 1));
		break;
	case G_STRING:
	case G_BUTTON:
		o->ob_spec.free_string = d_strdup(d, s);
		break;
	}
}

int d_on(Dlg *d, int obj)
{
	OBJECT *o = &d->t[obj];

	if (d->kind[obj] == K_CHECK)
		return o->ob_spec.tedinfo->te_ptext[0] == CHECKMARK;
	return (o->ob_state & OS_SELECTED) != 0;
}

void d_set(Dlg *d, int obj, int on)
{
	OBJECT *o = &d->t[obj];

	if (d->kind[obj] == K_CHECK)
		o->ob_spec.tedinfo->te_ptext[0] = (char)(on ? CHECKMARK : ' ');
	else if (on)
		o->ob_state |= OS_SELECTED;
	else
		o->ob_state &= (unsigned short)~OS_SELECTED;
}

void d_hide(Dlg *d, int obj, int hide)
{
	if (hide)
		d->t[obj].ob_flags |= OF_HIDETREE;
	else
		d->t[obj].ob_flags &= (unsigned short)~OF_HIDETREE;
}

void d_disable(Dlg *d, int obj, int dis)
{
	if (dis)
		d->t[obj].ob_state |= OS_DISABLED;
	else
		d->t[obj].ob_state &= (unsigned short)~OS_DISABLED;
	if (d->kind[obj] == K_CHECK && d->link[obj] > 0) {
		if (dis)
			d->t[d->link[obj]].ob_state |= OS_DISABLED;
		else
			d->t[d->link[obj]].ob_state &= (unsigned short)~OS_DISABLED;
	}
}

char *d_text(Dlg *d, int obj)
{
	return d->t[obj].ob_spec.tedinfo->te_ptext;
}

void d_draw(Dlg *d, int obj)
{
	if (d->open)
		objc_draw(d->t, (short)obj, MAX_DEPTH, d->x, d->y, d->w, d->h);
}

static int hidden(Dlg *d, int obj)
{
	int p;

	while (obj > 0) {
		if (d->t[obj].ob_flags & OF_HIDETREE)
			return 1;
		p = obj;
		while (d->t[p].ob_next >= 0 && d->t[d->t[p].ob_next].ob_tail != p)
			p = d->t[p].ob_next;
		obj = d->t[p].ob_next;
	}
	return 0;
}

static void sync_edit(Dlg *d)
{
	int i;

	for (i = 0; i < d->n; i++) {
		if (!(d->kind[i] & K_EDIT))
			continue;
		if (hidden(d, i) || (d->t[i].ob_state & OS_DISABLED))
			d->t[i].ob_flags &= (unsigned short)~OF_EDITABLE;
		else
			d->t[i].ob_flags |= OF_EDITABLE;
	}
}

int d_firstedit(Dlg *d, int root)
{
	int i;

	(void)root;
	sync_edit(d);
	for (i = 0; i < d->n; i++)
		if ((d->t[i].ob_flags & OF_EDITABLE) && !(d->t[i].ob_state & OS_DISABLED)
				&& !hidden(d, i))
			return i;
	return 0;
}

static Dlg *stack[8];
static int depth;

void d_open(Dlg *d)
{
	short x, y, w, h;

	if (d->open)
		return;
	w = d->t[0].ob_width;
	h = d->t[0].ob_height;
	x = (short)(desk_x + (desk_w - w) / 2);
	y = (short)(desk_y + (desk_h - h) / 2);
	if (y < desk_y + 4)
		y = (short)(desk_y + 4);
	d->t[0].ob_x = x;
	d->t[0].ob_y = y;
	x -= 4;
	y -= 4;
	w += 8;
	h += 8;
	d->x = x;
	d->y = y;
	d->w = w;
	d->h = h;
	wind_update(BEG_UPDATE);
	form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
	objc_draw(d->t, ROOT, MAX_DEPTH, x, y, w, h);
	d->open = 1;
	if (depth < 8)
		stack[depth] = d;
	depth++;
}

void d_close(Dlg *d)
{
	if (!d->open)
		return;
	form_dial(FMD_FINISH, 0, 0, 0, 0, d->x, d->y, d->w, d->h);
	d->open = 0;
	if (depth > 0)
		depth--;
	if (depth > 0 && depth <= 8) {
		Dlg *o = stack[depth - 1];
		objc_draw(o->t, ROOT, MAX_DEPTH, d->x, d->y, d->w, d->h);
	}
	if (ui_menu && d->y < desk_y)
		menu_bar(ui_menu, MENU_INSTALL);
	wind_update(END_UPDATE);
	if (!depth && ui_idle)
		ui_idle();
}

static void paint(Dlg *d, int first)
{
	short mx, my, mb, ks, f;
	int want = !d_on(d, first);

	d_set(d, first, want);
	d_draw(d, first);
	for (;;) {
		graf_mkstate(&mx, &my, &mb, &ks);
		if (!(mb & 1))
			break;
		f = objc_find(d->t, ROOT, MAX_DEPTH, mx, my);
		if (f > 0 && d->kind[f] == K_CELL && d->link[f] == d->link[first]
				&& !(d->t[f].ob_state & OS_DISABLED) && d_on(d, f) != want) {
			d_set(d, f, want);
			d_draw(d, f);
		}
		evnt_timer(10);
	}
}

static short do_form(Dlg *d, short start)
{
	OBJECT *tree = d->t;
	short edit = 0, next = start, idx = 0, cont = 1, which, mx, my, mb, ks, kr, br;
	short msg[8];

	wind_update(BEG_MCTRL);
	while (cont) {
		if (next > 0 && next != edit && (tree[next].ob_flags & OF_EDITABLE)) {
			edit = next;
			next = 0;
			objc_edit(tree, edit, 0, &idx, ED_INIT);
		}
		which = evnt_multi(MU_KEYBD | MU_BUTTON, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
			msg, 0UL, &mx, &my, &mb, &ks, &kr, &br);
		if (which & MU_KEYBD) {
			if (d->cancel > 0 && ((kr & 0xFF) == 0x1B || ((kr >> 8) & 0xFF) == 0x61)) {
				next = (short)d->cancel;
				tree[next].ob_state |= OS_SELECTED;
				d_draw(d, next);
				cont = 0;
			} else {
				cont = form_keybd(tree, edit, next, kr, &next, &kr);
				if (kr && edit)
					objc_edit(tree, edit, kr, &idx, ED_CHAR);
			}
		}
		if ((which & MU_BUTTON) && cont) {
			next = objc_find(tree, ROOT, MAX_DEPTH, mx, my);
			if (next < 0)
				next = 0;
			else
				cont = form_button(tree, next, br, &next);
		}
		if (edit && (!cont || (next > 0 && next != edit && (tree[next & 0x7FFF].ob_flags & OF_EDITABLE))))
			objc_edit(tree, edit, 0, &idx, ED_END);
		if (cont && next > 0 && !(tree[next & 0x7FFF].ob_flags & OF_EDITABLE))
			next = 0;
	}
	wind_update(END_MCTRL);
	if (edit)
		d->edit = edit;
	return next;
}

int d_run(Dlg *d, DlgCb cb, void *u)
{
	short obj;
	int dbl, r, k;

	d_open(d);
	if (!d->edit)
		d->edit = d_firstedit(d, ROOT);
	for (;;) {
		sync_edit(d);
		obj = do_form(d, (short)d->edit);
		dbl = (obj & 0x8000) != 0;
		obj &= 0x7FFF;
		if (obj < 0 || obj >= d->n)
			continue;
		k = d->kind[obj];
		if (d->t[obj].ob_state & OS_DISABLED)
			continue;
		if (k == K_CHECK) {
			d_set(d, obj, !d_on(d, obj));
			d_draw(d, obj);
		} else if (k == K_LABEL) {
			int b = d->link[obj];
			if (!(d->t[b].ob_state & OS_DISABLED)) {
				d_set(d, b, !d_on(d, b));
				d_draw(d, b);
			}
			obj = (short)b;
		} else if (k == K_CELL) {
			paint(d, obj);
		}
		r = cb ? cb(d, obj, dbl, u) : ((d->t[obj].ob_flags & OF_EXIT) ? obj : 0);
		if ((d->t[obj].ob_flags & OF_EXIT) && d->kind[obj] != K_TAB) {
			d->t[obj].ob_state &= (unsigned short)~OS_SELECTED;
			if (!r)
				d_draw(d, obj);
		}
		if (r)
			break;
		if (d->edit && (hidden(d, d->edit) || (d->t[d->edit].ob_state & OS_DISABLED)))
			d->edit = d_firstedit(d, ROOT);
	}
	d_close(d);
	return r;
}

static int split(const char *s, char sep, const char **parts, int *lens, int max)
{
	int n = 0;
	const char *p = s;

	while (n < max) {
		const char *e = strchr(p, sep);
		parts[n] = p;
		lens[n] = e ? (int)(e - p) : (int)strlen(p);
		n++;
		if (!e)
			break;
		p = e + 1;
	}
	return n;
}

static int wrap(const char *text, int width, char lines[][64], int max)
{
	int n = 0, len, cut;
	const char *p = text, *nl;

	if (width > 63)
		width = 63;
	while (*p && n < max) {
		while (*p == ' ')
			p++;
		nl = strchr(p, '\n');
		len = nl ? (int)(nl - p) : (int)strlen(p);
		if (len <= width) {
			memcpy(lines[n], p, (size_t)len);
			lines[n++][len] = 0;
			if (!nl)
				break;
			p = nl + 1;
			continue;
		}
		cut = width;
		while (cut > 0 && p[cut] != ' ')
			cut--;
		if (cut == 0)
			cut = width;
		memcpy(lines[n], p, (size_t)cut);
		lines[n][cut] = 0;
		n++;
		p += cut;
	}
	return n;
}

int ui_msg(const char *text, const char *buttons, int def)
{
	char lines[12][64];
	const char *bp[4];
	int bl[4], nb, nl, i, w, bw = 0, cw, h, x, r, o, bobj[4];
	Dlg *d;
	char tmp[24];

	nb = split(buttons, '|', bp, bl, 4);
	for (i = 0; i < nb; i++)
		bw += (bl[i] + 4) * wchar;
	nl = wrap(text, 46, lines, 12);
	cw = 0;
	for (i = 0; i < nl; i++)
		if ((int)strlen(lines[i]) > cw)
			cw = (int)strlen(lines[i]);
	w = (cw + 6) * wchar;
	if (w < bw + 4 * wchar)
		w = bw + 4 * wchar;
	h = (nl + 4) * hchar;
	d = d_new(nl + nb + 4, 1, w, h);
	if (!d)
		return def;
	d_tcell(d, 0, wchar, hchar, 2 * wchar, hchar, "!", OF_NONE);
	d->t[d->n - 1].ob_spec.tedinfo->te_thickness = -2;
	for (i = 0; i < nl; i++)
		d_str(d, 0, 4 * wchar, (i + 1) * hchar, lines[i]);
	x = w - 2 * wchar;
	for (i = nb - 1; i >= 0; i--) {
		int len = bl[i] < 20 ? bl[i] : 20;
		memcpy(tmp, bp[i], (size_t)len);
		tmp[len] = 0;
		x -= (len + 2) * wchar;
		o = d_btn(d, 0, x, h - 2 * hchar, (len + 2) * wchar, tmp,
			OF_EXIT | (i + 1 == def ? OF_DEFAULT : 0));
		bobj[i] = o;
		if (nb == 1 || !strcmp(tmp, S(B_CANCEL)))
			d->cancel = o;
		x -= 2 * wchar;
	}
	busy(0);
	r = d_run(d, NULL, NULL);
	for (i = 0; i < nb; i++)
		if (bobj[i] == r)
			r = i + 1, i = nb;
	d_free(d);
	return r;
}

void ui_info(const char *text)
{
	ui_msg(text, S(B_OKONLY), 1);
}

int ui_textw(const char *s)
{
	return (int)strlen(s);
}

static void popup_item(Dlg *d, int obj)
{
	short x, y;

	objc_offset(d->t, (short)obj, &x, &y);
	objc_draw(d->t, ROOT, MAX_DEPTH, x, y, d->t[obj].ob_width, d->t[obj].ob_height);
}

int ui_popup(const char *const *items, int n, int cols, int x, int y, int cur)
{
	Dlg *d;
	int i, maxl = 0, rows, cw, w, h, sel = -1, hl = -1, moved = 0, held;
	short mx, my, mb, ks, f, sx, sy, ev, ex, ey, kc, cl, msg[8];

	for (i = 0; i < n; i++)
		if ((int)strlen(items[i]) > maxl)
			maxl = (int)strlen(items[i]);
	if (cols < 1)
		cols = 1;
	rows = (n + cols - 1) / cols;
	cw = (maxl + 2) * wchar;
	w = cols * cw;
	h = rows * hchar;
	d = d_new(n + 1, 0, w, h);
	if (!d)
		return -1;
	d->t[0].ob_state = OS_SHADOWED;
	d->t[0].ob_spec.index = 0x00FF1100L;
	for (i = 0; i < n; i++) {
		char buf[40];
		buf[0] = ' ';
		buf[1] = ' ';
		strncpy(buf + 2, items[i], sizeof(buf) - 3);
		buf[sizeof(buf) - 1] = 0;
		d_add(d, 0, G_STRING, OF_NONE, i == cur ? OS_CHECKED : OS_NORMAL,
			(long)d_strdup(d, buf), (i / rows) * cw, (i % rows) * hchar, cw, hchar);
	}
	if (x + w + 2 > desk_x + desk_w)
		x = desk_x + desk_w - w - 2;
	if (y + h + 2 > desk_y + desk_h)
		y = desk_y + desk_h - h - 2;
	if (x < desk_x + 1)
		x = desk_x + 1;
	if (y < desk_y + 3)
		y = desk_y + 3;
	d->t[0].ob_x = (short)x;
	d->t[0].ob_y = (short)y;
	d->x = (short)(x - 2);
	d->y = (short)(y - 2);
	d->w = (short)(w + 6);
	d->h = (short)(h + 6);
	wind_update(BEG_UPDATE);
	wind_update(BEG_MCTRL);
	form_dial(FMD_START, 0, 0, 0, 0, d->x, d->y, d->w, d->h);
	d->open = 1;
	objc_draw(d->t, ROOT, MAX_DEPTH, d->x, d->y, d->w, d->h);
	graf_mkstate(&sx, &sy, &mb, &ks);
	held = mb & 1;
	for (;;) {
		ev = evnt_multi(MU_BUTTON | MU_TIMER, 1, 1, (short)(held ? 0 : 1), 0, 0, 0, 0, 0,
			0, 0, 0, 0, 0, msg, 15UL, &ex, &ey, &mb, &ks, &kc, &cl);
		graf_mkstate(&mx, &my, &mb, &ks);
		if (mx != sx || my != sy)
			moved = 1;
		f = objc_find(d->t, ROOT, 1, mx, my);
		if (f <= 0)
			f = -1;
		if (f != hl) {
			if (hl > 0) {
				d->t[hl].ob_state &= (unsigned short)~OS_SELECTED;
				popup_item(d, hl);
			}
			if (f > 0) {
				d->t[f].ob_state |= OS_SELECTED;
				popup_item(d, f);
			}
			hl = f;
		}
		if (!(ev & MU_BUTTON))
			continue;
		if (held) {
			if (moved && hl > 0) {
				sel = hl - 1;
				break;
			}
			held = 0;
		} else {
			evnt_button(1, 1, 0, &mx, &my, &mb, &ks);
			f = objc_find(d->t, ROOT, 1, mx, my);
			sel = f > 0 ? f - 1 : -1;
			break;
		}
	}
	form_dial(FMD_FINISH, 0, 0, 0, 0, d->x, d->y, d->w, d->h);
	d->open = 0;
	wind_update(END_MCTRL);
	wind_update(END_UPDATE);
	d_free(d);
	return sel;
}

static Dlg *pd;
static int pd_bar, pd_fill, pd_text, pd_barw;
static char pd_buf[64];

void prog_open(const char *title, int cancel)
{
	int w = 46 * wchar, h = (cancel ? 7 : 6) * hchar;

	if (pd)
		prog_close();
	pd = d_new(8, 1, w, h);
	if (!pd)
		return;
	d_title(pd, 0, 0, 0, w, title);
	pd_buf[0] = 0;
	pd_text = d_add(pd, 0, G_STRING, OF_NONE, OS_NORMAL, (long)pd_buf,
		2 * wchar, 2 * hchar, 42 * wchar, hchar);
	pd_barw = 42 * wchar;
	pd_bar = d_box(pd, 0, 2 * wchar, 3 * hchar + hchar / 2, pd_barw, hchar);
	pd_fill = d_add(pd, pd_bar, G_BOX, OF_NONE, OS_NORMAL, 0x00001171L, 0, 0, 0, hchar);
	pd->t[pd_fill].ob_flags |= OF_HIDETREE;
	if (cancel)
		d_str(pd, 0, 2 * wchar, 5 * hchar, S(BK_ESC));
	busy(1);
	d_open(pd);
}

void prog_set(int done, int total)
{
	int w;

	if (!pd)
		return;
	if (total < 1)
		total = 1;
	if (done > total)
		done = total;
	w = (int)((long)pd_barw * done / total);
	pd->t[pd_fill].ob_width = (short)w;
	d_hide(pd, pd_fill, w == 0);
	d_draw(pd, pd_bar);
}

void prog_text(const char *s)
{
	if (!pd)
		return;
	strncpy(pd_buf, s, sizeof(pd_buf) - 1);
	pd_buf[42] = 0;
	{
		int l = (int)strlen(pd_buf);
		while (l < 42)
			pd_buf[l++] = ' ';
		pd_buf[42] = 0;
	}
	d_draw(pd, pd_text);
}

void prog_close(void)
{
	if (!pd)
		return;
	d_free(pd);
	pd = NULL;
	busy(0);
}

int prog_cancelled(void)
{
	short msg[8], mx, my, mb, ks, key, clicks, ev;

	ev = evnt_multi(MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		msg, 0L, &mx, &my, &mb, &ks, &key, &clicks);
	return (ev & MU_KEYBD) && (key & 0xFF) == 0x1B;
}

int depth_open(void)
{
	return depth;
}

void busy(int on)
{
	graf_mouse(on ? BUSYBEE : ARROW, NULL);
}
