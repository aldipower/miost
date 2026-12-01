#ifndef MIO_H
#define MIO_H

#include <stdint.h>
#include "proto.h"

#define NAMELEN 40
#define MAXPORTS 128
#define MAXHW 16
#define MAXUHC 2
#define MAXUHM 32
#define MAXPRESETS 32
#define HOST_IN_MAX 2048

enum {
	E_OK = 0,
	E_TIMEOUT = -1,
	E_LINK = -2,
	E_BUILD = -3,
	E_PROTO = -4,
	E_ABORT = -5,
	E_FILE = -6,
	E_NODEV = -7,
	E_DEVABORT = -8,
	E_ACK = -100
};
#define IS_ACKERR(e) ((e) <= E_ACK && (e) > E_ACK - 0x80)
#define ACKCODE(e) (E_ACK - (e))

typedef struct {
	uint8_t id;
	uint8_t val;
} Arg;

typedef struct {
	int (*send)(void *ctx, const uint8_t *sx, int n);
	int (*recv)(void *ctx, uint8_t *buf, int cap, long timeout_ms);
	void *ctx;
} MioLink;

typedef struct {
	uint16_t vid;
	uint16_t pid;
	char vname[NAMELEN + 1];
	char pname[NAMELEN + 1];
	char serial[NAMELEN + 1];
	uint8_t nin;
	uint8_t nout;
	uint8_t ident;
} UsbDev;

typedef struct {
	uint8_t flags;
	uint16_t chmask;
	uint8_t cc;
	uint8_t min;
	uint8_t max;
	uint8_t on;
} Selector;

typedef struct {
	uint8_t num;
	uint8_t type;
	uint8_t id1;
	uint8_t id2;
	uint8_t connect;
	uint8_t active;
	uint8_t support;
	uint8_t enable;
	uint8_t route[MAXPORTS / 8];
	uint8_t featin;
	uint8_t featout;
	char namein[NAMELEN + 1];
	char nameout[NAMELEN + 1];
	uint8_t sysin[2];
	uint8_t sysout[2];
	uint8_t chin[16];
	uint8_t chout[16];
	uint8_t remapin[16][NREMAP];
	uint8_t remapout[16][NREMAP];
	uint8_t chloaded;
	char usbdname[NAMELEN + 1];
	UsbDev uh;
	uint8_t uhportnum;
	uint8_t uhreserve;
	UsbDev uhr;
	uint8_t uhportnumr;
	uint8_t ethflags;
	uint16_t ethport;
	char ethname[NAMELEN + 1];
	char ethnamen[NAMELEN + 1];
	uint32_t ethipx;
	uint16_t ethportx;
	char ethnamex[NAMELEN + 1];
	uint32_t ethipr;
	uint16_t ethportr;
	char ethnamer[NAMELEN + 1];
	Selector psel;
	Selector ssel;
	uint8_t monin;
	uint8_t monout;
} MioPort;

typedef struct {
	char name[NAMELEN + 1];
	uint8_t usbdflags;
	uint8_t usbdconnect;
	uint8_t usbdmax;
	uint8_t usbdcount;
	uint8_t jacks;
	uint8_t uhmax;
	uint8_t uhcount;
	uint8_t uhmultimax;
	uint8_t uhmultiroute;
	uint8_t mac[6];
	uint8_t ethconnect;
	uint32_t curip[3];
	char ethdevname[NAMELEN + 1];
	uint8_t ipmode;
	uint32_t staticip[3];
	uint8_t ethmax;
	uint8_t ethcount;
	uint8_t ctrltype;
	uint8_t ctrlflags;
} MioHw;

typedef struct {
	uint8_t mclass;
	uint8_t dclass;
	uint8_t id;
	uint8_t port;
	uint8_t channel;
	uint8_t preset;
	int attempts;
	int abandoned;
	int damaged;
	int notifications;
	int late;
	int echoes;
	int foreign;
} MioRequest;

typedef struct {
	int pending;
	int len;
	uint32_t trans;
	long t0;
	Arg args[2];
	uint8_t tx[64];
} MioAsync;

enum {
	NOTE_PORTS = 1,
	NOTE_ROUTES = 2,
	NOTE_FILTERS = 4,
	NOTE_LEDS = 8,
	NOTE_INFO = 16
};

typedef void (*ProgressFn)(void *u, int done, int total);
typedef int (*AbortFn)(void *u);

typedef struct Mio {
	MioLink link;
	uint16_t pid;
	uint32_t serial;
	uint32_t sess;
	uint32_t trans;
	int devinmax;
	int devoutmax;
	int opmode;
	uint8_t myport[4];
	int connected;

	uint8_t pdef[DC_COUNT][128];
	uint8_t cmds[8][128];
	int cmdsknown;

	char product[NAMELEN + 1];
	char mfg[NAMELEN + 1];
	char modelno[NAMELEN + 1];
	char serialstr[NAMELEN + 1];
	uint8_t fw[4];
	uint8_t hwver[2];
	uint8_t devnamemax;
	uint8_t userdatamax;
	uint8_t hwcount[7];
	uint8_t hwnamemax;
	uint8_t presetmax;
	uint8_t presetnamemax;
	uint8_t presetusermax;
	uint8_t scenemax;
	uint8_t shadowmax;
	uint8_t notifytimeout;
	char devname[NAMELEN + 1];

	uint8_t presetnum;
	char presetname[NAMELEN + 1];
	uint8_t scenenum;
	char presetnames[MAXPRESETS][NAMELEN + 1];

	MioHw hw[7][MAXHW];
	UsbDev uhm[MAXUHC][MAXUHM];

	uint8_t nports;
	uint8_t ndin;
	uint8_t nctrl;
	uint8_t nusbd;
	uint8_t nusbh;
	uint8_t neth;
	uint8_t portnamemax;
	uint8_t usbdnamemax;
	uint8_t ethnamemax;
	uint8_t features;
	MioPort *ports;
	int chgen;

	int dirty_preset;
	int dirty_global;
	int need_reboot;
	int changed;
	int notified;
	uint8_t notifiedports[MAXPORTS / 8];
	int notify;
	long lastsend;
	int lasterr;
	MioRequest req;
	MioAsync async;
	int (*keep_trying)(struct Mio *m);

	uint8_t tx[SX_MAX];
	uint8_t rx[SX_MAX];
} Mio;

long plat_ms(void);
uint32_t plat_rand(void);

void mio_init(Mio *m, const MioLink *link);
void mio_free(Mio *m);

int mio_xact(Mio *m, int txlen, MioMsg *resp, long timeout);
int mio_connect(Mio *m, int attempts);
int mio_ping(Mio *m);

int mio_get(Mio *m, uint8_t dclass, const Arg *args, int nargs,
	const uint8_t *ids, int nids);
int mio_set(Mio *m, uint8_t dclass, const Arg *args, int nargs,
	uint8_t id, const uint8_t *val, int len);
int mio_cmd(Mio *m, uint8_t cmd, uint8_t val, const uint8_t *args, int nargs);
int mio_known(const Mio *m, uint8_t dclass, uint8_t id);
int mio_writable(const Mio *m, uint8_t dclass, uint8_t id);
int mio_cmdok(const Mio *m, uint8_t cmd, uint8_t val);

int mio_load(Mio *m, ProgressFn fn, void *u);
int mio_load_device(Mio *m);
int mio_load_presetnames(Mio *m);
int mio_load_hw(Mio *m);
int mio_load_port(Mio *m, int p);
int mio_load_channel(Mio *m, int p, int ch);
int mio_load_channels(Mio *m, int p);
int mio_channel_start(Mio *m, int p, int ch);
int mio_channel_poll(Mio *m);
int mio_port_chactive(const MioPort *pt);
int mio_load_preset_state(Mio *m, ProgressFn fn, void *u);
int mio_poll_monitor(Mio *m);

MioPort *mio_port(Mio *m, int p);
void mio_port_label(const Mio *m, const MioPort *pt, char *buf);
const char *mio_model(uint16_t pid);
int mio_route_get(const MioPort *pt, int dst);
void mio_route_put(MioPort *pt, int dst, int on);
int mio_port_hasflt(const MioPort *pt, int out);
int mio_port_hasremap(const MioPort *pt, int out);
int mio_is_myport(const Mio *m, int p);

int mio_set_route(Mio *m, int p, const uint8_t *route);
int mio_port_commit(Mio *m, MioPort *cur, const MioPort *nw);
int mio_set_devname(Mio *m, const char *name);
int mio_set_presetname(Mio *m, const char *name);
int mio_hw_set(Mio *m, int type, int id, uint8_t parm, const uint8_t *val, int len);
int mio_hw_setname(Mio *m, int type, int id, const char *name);
int mio_set_network(Mio *m, int eth, int dynamic, const uint32_t *ip3);
int mio_usbh_reserve(Mio *m, int p, int uhc, int uhmid, int portnum);
int mio_usbh_release(Mio *m, int p);

int mio_save(Mio *m, int preset);
int mio_load_presetnum(Mio *m, int preset);
int mio_rename_preset(Mio *m, int preset, const char *name);
int mio_setgroup_reset(Mio *m, uint8_t f1, uint8_t f2);
int mio_devmode(Mio *m, uint8_t mode);
int mio_set_scene(Mio *m, int scene);
int mio_notify(Mio *m, int on);
int mio_service(Mio *m);

typedef int (*SinkFn)(void *u, const uint8_t *sx, int n);
typedef int (*SourceFn)(void *u, uint8_t *buf, int cap);
int mio_backup(Mio *m, uint8_t what, uint8_t preset, SinkFn sink, void *su,
	ProgressFn fn, AbortFn ab, void *u);
int mio_restore(Mio *m, SourceFn src, void *su, int nmsgs,
	ProgressFn fn, AbortFn ab, void *u);
int bulk_info(const uint8_t *sx, int n, uint8_t *ptype, uint32_t *seq,
	uint16_t *pid, uint32_t *serial, uint8_t fw[4], uint8_t *nchap);

void ip_str(uint32_t ip, char *buf);
int ip_parse(const char *s, uint32_t *ip);

#endif
