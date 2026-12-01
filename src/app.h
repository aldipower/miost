#ifndef APP_H
#define APP_H

#include "mio.h"

#define VERSION "0.1"

typedef struct {
	int lang;
	int inactive;
	int activity;
	int live;
} Cfg;

extern Mio M;
extern int online;
extern int demo;
extern Cfg cfg;

void app_err(int r);
void app_changed(void);
int app_lockout_ok(const MioPort *cur, const MioPort *nw);
void app_reboot_prompt(void);
void app_reconnect(void);
void app_reload(void);
void app_progress(void *u, int done, int total);
int app_abort(void *u);
const char *app_ackstr(int code);
void app_portname(int p, char *buf, int max);

int dlg_port(int port, int tab);
void dlg_presets(void);
void dlg_device(void);
void dlg_network(void);
void dlg_usbhost(void);
void dlg_usbdev(void);
void dlg_reset(void);
void dlg_backup(void);
void dlg_restore(void);
void dlg_about(void);

#endif
