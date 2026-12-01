#ifndef UI_H
#define UI_H

#include <gem.h>

extern short vh;
extern short wchar, hchar, wbox, hbox;
extern short swchar, shchar;
extern short desk_x, desk_y, desk_w, desk_h;
extern short ap_id;

enum { K_NONE, K_CHECK, K_LABEL, K_CELL, K_TAB };
#define K_EDIT 0x80

typedef struct Dlg Dlg;
typedef int (*DlgCb)(Dlg *d, int obj, int dbl, void *u);

struct Dlg {
	OBJECT *t;
	TEDINFO *ted;
	unsigned char *kind;
	short *link;
	char **mem;
	int n, cap, nted, capted, nmem, capmem;
	int edit;
	int cancel;
	short x, y, w, h;
	int open;
};

#define CHECKMARK 8

Dlg *d_new(int maxobj, int maxted, int w, int h);
void d_free(Dlg *d);
int d_add(Dlg *d, int parent, int type, int flags, int state, long spec,
	int x, int y, int w, int h);
char *d_strdup(Dlg *d, const char *s);
int d_box(Dlg *d, int parent, int x, int y, int w, int h);
int d_ibox(Dlg *d, int parent, int x, int y, int w, int h);
int d_str(Dlg *d, int parent, int x, int y, const char *s);
int d_title(Dlg *d, int parent, int x, int y, int w, const char *s);
int d_btn(Dlg *d, int parent, int x, int y, int w, const char *s, int flags);
int d_tab(Dlg *d, int parent, int x, int y, int w, const char *s, int on);
int d_check(Dlg *d, int parent, int x, int y, const char *label, int on);
int d_edit(Dlg *d, int parent, int x, int y, const char *init, int len, const char *valid);
int d_cell(Dlg *d, int parent, int x, int y, int w, int h, int on);
int d_tcell(Dlg *d, int parent, int x, int y, int w, int h, const char *s, int flags);
void d_settext(Dlg *d, int obj, const char *s);
int d_on(Dlg *d, int obj);
void d_set(Dlg *d, int obj, int on);
void d_hide(Dlg *d, int obj, int hide);
void d_disable(Dlg *d, int obj, int dis);
char *d_text(Dlg *d, int obj);
void d_draw(Dlg *d, int obj);
int d_run(Dlg *d, DlgCb cb, void *u);
void d_open(Dlg *d);
void d_close(Dlg *d);
int d_firstedit(Dlg *d, int root);

int ui_msg(const char *text, const char *buttons, int def);
void ui_info(const char *text);
int ui_popup(const char *const *items, int n, int cols, int x, int y, int cur);
int ui_textw(const char *s);

void prog_open(const char *title, int cancel);
void prog_set(int done, int total);
void prog_text(const char *s);
void prog_close(void);
int prog_cancelled(void);

void busy(int on);

extern void (*ui_idle)(void);
extern OBJECT *ui_menu;
int depth_open(void);

#endif
