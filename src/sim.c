#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "proto.h"
#include "mio.h"
#include "sim.h"

#define S_PID 0x0E
#define SNP 67
#define S_NDIN 12
#define S_NDININ 8
#define S_NUSBD 16
#define S_NUSBH 16
#define S_NETH 22
#define S_PRESETS 8
#define S_HW 12
#define S_DEVIN 1024
#define S_DEVOUT 1024
#define S_FEATURES (FEAT_SYSFLT | FEAT_CHFLT | FEAT_REMAP)
#define S_NAMEMAX 24
#define S_DEVNAMEMAX 31
#define S_ETHNAMEMAX 31
#define S_MYPORT 1
#define QCAP 12288
#define DB_SIMPAGE 0x71

static const uint32_t magic_g = 0x4D494F47UL;
static const uint32_t magic_p = 0x4D494F50UL;

typedef struct {
	uint8_t type, id1, id2, support, active, connect;
	char namein[NAMELEN + 1];
	char nameout[NAMELEN + 1];
	char usbdname[NAMELEN + 1];
	uint8_t uhm;
	uint8_t uhportnum;
	uint8_t uhreserve;
	uint8_t uhportnumr;
	UsbDev uhr;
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
	Selector psel, ssel;
} SimGPort;

typedef struct {
	uint32_t magic;
	char devname[NAMELEN + 1];
	MioHw hw[7][S_HW];
	SimGPort gp[SNP];
} SimGlobal;

typedef struct {
	uint32_t magic;
	char name[NAMELEN + 1];
	uint8_t enable[SNP];
	uint8_t route[SNP][MAXPORTS / 8];
	uint8_t featin[SNP], featout[SNP];
	uint8_t sysin[SNP][2], sysout[SNP][2];
	uint8_t chin[SNP][16], chout[SNP][16];
	uint8_t remapin[SNP][16][NREMAP], remapout[SNP][16][NREMAP];
} SimPreset;

enum { BK_START, BK_CHSTART, BK_PAGE, BK_CHEND, BK_END };

struct Sim {
	SimGlobal g;
	SimPreset *area[2];
	SimPreset *tmp;
	SimPreset *flash[S_PRESETS];
	uint8_t presetnum;
	UsbDev uhm[S_NUSBH];
	uint8_t opmode;
	uint8_t bootopmode;
	long offline_until;
	int rebooting;
	int dead;
	int deaf;
	int devoutmax;
	int notify;

	uint8_t q[QCAP];
	int qlen;

	struct {
		int active;
		uint32_t sess, trans, seq;
		int phase, ci, nchap;
		uint8_t chpreset[S_PRESETS + 1];
		uint8_t *enc;
		long enclen, off;
		uint8_t last[S_DEVOUT + 64];
		int lastlen;
	} bk;

	struct {
		int active;
		uint32_t expect;
		int preset;
		uint8_t *pk;
		long pklen, pkcap;
		SimGlobal *g;
		SimPreset *p[S_PRESETS];
		int haveg;
	} rs;

	uint8_t txb[SX_MAX];
};

static const struct { uint8_t id, f; } pd_devinfo[] = {
	{ DI_PRODUCTNAME, 2 }, { DI_MFGNAME, 2 }, { DI_MODELNUMBER, 2 }, { DI_SERIAL, 2 },
	{ DI_FWVER, 2 }, { DI_HWVER, 2 }, { DI_DEVNAMEMAX, 2 }, { DI_USERDATAMAX, 2 },
	{ DI_DININ, 2 }, { DI_DINOUT, 2 }, { DI_USBD, 2 }, { DI_USBH, 2 }, { DI_ETH, 2 },
	{ DI_CTRL, 2 }, { DI_HWNAMEMAX, 2 }, { DI_DEVINSIZEMAX, 0 }, { DI_DEVOUTSIZEMAX, 0 },
	{ DI_OPMODE, 0 }, { DI_MIDIPORT, 0 }, { DI_PRESETMAX, 2 }, { DI_PRESETNAMEMAX, 2 },
	{ DI_PRESETUSERMAX, 2 }, { DI_SCENEMAX, 2 }, { DI_SHADOWMAX, 2 },
	{ DI_NOTIFYTIMEOUT, 2 }, { DI_DEVNAME, 1 }, { 0, 0 }
};
static const struct { uint8_t id, f; } pd_devfeat[] = {
	{ DF_PRESETNUM, 0 }, { DF_PRESETNAME, 5 }, { 0, 0 }
};
static const struct { uint8_t id, f; } pd_hw[] = {
	{ HW_NAME, 1 }, { HW_USBDFLAGS, 2 }, { HW_USBDCONNECT, 0 }, { HW_USBDPORTMAX, 2 },
	{ HW_USBDPORTCOUNT, 3 }, { HW_USBHJACKS, 2 }, { HW_USBHPORTMAX, 2 },
	{ HW_USBHPORTCOUNT, 3 }, { HW_USBHMULTIMAX, 1 }, { HW_USBHMULTIROUTE, 1 },
	{ HW_UHM_VID, 0 }, { HW_UHM_PID, 0 }, { HW_UHM_VNAME, 0 }, { HW_UHM_PNAME, 0 },
	{ HW_UHM_SERIAL, 0 }, { HW_UHM_IN, 0 }, { HW_UHM_OUT, 0 }, { HW_UHM_IDENT, 0 },
	{ HW_ETHMAC, 2 }, { HW_ETHCONNECT, 0 }, { HW_ETHCURIP, 0 }, { HW_ETHDEVNAME, 0 },
	{ HW_ETHIPMODE, 3 }, { HW_ETHSTATICIP, 3 }, { HW_ETHPORTMAX, 2 },
	{ HW_ETHPORTCOUNT, 3 }, { 0, 0 }
};
static const struct { uint8_t id, f; } pd_midiinfo[] = {
	{ MI_PORTCOUNT, 2 }, { MI_DIN, 2 }, { MI_CTRL, 2 }, { MI_USBD, 2 }, { MI_USBH, 2 },
	{ MI_ETH, 2 }, { MI_PORTNAMEMAX, 2 }, { MI_USBDNAMEMAX, 2 }, { MI_ETHNAMEMAX, 2 },
	{ MI_FEATURES, 2 }, { MI_MONIN, 0 }, { MI_MONOUT, 0 }, { 0, 0 }
};
static const struct { uint8_t id, f; } pd_port[] = {
	{ PI_TYPE, 2 }, { PI_IDENT, 2 }, { PI_CONNECT, 0 }, { PI_ACTIVE, 1 }, { PI_SUPPORT, 2 },
	{ PI_ENABLE, 5 }, { PI_ROUTE, 5 }, { PI_FEATIN, 5 }, { PI_FEATOUT, 5 },
	{ PI_NAMEIN, 1 }, { PI_NAMEOUT, 1 }, { PI_SYSIN, 5 }, { PI_SYSOUT, 5 },
	{ PI_CHIN, 5 }, { PI_CHOUT, 5 }, { PI_REMAPIN, 5 }, { PI_REMAPOUT, 5 },
	{ PI_USBDNAME, 1 }, { PI_UH_VID, 0 }, { PI_UH_PID, 0 }, { PI_UH_VNAME, 0 },
	{ PI_UH_PNAME, 0 }, { PI_UH_SERIAL, 0 }, { PI_UH_IN, 0 }, { PI_UH_OUT, 0 },
	{ PI_UH_IDENT, 0 }, { PI_UH_PORTNUM, 0 }, { PI_UH_RESERVE, 1 }, { PI_UH_VIDR, 1 },
	{ PI_UH_PIDR, 1 }, { PI_UH_VNAMER, 1 }, { PI_UH_PNAMER, 1 }, { PI_UH_SERIALR, 1 },
	{ PI_UH_PORTNUMR, 1 }, { PI_ETH_FLAGS, 1 }, { PI_ETH_PORT, 1 }, { PI_ETH_NAME, 1 },
	{ PI_ETH_NAMEN, 0 }, { PI_ETH_IPX, 0 }, { PI_ETH_PORTX, 0 }, { PI_ETH_NAMEX, 0 },
	{ PI_ETH_IPR, 1 }, { PI_ETH_PORTR, 1 }, { PI_ETH_NAMER, 1 }, { PI_PRESETSEL, 1 },
	{ PI_SCENESEL, 1 }, { 0, 0 }
};

static void qpush(Sim *s, const uint8_t *p, int n)
{
	if (s->qlen + n + 2 > QCAP)
		return;
	s->q[s->qlen++] = (uint8_t)(n >> 8);
	s->q[s->qlen++] = (uint8_t)n;
	memcpy(s->q + s->qlen, p, (size_t)n);
	s->qlen += n;
}

static void scpy(char *d, const char *src)
{
	strncpy(d, src, NAMELEN);
	d[NAMELEN] = 0;
}

static int portidx(int type, int n)
{
	switch (type) {
	case PT_DIN: return n;
	case PT_USBD: return S_NDIN + n;
	case PT_USBH: return S_NDIN + S_NUSBD + n;
	case PT_ETH: return S_NDIN + S_NUSBD + S_NUSBH + n;
	case PT_CTRL: return S_NDIN + S_NUSBD + S_NUSBH + S_NETH + n;
	}
	return 0;
}

static void route_on(SimPreset *pr, int src, int dst)
{
	pr->route[src - 1][(dst - 1) / 8] |= (uint8_t)(1 << ((dst - 1) % 8));
}

static void preset_default(const Sim *s, SimPreset *pr, int n)
{
	int i, c, e;

	memset(pr, 0, sizeof(*pr));
	pr->magic = magic_p;
	sprintf(pr->name, "Preset %d", n);
	for (i = 0; i < SNP; i++) {
		pr->enable[i] = s->g.gp[i].support & (PSUP_IN | PSUP_OUT);
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++) {
				pr->remapin[i][c][e] = (uint8_t)(c + 1);
				pr->remapout[i][c][e] = (uint8_t)(c + 1);
			}
	}
	for (i = 1; i <= S_NDININ; i++)
		route_on(pr, portidx(PT_DIN, i), portidx(PT_USBD, i));
	for (i = 1; i <= S_NDIN; i++)
		route_on(pr, portidx(PT_USBD, i), portidx(PT_DIN, i));
}

static SimPreset *flash_get(Sim *s, int n)
{
	if (s->flash[n - 1])
		return s->flash[n - 1];
	preset_default(s, s->tmp, n);
	return s->tmp;
}

static void set_uhm(UsbDev *u, uint16_t vid, uint16_t pid, const char *vn, const char *pn,
	int nin, int nout, int ident)
{
	memset(u, 0, sizeof(*u));
	u->vid = vid;
	u->pid = pid;
	scpy(u->vname, vn);
	scpy(u->pname, pn);
	u->nin = (uint8_t)nin;
	u->nout = (uint8_t)nout;
	u->ident = (uint8_t)ident;
}

static void factory(Sim *s)
{
	MioHw *h;
	SimGPort *g;
	int i, k;

	for (i = 0; i < S_PRESETS; i++) {
		free(s->flash[i]);
		s->flash[i] = NULL;
	}
	memset(&s->g, 0, sizeof(s->g));
	s->g.magic = magic_g;
	scpy(s->g.devname, "mioXL");
	for (i = 0; i < S_NDININ; i++)
		sprintf(s->g.hw[HWT_DININ][i].name, "DIN In %d", i + 1);
	for (i = 0; i < S_NDIN; i++)
		sprintf(s->g.hw[HWT_DINOUT][i].name, "DIN Out %d", i + 1);
	h = &s->g.hw[HWT_USBD][0];
	scpy(h->name, "USB Device");
	h->usbdflags = 0x03;
	h->usbdconnect = 1;
	h->usbdmax = S_NUSBD;
	h->usbdcount = S_NUSBD;
	h = &s->g.hw[HWT_USBH][0];
	scpy(h->name, "USB Host");
	h->jacks = 10;
	h->uhmax = S_NUSBH;
	h->uhcount = S_NUSBH;
	h->uhmultimax = 4;
	h = &s->g.hw[HWT_ETH][0];
	scpy(h->name, "Ethernet");
	h->mac[0] = 0x02;
	h->mac[3] = 0xDE;
	h->mac[4] = 0x30;
	h->mac[5] = 0x01;
	h->ethconnect = 1;
	h->curip[0] = 0xC0A8012FUL;
	h->curip[1] = 0xFFFFFF00UL;
	h->curip[2] = 0xC0A80101UL;
	scpy(h->ethdevname, "mioXL");
	h->ipmode = 1;
	h->staticip[0] = 0xC0A80164UL;
	h->staticip[1] = 0xFFFFFF00UL;
	h->staticip[2] = 0xC0A80101UL;
	h->ethmax = S_NETH;
	h->ethcount = 8;

	for (i = 0; i < SNP; i++) {
		g = &s->g.gp[i];
		if (i < S_NDIN) {
			k = i + 1;
			g->type = PT_DIN;
			g->id1 = (uint8_t)(k <= S_NDININ ? k : 0);
			g->id2 = (uint8_t)k;
			g->support = (uint8_t)((k <= S_NDININ ? PSUP_IN : 0) | PSUP_OUT | PSUP_RUNSTAT);
			sprintf(g->namein, "DIN %d", k);
		} else if (i < S_NDIN + S_NUSBD) {
			k = i - S_NDIN + 1;
			g->type = PT_USBD;
			g->id1 = 1;
			g->id2 = (uint8_t)k;
			g->support = PSUP_IN | PSUP_OUT;
			sprintf(g->namein, "USB %d", k);
			sprintf(g->usbdname, "mioXL %d", k);
		} else if (i < S_NDIN + S_NUSBD + S_NUSBH) {
			k = i - S_NDIN - S_NUSBD + 1;
			g->type = PT_USBH;
			g->id1 = 1;
			g->id2 = (uint8_t)k;
			g->support = PSUP_IN | PSUP_OUT;
			strcpy(g->namein, "USB Host");
		} else if (i < S_NDIN + S_NUSBD + S_NUSBH + S_NETH) {
			k = i - S_NDIN - S_NUSBD - S_NUSBH + 1;
			g->type = PT_ETH;
			g->id1 = 1;
			g->id2 = (uint8_t)k;
			g->support = PSUP_IN | PSUP_OUT;
			sprintf(g->namein, "RTP %d", k);
			g->ethflags = k == 1 ? ETHF_ENABLE : 0;
			g->ethport = (uint16_t)(5004 + 2 * (k - 1));
			sprintf(g->ethname, "mioXL %d", k);
		} else {
			g->type = PT_CTRL;
			g->id1 = 1;
			g->id2 = CT_PRESETSCENE;
			g->support = PSUP_OUT;
			strcpy(g->namein, "Preset Select");
			g->psel.chmask = 0x8000;
			g->psel.max = 0x7F;
			g->psel.on = 0x40;
			g->ssel = g->psel;
		}
		g->active = 1;
		strcpy(g->nameout, g->namein);
	}
}

static void demo_setup(Sim *s)
{
	static const char *din[] = { "Atari STe", "JX-8P", "TX81Z", "Drum Machine",
		"Keyboard", "Sampler", "Mixer", "Effects" };
	SimPreset *p;
	SimGPort *g;
	int i, k;

	scpy(s->g.devname, "mioXL Demo");
	scpy(s->g.hw[HWT_ETH][0].ethdevname, "mioXL-Demo");
	for (i = 0; i < 8; i++) {
		strcpy(s->g.gp[i].namein, din[i]);
		strcpy(s->g.gp[i].nameout, din[i]);
	}
	g = &s->g.gp[portidx(PT_USBH, 1) - 1];
	g->uhreserve = 1;
	g->uhr = s->uhm[0];
	g->uhportnumr = 1;
	strcpy(g->namein, "KeyStation 49");
	strcpy(g->nameout, g->namein);
	g = &s->g.gp[portidx(PT_USBH, 2) - 1];
	g->uhreserve = 1;
	set_uhm(&g->uhr, 0x0A12, 0x0042, "Vintage Gear", "Old Synth", 1, 1, 0);
	g->uhportnumr = 1;
	strcpy(g->namein, "Old Synth");
	strcpy(g->nameout, g->namein);
	g = &s->g.gp[portidx(PT_ETH, 2) - 1];
	g->ethflags = ETHF_ENABLE | ETHF_INITIATOR | ETHF_BYNAME;
	strcpy(g->ethnamer, "Studio-Mac");

	for (k = 1; k <= 3; k++) {
		p = (SimPreset *)malloc(sizeof(SimPreset));
		if (!p)
			return;
		preset_default(s, p, k);
		s->flash[k - 1] = p;
	}
	p = s->flash[0];
	strcpy(p->name, "Studio");
	route_on(p, 1, 2);
	route_on(p, 1, 3);
	route_on(p, 1, 4);
	route_on(p, 5, 1);
	route_on(p, portidx(PT_USBH, 1), 1);
	route_on(p, portidx(PT_USBH, 1), portidx(PT_USBD, 3));
	route_on(p, portidx(PT_ETH, 1), 3);
	p->sysin[4][0] = SYS1_CLOCK;
	p->sysin[4][1] = SYS2_ASENSE;
	p->featin[4] = FEAT_SYSFLT;
	p->chout[1][9] = CHF_PC;
	p->featout[1] = FEAT_CHFLT;
	for (i = 0; i < NREMAP; i++)
		p->remapin[portidx(PT_USBH, 1) - 1][0][i] = 2;
	p->featin[portidx(PT_USBH, 1) - 1] = FEAT_REMAP;
	strcpy(s->flash[1]->name, "Live");
	route_on(s->flash[1], 5, 2);
	route_on(s->flash[1], 5, 3);
	strcpy(s->flash[2]->name, "Sequencer");
	for (i = 2; i <= 8; i++)
		route_on(s->flash[2], 1, i);
	s->presetnum = 1;
}

static void boot(Sim *s)
{
	SimGPort *g;
	int i;

	if (!s->area[0])
		return;
	*s->area[0] = *flash_get(s, s->presetnum);
	preset_default(s, s->area[1], 1);
	for (i = 0; i < SNP; i++) {
		g = &s->g.gp[i];
		switch (g->type) {
		case PT_USBD:
			g->active = g->id2 <= s->g.hw[HWT_USBD][0].usbdcount;
			g->connect = g->active && s->g.hw[HWT_USBD][0].usbdconnect;
			break;
		case PT_USBH:
			g->active = g->id2 <= s->g.hw[HWT_USBH][0].uhcount;
			g->connect = (uint8_t)(g->active && g->uhm);
			break;
		case PT_ETH:
			g->active = g->id2 <= s->g.hw[HWT_ETH][0].ethcount;
			g->connect = (uint8_t)(g->active && g->id2 == 1);
			break;
		default:
			g->connect = g->active;
		}
	}
	s->opmode = s->bootopmode;
	s->deaf = 0;
	s->notify = 0;
	s->bk.active = 0;
	s->rs.active = 0;
}

static void hosted_setup(Sim *s)
{
	SimGPort *g;

	memset(s->uhm, 0, sizeof(s->uhm));
	set_uhm(&s->uhm[0], 0x1F3A, 0x0049, "Demo Instruments", "KeyStation 49", 1, 1, 1);
	set_uhm(&s->uhm[1], 0x1F3A, 0x0100, "Demo Instruments", "PadMaster", 2, 2, 2);
	g = &s->g.gp[portidx(PT_USBH, 1) - 1];
	g->uhm = 1;
	g->uhportnum = 1;
	g = &s->g.gp[portidx(PT_USBH, 3) - 1];
	g->uhm = 2;
	g->uhportnum = 1;
	g = &s->g.gp[portidx(PT_USBH, 4) - 1];
	g->uhm = 2;
	g->uhportnum = 2;
}

Sim *sim_new(void)
{
	Sim *s = (Sim *)calloc(1, sizeof(Sim));

	if (!s)
		return NULL;
	s->area[0] = (SimPreset *)malloc(sizeof(SimPreset));
	s->area[1] = (SimPreset *)malloc(sizeof(SimPreset));
	s->tmp = (SimPreset *)malloc(sizeof(SimPreset));
	if (!s->area[0] || !s->area[1] || !s->tmp) {
		sim_free(s);
		return NULL;
	}
	s->devoutmax = S_DEVOUT;
	s->bootopmode = 1;
	factory(s);
	hosted_setup(s);
	demo_setup(s);
	boot(s);
	return s;
}

void sim_free(Sim *s)
{
	int i;

	if (!s)
		return;
	for (i = 0; i < S_PRESETS; i++) {
		free(s->flash[i]);
		free(s->rs.p[i]);
	}
	free(s->area[0]);
	free(s->area[1]);
	free(s->tmp);
	free(s->bk.enc);
	free(s->rs.pk);
	free(s->rs.g);
	free(s);
}

int sim_is_deaf(const Sim *s)
{
	return s->deaf || s->dead;
}

static void rhdr(Sim *s, MsgB *b, const MioMsg *req, uint8_t mc, uint8_t dc)
{
	mb_init(b, s->txb, SX_MAX, S_PID, SIM_SERIAL, req->sess, req->trans);
	mb_class(b, mc, dc);
}

static int push(Sim *s, MsgB *b)
{
	int n = mb_end(b);

	if (n > 0)
		qpush(s, s->txb, n);
	return n;
}

static void ack(Sim *s, const MioMsg *req, int code)
{
	MsgB b;

	rhdr(s, &b, req, MC_ACK, DC_NULL);
	mb_byte(&b, req->mclass);
	mb_byte(&b, req->dclass);
	mb_byte(&b, (uint8_t)code);
	push(s, &b);
}

static int validname(const uint8_t *d, int n, int max)
{
	int i;

	if (n > max)
		return ACK_PARMVAL;
	for (i = 0; i < n; i++)
		if (d[i] < 0x20 || d[i] > 0x7E)
			return ACK_NAMECHR;
	return 0;
}

static void putname(char *dst, const uint8_t *d, int n)
{
	memcpy(dst, d, (size_t)n);
	dst[n] = 0;
}

static int vstr(uint8_t *v, const char *str)
{
	int n = (int)strlen(str);

	memcpy(v, str, (size_t)n);
	return n;
}

static int lookup_flags(uint8_t dc, uint8_t id)
{
	int i;

#define LK(t) for (i = 0; t[i].id; i++) if (t[i].id == id) return t[i].f | 0x100; return 0
	switch (dc) {
	case DC_DEVINFO: LK(pd_devinfo);
	case DC_DEVFEAT: LK(pd_devfeat);
	case DC_HWINFO: LK(pd_hw);
	case DC_MIDIINFO: LK(pd_midiinfo);
	case DC_PORTINFO: LK(pd_port);
	}
#undef LK
	return 0;
}

static int val_devinfo(Sim *s, uint8_t id, uint8_t *v, int *n)
{
	*n = 1;
	switch (id) {
	case DI_PRODUCTNAME: *n = vstr(v, "mioXL"); break;
	case DI_MFGNAME: *n = vstr(v, "iConnectivity"); break;
	case DI_MODELNUMBER: *n = vstr(v, "MIOXL-DEMO"); break;
	case DI_SERIAL: *n = vstr(v, "DEMO-0001"); break;
	case DI_FWVER: v[0] = 1; v[1] = 0; v[2] = 0; v[3] = 0; *n = 4; break;
	case DI_HWVER: v[0] = 1; v[1] = 0; *n = 2; break;
	case DI_DEVNAMEMAX: v[0] = S_DEVNAMEMAX; break;
	case DI_USERDATAMAX: v[0] = 0; break;
	case DI_DININ: v[0] = S_NDININ; break;
	case DI_DINOUT: v[0] = S_NDIN; break;
	case DI_USBD: v[0] = 1; break;
	case DI_USBH: v[0] = 1; break;
	case DI_ETH: v[0] = 1; break;
	case DI_CTRL: v[0] = 0; break;
	case DI_HWNAMEMAX: v[0] = S_NAMEMAX; break;
	case DI_DEVINSIZEMAX: enc7(v, S_DEVIN, 2); *n = 2; break;
	case DI_DEVOUTSIZEMAX: enc7(v, (uint32_t)s->devoutmax, 2); *n = 2; break;
	case DI_OPMODE: v[0] = s->opmode; break;
	case DI_MIDIPORT: v[0] = S_MYPORT; v[1] = PT_DIN; v[2] = 1; v[3] = 1; *n = 4; break;
	case DI_PRESETMAX: v[0] = S_PRESETS; break;
	case DI_PRESETNAMEMAX: v[0] = S_NAMEMAX; break;
	case DI_PRESETUSERMAX: v[0] = 0; break;
	case DI_SCENEMAX: v[0] = 1; break;
	case DI_SHADOWMAX: v[0] = 1; break;
	case DI_NOTIFYTIMEOUT: v[0] = 5; break;
	case DI_DEVNAME: *n = vstr(v, s->g.devname); break;
	default: return ACK_PARMID;
	}
	return 0;
}

static int val_devfeat(Sim *s, int area, int preset, uint8_t id, uint8_t *v, int *n)
{
	*n = 1;
	switch (id) {
	case DF_PRESETNUM: v[0] = s->presetnum; break;
	case DF_PRESETNAME:
		if (preset) {
			if (preset > S_PRESETS)
				return ACK_ARGVAL;
			*n = vstr(v, flash_get(s, preset)->name);
		} else {
			*n = vstr(v, s->area[area]->name);
		}
		break;
	default: return ACK_PARMID;
	}
	return 0;
}

static int hwmax(int type)
{
	switch (type) {
	case HWT_DININ: return S_NDININ;
	case HWT_DINOUT: return S_NDIN;
	case HWT_USBD:
	case HWT_USBH:
	case HWT_ETH: return 1;
	}
	return 0;
}

static int val_hw(Sim *s, int type, int hid, int uhm, uint8_t id, uint8_t *v, int *n)
{
	MioHw *h = &s->g.hw[type][hid - 1];
	UsbDev *u;
	uint8_t le[6];
	int i;

	*n = 1;
	if (id == HW_NAME) {
		*n = vstr(v, h->name);
		return 0;
	}
	if (id >= HW_USBDFLAGS && id <= HW_USBDPORTCOUNT && type != HWT_USBD)
		return ACK_PARMID;
	if (id >= HW_USBHJACKS && id <= HW_UHM_IDENT && type != HWT_USBH)
		return ACK_PARMID;
	if (id >= HW_ETHMAC && id <= HW_ETHPORTCOUNT && type != HWT_ETH)
		return ACK_PARMID;
	if (id >= HW_UHM_VID && id <= HW_UHM_IDENT) {
		if (uhm < 1 || uhm > h->uhcount || uhm > S_NUSBH)
			return ACK_NOARG;
		u = &s->uhm[uhm - 1];
	} else {
		u = NULL;
	}
	switch (id) {
	case HW_USBDFLAGS: v[0] = h->usbdflags; break;
	case HW_USBDCONNECT: v[0] = h->usbdconnect; break;
	case HW_USBDPORTMAX: v[0] = h->usbdmax; break;
	case HW_USBDPORTCOUNT: v[0] = h->usbdcount; break;
	case HW_USBHJACKS: v[0] = h->jacks; break;
	case HW_USBHPORTMAX: v[0] = h->uhmax; break;
	case HW_USBHPORTCOUNT: v[0] = h->uhcount; break;
	case HW_USBHMULTIMAX: v[0] = h->uhmultimax; break;
	case HW_USBHMULTIROUTE: v[0] = h->uhmultiroute; break;
	case HW_UHM_VID: enc7(v, u->vid, 3); *n = 3; break;
	case HW_UHM_PID: enc7(v, u->pid, 3); *n = 3; break;
	case HW_UHM_VNAME: *n = vstr(v, u->vname); break;
	case HW_UHM_PNAME: *n = vstr(v, u->pname); break;
	case HW_UHM_SERIAL: *n = vstr(v, u->serial); break;
	case HW_UHM_IN: v[0] = u->nin; break;
	case HW_UHM_OUT: v[0] = u->nout; break;
	case HW_UHM_IDENT: v[0] = u->ident; break;
	case HW_ETHMAC:
		for (i = 0; i < 6; i++)
			le[i] = h->mac[5 - i];
		encbax2(v, le, 6);
		*n = 12;
		break;
	case HW_ETHCONNECT: v[0] = h->ethconnect; break;
	case HW_ETHCURIP:
		for (i = 0; i < 3; i++)
			enc7(v + 5 * i, h->ipmode ? h->curip[i] : h->staticip[i], 5);
		*n = 15;
		break;
	case HW_ETHDEVNAME: *n = vstr(v, h->ethdevname); break;
	case HW_ETHIPMODE: v[0] = h->ipmode; break;
	case HW_ETHSTATICIP:
		for (i = 0; i < 3; i++)
			enc7(v + 5 * i, h->staticip[i], 5);
		*n = 15;
		break;
	case HW_ETHPORTMAX: v[0] = h->ethmax; break;
	case HW_ETHPORTCOUNT: v[0] = h->ethcount; break;
	default: return ACK_PARMID;
	}
	return 0;
}

static int val_midiinfo(Sim *s, uint8_t id, uint8_t *v, int *n)
{
	uint8_t bits[MAXPORTS / 8];
	long t;
	int i;

	*n = 1;
	switch (id) {
	case MI_PORTCOUNT: v[0] = SNP; break;
	case MI_DIN: v[0] = S_NDIN; break;
	case MI_CTRL: v[0] = 1; break;
	case MI_USBD: v[0] = S_NUSBD; break;
	case MI_USBH: v[0] = S_NUSBH; break;
	case MI_ETH: v[0] = S_NETH; break;
	case MI_PORTNAMEMAX: v[0] = S_NAMEMAX; break;
	case MI_USBDNAMEMAX: v[0] = S_NAMEMAX; break;
	case MI_ETHNAMEMAX: v[0] = S_ETHNAMEMAX; break;
	case MI_FEATURES: v[0] = S_FEATURES; break;
	case MI_MONIN:
	case MI_MONOUT:
		memset(bits, 0, sizeof(bits));
		t = plat_ms() / 150;
		for (i = 0; i < SNP; i++) {
			SimPreset *pr = s->area[0];
			int busy = (i == 0 || i == 4 || i == portidx(PT_USBH, 1) - 1
				|| i == portidx(PT_USBD, 1) - 1);
			if (id == MI_MONOUT) {
				int src;
				busy = 0;
				for (src = 0; src < SNP; src++)
					if ((pr->route[src][i / 8] >> (i % 8)) & 1)
						busy |= (src == 0 || src == 4 || src == portidx(PT_USBH, 1) - 1);
			}
			if (busy && ((t + i * 7) % 5) < 3)
				bits[i / 8] |= (uint8_t)(1 << (i % 8));
		}
		*n = bitmap_len(SNP);
		encbax2(v, bits, *n / 2);
		break;
	default: return ACK_PARMID;
	}
	return 0;
}

static int sel_val(const Selector *sel, uint8_t *v)
{
	v[0] = 1; v[1] = sel->flags;
	v[2] = 2; enc7(v + 3, sel->chmask, 3);
	v[6] = 3; v[7] = sel->cc;
	v[8] = 4; v[9] = sel->min;
	v[10] = 5; v[11] = sel->max;
	v[12] = 6; v[13] = sel->on;
	return 14;
}

static int typeok(uint8_t id, int type)
{
	if (id == PI_USBDNAME)
		return type == PT_USBD;
	if (id >= PI_UH_VID && id <= PI_UH_PORTNUMR)
		return type == PT_USBH;
	if (id >= PI_ETH_FLAGS && id <= PI_ETH_NAMER)
		return type == PT_ETH;
	if (id == PI_PRESETSEL || id == PI_SCENESEL)
		return type == PT_CTRL;
	return 1;
}

static int val_port(Sim *s, int area, int p, int ch, uint8_t id, uint8_t *v, int *n)
{
	SimGPort *g = &s->g.gp[p - 1];
	SimPreset *pr = s->area[area];
	const UsbDev *u = g->uhm ? &s->uhm[g->uhm - 1] : NULL;
	static const UsbDev none;
	int i = p - 1, c = ch - 1, e;

	if (!typeok(id, g->type))
		return ACK_PARMID;
	if (!u)
		u = &none;
	*n = 1;
	switch (id) {
	case PI_TYPE: v[0] = g->type; break;
	case PI_IDENT: v[0] = g->id1; v[1] = g->id2; *n = 2; break;
	case PI_CONNECT: v[0] = g->connect; break;
	case PI_ACTIVE: v[0] = g->active; break;
	case PI_SUPPORT: v[0] = g->support; break;
	case PI_ENABLE: v[0] = pr->enable[i]; break;
	case PI_ROUTE:
		*n = bitmap_len(SNP);
		encbax2(v, pr->route[i], *n / 2);
		break;
	case PI_FEATIN: v[0] = pr->featin[i]; break;
	case PI_FEATOUT: v[0] = pr->featout[i]; break;
	case PI_NAMEIN: *n = vstr(v, g->namein); break;
	case PI_NAMEOUT: *n = vstr(v, g->nameout); break;
	case PI_SYSIN:
	case PI_SYSOUT:
		v[0] = 1;
		v[1] = id == PI_SYSIN ? pr->sysin[i][0] : pr->sysout[i][0];
		v[2] = 2;
		v[3] = id == PI_SYSIN ? pr->sysin[i][1] : pr->sysout[i][1];
		*n = 4;
		break;
	case PI_CHIN:
	case PI_CHOUT:
		v[0] = 1;
		v[1] = id == PI_CHIN ? pr->chin[i][c] : pr->chout[i][c];
		*n = 2;
		break;
	case PI_REMAPIN:
	case PI_REMAPOUT:
		for (e = 0; e < NREMAP; e++) {
			v[2 * e] = (uint8_t)(e + 1);
			v[2 * e + 1] = id == PI_REMAPIN ? pr->remapin[i][c][e] : pr->remapout[i][c][e];
		}
		*n = 14;
		break;
	case PI_USBDNAME: *n = vstr(v, g->usbdname); break;
	case PI_UH_VID: enc7(v, u->vid, 3); *n = 3; break;
	case PI_UH_PID: enc7(v, u->pid, 3); *n = 3; break;
	case PI_UH_VNAME: *n = vstr(v, u->vname); break;
	case PI_UH_PNAME: *n = vstr(v, u->pname); break;
	case PI_UH_SERIAL: *n = vstr(v, u->serial); break;
	case PI_UH_IN: v[0] = u->nin; break;
	case PI_UH_OUT: v[0] = u->nout; break;
	case PI_UH_IDENT: v[0] = u->ident; break;
	case PI_UH_PORTNUM: v[0] = g->uhm ? g->uhportnum : 0; break;
	case PI_UH_RESERVE: v[0] = g->uhreserve; break;
	case PI_UH_VIDR: enc7(v, g->uhr.vid, 3); *n = 3; break;
	case PI_UH_PIDR: enc7(v, g->uhr.pid, 3); *n = 3; break;
	case PI_UH_VNAMER: *n = vstr(v, g->uhr.vname); break;
	case PI_UH_PNAMER: *n = vstr(v, g->uhr.pname); break;
	case PI_UH_SERIALR: *n = vstr(v, g->uhr.serial); break;
	case PI_UH_PORTNUMR: v[0] = g->uhportnumr; break;
	case PI_ETH_FLAGS: v[0] = g->ethflags; break;
	case PI_ETH_PORT: enc7(v, g->ethport, 3); *n = 3; break;
	case PI_ETH_NAME: *n = vstr(v, g->ethname); break;
	case PI_ETH_NAMEN: *n = vstr(v, g->active ? g->ethname : ""); break;
	case PI_ETH_IPX: enc7(v, g->connect ? 0xC0A80114UL : 0, 5); *n = 5; break;
	case PI_ETH_PORTX: enc7(v, g->connect ? 5004 : 0, 3); *n = 3; break;
	case PI_ETH_NAMEX: *n = vstr(v, g->connect ? "Studio-Mac" : ""); break;
	case PI_ETH_IPR: enc7(v, g->ethipr, 5); *n = 5; break;
	case PI_ETH_PORTR: enc7(v, g->ethportr, 3); *n = 3; break;
	case PI_ETH_NAMER: *n = vstr(v, g->ethnamer); break;
	case PI_PRESETSEL: *n = sel_val(&g->psel, v); break;
	case PI_SCENESEL: *n = sel_val(&g->ssel, v); break;
	default: return ACK_PARMID;
	}
	return 0;
}

static void get_args(const MioMsg *msg, int *a)
{
	BlkIter bi;
	MioBlk b;
	ItemIter ii;
	MioItem it;
	int i;

	for (i = 0; i < 16; i++)
		a[i] = -1;
	bi_init(&bi, msg);
	while (bi_next(&bi, &b)) {
		if (b.type != DB_ARGVAL)
			continue;
		ii_init(&ii, &b);
		while (ii_next(&ii, &it))
			if (it.id < 16)
				a[it.id] = it.val;
	}
}

static int check_args(Sim *s, uint8_t dc, const int *a)
{
	if (a[ARG_AREA] > 1)
		return ACK_ARGVAL;
	switch (dc) {
	case DC_DEVINFO:
	case DC_MIDIINFO:
		break;
	case DC_DEVFEAT:
		if (a[ARG_PRESET] == 0 || a[ARG_PRESET] > S_PRESETS)
			return ACK_ARGVAL;
		break;
	case DC_HWINFO:
		if (a[ARG_HWTYPE] < 0 || a[ARG_HWID] < 0)
			return ACK_NOARG;
		if (a[ARG_HWTYPE] < 1 || a[ARG_HWTYPE] > 6)
			return ACK_ARGVAL;
		if (a[ARG_HWID] < 1 || a[ARG_HWID] > hwmax(a[ARG_HWTYPE]))
			return ACK_ARGVAL;
		break;
	case DC_PORTINFO:
		if (a[ARG_PORT] < 0)
			return ACK_NOARG;
		if (a[ARG_PORT] < 1 || a[ARG_PORT] > SNP)
			return ACK_ARGVAL;
		if (a[ARG_CHANNEL] == 0 || a[ARG_CHANNEL] > 16)
			return ACK_ARGVAL;
		break;
	default:
		return ACK_DCLASS;
	}
	(void)s;
	return 0;
}

static int value(Sim *s, uint8_t dc, const int *a, uint8_t id, uint8_t *v, int *n)
{
	int area = a[ARG_AREA] > 0 ? a[ARG_AREA] : 0;

	switch (dc) {
	case DC_DEVINFO: return val_devinfo(s, id, v, n);
	case DC_DEVFEAT: return val_devfeat(s, area, a[ARG_PRESET] > 0 ? a[ARG_PRESET] : 0, id, v, n);
	case DC_HWINFO: return val_hw(s, a[ARG_HWTYPE], a[ARG_HWID], a[ARG_USBHMIDI], id, v, n);
	case DC_MIDIINFO: return val_midiinfo(s, id, v, n);
	case DC_PORTINFO:
		return val_port(s, area, a[ARG_PORT], a[ARG_CHANNEL] > 0 ? a[ARG_CHANNEL] : 1, id, v, n);
	}
	return ACK_DCLASS;
}

static void echo_args(MsgB *b, const MioMsg *req)
{
	BlkIter bi;
	MioBlk blk;
	ItemIter ii;
	MioItem it;

	bi_init(&bi, req);
	while (bi_next(&bi, &blk)) {
		if (blk.type != DB_ARGVAL)
			continue;
		mb_blk(b, DB_ARGVAL);
		ii_init(&ii, &blk);
		while (ii_next(&ii, &it))
			mb_arg(b, it.id, it.val);
		mb_blkend(b);
		return;
	}
}

static void on_getparmval(Sim *s, const MioMsg *req)
{
	BlkIter bi;
	MioBlk blk;
	ItemIter ii;
	MioItem it;
	MsgB b;
	uint8_t v[128];
	int a[16], code, n, len;

	get_args(req, a);
	code = check_args(s, req->dclass, a);
	if (code) {
		ack(s, req, code);
		return;
	}
	rhdr(s, &b, req, MC_RETPARMVAL, req->dclass);
	echo_args(&b, req);
	mb_blk(&b, DB_PARMVAL);
	bi_init(&bi, req);
	while (bi_next(&bi, &blk)) {
		if (blk.type != DB_PARMLIST)
			continue;
		ii_init(&ii, &blk);
		while (ii_next(&ii, &it)) {
			n = 0;
			code = value(s, req->dclass, a, it.id, v, &n);
			if (code) {
				ack(s, req, code);
				return;
			}
			if ((b.len - b.blkpos) + n + 2 > 0x7F) {
				mb_blkend(&b);
				mb_blk(&b, DB_PARMVAL);
			}
			mb_item(&b, it.id);
			mb_bytes(&b, v, n);
			mb_itemend(&b);
		}
	}
	mb_blkend(&b);
	len = mb_end(&b);
	if (len < 0 || len > s->devoutmax) {
		ack(s, req, ACK_OUTTOOBIG);
		return;
	}
	qpush(s, s->txb, len);
}

static void on_getparmdef(Sim *s, const MioMsg *req)
{
	MsgB b;
	int i;

#define PD(t) for (i = 0; t[i].id; i++) mb_pdef(&b, t[i].id, t[i].f)
	rhdr(s, &b, req, MC_RETPARMDEF, req->dclass);
	mb_blk(&b, DB_PARMDEF);
	switch (req->dclass) {
	case DC_DEVINFO: PD(pd_devinfo); break;
	case DC_DEVFEAT: PD(pd_devfeat); break;
	case DC_HWINFO: PD(pd_hw); break;
	case DC_MIDIINFO: PD(pd_midiinfo); break;
	case DC_PORTINFO: PD(pd_port); break;
	default:
		ack(s, req, ACK_DCLASS);
		return;
	}
#undef PD
	mb_blkend(&b);
	push(s, &b);
}

static void on_getcmddef(Sim *s, const MioMsg *req)
{
	static const uint8_t defs[][8] = {
		{ CMD_DEVMODE, 5, DM_REBOOT, DM_BOOTLOADER, DM_ERASE, DM_ERASEBL, DM_SHUTDOWN },
		{ CMD_SAVELOAD, 6, SL_SAVEGP, SL_SAVEGLOBAL, SL_SAVEPRESET, SL_LOADGP, SL_LOADGLOBAL, SL_LOADPRESET },
		{ CMD_SETGROUP, 1, SG_RESET },
		{ CMD_BULKREQ, 5, BR_ALL, BR_PRESETALL, BR_GLOBAL, BR_PRESET, BR_GLOBALPRESET },
		{ CMD_NOTIFY, 2, NT_REGISTER, NT_UNREGISTER }
	};
	MsgB b;
	int i, k;

	rhdr(s, &b, req, MC_RETCMDDEF, DC_NULL);
	mb_blk(&b, DB_CMDDEF);
	for (i = 0; i < 5; i++) {
		mb_item(&b, defs[i][0]);
		for (k = 0; k < defs[i][1]; k++)
			mb_itemval(&b, defs[i][2 + k]);
		mb_itemend(&b);
	}
	mb_blkend(&b);
	push(s, &b);
}

static int set_sel(Selector *sel, const uint8_t *d, int n)
{
	Selector t = *sel;
	int i = 0;

	while (i < n) {
		if (i + 1 >= n)
			return ACK_PARMVAL;
		switch (d[i]) {
		case 1: t.flags = d[i + 1] & 0x0F; i += 2; break;
		case 2:
			if (i + 4 > n)
				return ACK_PARMVAL;
			t.chmask = (uint16_t)dec7(d + i + 1, 3);
			i += 4;
			break;
		case 3: t.cc = d[i + 1]; i += 2; break;
		case 4: t.min = d[i + 1]; i += 2; break;
		case 5: t.max = d[i + 1]; i += 2; break;
		case 6: t.on = d[i + 1]; i += 2; break;
		default: return ACK_SUBID;
		}
	}
	*sel = t;
	return 0;
}

static int set_port(Sim *s, int area, int p, int ch, uint8_t id, const uint8_t *d, int n)
{
	SimGPort *g = &s->g.gp[p - 1];
	SimPreset *pr = s->area[area];
	int i = p - 1, c = ch - 1, k, code;
	uint8_t tmp[MAXPORTS / 8];

	if (!typeok(id, g->type))
		return ACK_PARMID;
	switch (id) {
	case PI_ACTIVE:
		if (g->type != PT_DIN && g->type != PT_CTRL)
			return ACK_PARMID;
		if (n != 1 || d[0] > 1)
			return ACK_PARMVAL;
		g->active = d[0];
		g->connect = d[0];
		break;
	case PI_ENABLE:
		if (n != 1 || (d[0] & ~g->support))
			return ACK_PARMVAL;
		pr->enable[i] = d[0];
		break;
	case PI_ROUTE:
		if (n != bitmap_len(SNP))
			return ACK_PARMVAL;
		memset(tmp, 0, sizeof(tmp));
		decbax2(tmp, d, n);
		for (k = SNP; k < MAXPORTS; k++)
			tmp[k / 8] &= (uint8_t)~(1 << (k % 8));
		memcpy(pr->route[i], tmp, sizeof(tmp));
		break;
	case PI_FEATIN:
	case PI_FEATOUT:
		if (n != 1 || (d[0] & ~S_FEATURES))
			return ACK_PARMVAL;
		if (id == PI_FEATIN)
			pr->featin[i] = d[0];
		else
			pr->featout[i] = d[0];
		break;
	case PI_NAMEIN:
	case PI_NAMEOUT:
	case PI_USBDNAME:
		code = validname(d, n, S_NAMEMAX);
		if (code)
			return code;
		putname(id == PI_NAMEIN ? g->namein : id == PI_NAMEOUT ? g->nameout : g->usbdname, d, n);
		break;
	case PI_SYSIN:
	case PI_SYSOUT:
		if (n != 2 && n != 4)
			return ACK_PARMVAL;
		for (k = 0; k < n; k += 2) {
			if (d[k] < 1 || d[k] > 2)
				return ACK_SUBID;
			if (d[k] == 2 && (d[k + 1] & 0xF0))
				return ACK_SUBVAL;
		}
		for (k = 0; k < n; k += 2) {
			if (id == PI_SYSIN)
				pr->sysin[i][d[k] - 1] = d[k + 1];
			else
				pr->sysout[i][d[k] - 1] = d[k + 1];
		}
		break;
	case PI_CHIN:
	case PI_CHOUT:
		if (n != 2 || d[0] != 1)
			return ACK_SUBID;
		if (id == PI_CHIN)
			pr->chin[i][c] = d[1];
		else
			pr->chout[i][c] = d[1];
		break;
	case PI_REMAPIN:
	case PI_REMAPOUT:
		if (n < 2 || (n & 1))
			return ACK_PARMVAL;
		for (k = 0; k < n; k += 2) {
			if (d[k] < 1 || d[k] > NREMAP)
				return ACK_SUBID;
			if (d[k + 1] < 1 || d[k + 1] > 16)
				return ACK_SUBVAL;
		}
		for (k = 0; k < n; k += 2) {
			if (id == PI_REMAPIN)
				pr->remapin[i][c][d[k] - 1] = d[k + 1];
			else
				pr->remapout[i][c][d[k] - 1] = d[k + 1];
		}
		break;
	case PI_UH_RESERVE:
		if (n != 1 || d[0] > 1)
			return ACK_PARMVAL;
		g->uhreserve = d[0];
		break;
	case PI_UH_VIDR:
	case PI_UH_PIDR:
		if (n != 3)
			return ACK_PARMVAL;
		if (id == PI_UH_VIDR)
			g->uhr.vid = (uint16_t)dec7(d, 3);
		else
			g->uhr.pid = (uint16_t)dec7(d, 3);
		break;
	case PI_UH_VNAMER:
	case PI_UH_PNAMER:
	case PI_UH_SERIALR:
		code = validname(d, n, NAMELEN);
		if (code)
			return code;
		putname(id == PI_UH_VNAMER ? g->uhr.vname : id == PI_UH_PNAMER ? g->uhr.pname
			: g->uhr.serial, d, n);
		break;
	case PI_UH_PORTNUMR:
		if (n != 1 || d[0] > 16)
			return ACK_PARMVAL;
		g->uhportnumr = d[0];
		break;
	case PI_ETH_FLAGS:
		if (n != 1 || (d[0] & ~7))
			return ACK_PARMVAL;
		g->ethflags = d[0];
		break;
	case PI_ETH_PORT:
	case PI_ETH_PORTR:
		if (n != 3)
			return ACK_PARMVAL;
		if (id == PI_ETH_PORT)
			g->ethport = (uint16_t)dec7(d, 3);
		else
			g->ethportr = (uint16_t)dec7(d, 3);
		break;
	case PI_ETH_NAME:
	case PI_ETH_NAMER:
		code = validname(d, n, S_ETHNAMEMAX);
		if (code)
			return code;
		putname(id == PI_ETH_NAME ? g->ethname : g->ethnamer, d, n);
		break;
	case PI_ETH_IPR:
		if (n != 5)
			return ACK_PARMVAL;
		g->ethipr = dec7(d, 5);
		break;
	case PI_PRESETSEL:
		return set_sel(&g->psel, d, n);
	case PI_SCENESEL:
		return set_sel(&g->ssel, d, n);
	default:
		return ACK_PARMID;
	}
	return 0;
}

static int set_hw(Sim *s, int type, int hid, uint8_t id, const uint8_t *d, int n)
{
	MioHw *h = &s->g.hw[type][hid - 1];
	int i, code;

	switch (id) {
	case HW_NAME:
		code = validname(d, n, S_NAMEMAX);
		if (code)
			return code;
		putname(h->name, d, n);
		return 0;
	case HW_USBDPORTCOUNT:
		if (type != HWT_USBD)
			return ACK_PARMID;
		if (n != 1 || d[0] < 1 || d[0] > h->usbdmax)
			return ACK_PARMVAL;
		h->usbdcount = d[0];
		return 0;
	case HW_USBHPORTCOUNT:
		if (type != HWT_USBH)
			return ACK_PARMID;
		if (n != 1 || d[0] < 1 || d[0] > h->uhmax)
			return ACK_PARMVAL;
		h->uhcount = d[0];
		return 0;
	case HW_USBHMULTIMAX:
		if (type != HWT_USBH)
			return ACK_PARMID;
		if (n != 1 || d[0] < 1 || d[0] > h->uhcount)
			return ACK_PARMVAL;
		h->uhmultimax = d[0];
		return 0;
	case HW_USBHMULTIROUTE:
		if (type != HWT_USBH)
			return ACK_PARMID;
		if (n != 1 || d[0] > 1)
			return ACK_PARMVAL;
		h->uhmultiroute = d[0];
		return 0;
	case HW_ETHIPMODE:
		if (type != HWT_ETH)
			return ACK_PARMID;
		if (n != 1 || d[0] > 1)
			return ACK_PARMVAL;
		h->ipmode = d[0];
		return 0;
	case HW_ETHSTATICIP:
		if (type != HWT_ETH)
			return ACK_PARMID;
		if (n != 15)
			return ACK_PARMVAL;
		for (i = 0; i < 3; i++)
			h->staticip[i] = dec7(d + 5 * i, 5);
		return 0;
	case HW_ETHPORTCOUNT:
		if (type != HWT_ETH)
			return ACK_PARMID;
		if (n != 1 || d[0] < 1 || d[0] > h->ethmax)
			return ACK_PARMVAL;
		h->ethcount = d[0];
		return 0;
	}
	return ACK_PARMID;
}

static int setval(Sim *s, uint8_t dc, const int *a, uint8_t id, const uint8_t *d, int n)
{
	int area = a[ARG_AREA] > 0 ? a[ARG_AREA] : 0;
	int f = lookup_flags(dc, id), code;

	if (!f)
		return ACK_PARMID;
	if (!(f & PF_WRITE))
		return ACK_PARMID;
	switch (dc) {
	case DC_DEVINFO:
		if (id != DI_DEVNAME)
			return ACK_PARMID;
		code = validname(d, n, S_DEVNAMEMAX);
		if (code)
			return code;
		putname(s->g.devname, d, n);
		return 0;
	case DC_DEVFEAT:
		if (id != DF_PRESETNAME || a[ARG_PRESET] > 0)
			return a[ARG_PRESET] > 0 ? ACK_ARGVAL : ACK_PARMID;
		code = validname(d, n, S_NAMEMAX);
		if (code)
			return code;
		putname(s->area[area]->name, d, n);
		return 0;
	case DC_HWINFO:
		return set_hw(s, a[ARG_HWTYPE], a[ARG_HWID], id, d, n);
	case DC_PORTINFO:
		return set_port(s, area, a[ARG_PORT], a[ARG_CHANNEL] > 0 ? a[ARG_CHANNEL] : 1, id, d, n);
	}
	return ACK_PARMID;
}

static void check_deaf(Sim *s, int *drop)
{
	SimPreset *pr = s->area[0];
	SimGPort *g = &s->g.gp[S_MYPORT - 1];
	int i = S_MYPORT - 1;
	int inblock, outblock;

	inblock = !g->active || !(pr->enable[i] & PSUP_IN)
		|| ((pr->featin[i] & FEAT_SYSFLT) && (pr->sysin[i][1] & SYS2_SYSEX));
	outblock = !g->active || !(pr->enable[i] & PSUP_OUT)
		|| ((pr->featout[i] & FEAT_SYSFLT) && (pr->sysout[i][1] & SYS2_SYSEX));
	if (inblock || outblock)
		s->deaf = 1;
	*drop = outblock;
}

static void on_setparmval(Sim *s, const MioMsg *req)
{
	BlkIter bi;
	MioBlk blk;
	ItemIter ii;
	MioItem it;
	int a[16], code, drop;

	get_args(req, a);
	code = check_args(s, req->dclass, a);
	if (code) {
		ack(s, req, code);
		return;
	}
	bi_init(&bi, req);
	while (bi_next(&bi, &blk)) {
		if (blk.type == DB_ARGVAL)
			continue;
		if (blk.type != DB_PARMVAL) {
			ack(s, req, ACK_BLKTYPE);
			return;
		}
		ii_init(&ii, &blk);
		while (ii_next(&ii, &it)) {
			code = setval(s, req->dclass, a, it.id, it.data, it.len);
			if (code) {
				ack(s, req, code);
				return;
			}
		}
	}
	check_deaf(s, &drop);
	if (!drop)
		ack(s, req, ACK_OK);
}

static void reboot(Sim *s, uint8_t opmode, long ms)
{
	s->bootopmode = opmode;
	s->offline_until = plat_ms() + ms;
	s->rebooting = 1;
}

static long rle_enc(const uint8_t *in, long n, uint8_t *out)
{
	long i = 0, o = 0;
	int run;

	while (i < n) {
		if (in[i] == 0) {
			run = 0;
			while (i < n && in[i] == 0 && run < 255) {
				run++;
				i++;
			}
			if (out) {
				out[o] = 0;
				out[o + 1] = (uint8_t)run;
			}
			o += 2;
		} else {
			if (out)
				out[o] = in[i];
			o++;
			i++;
		}
	}
	return o;
}

static long rle_dec(const uint8_t *in, long n, uint8_t *out, long cap)
{
	long i = 0, o = 0;
	int run;

	while (i < n) {
		if (in[i] == 0) {
			if (i + 1 >= n)
				return -1;
			run = in[i + 1];
			if (o + run > cap)
				return -1;
			memset(out + o, 0, (size_t)run);
			o += run;
			i += 2;
		} else {
			if (o >= cap)
				return -1;
			out[o++] = in[i++];
		}
	}
	return o;
}

static int pack7(const uint8_t *in, int n, uint8_t *out)
{
	int i, k, o = 0;

	for (i = 0; i < n; i += 7) {
		int cnt = n - i < 7 ? n - i : 7;
		uint8_t hi = 0;
		for (k = 0; k < cnt; k++)
			if (in[i + k] & 0x80)
				hi |= (uint8_t)(1 << k);
		out[o++] = hi;
		for (k = 0; k < cnt; k++)
			out[o++] = in[i + k] & 0x7F;
	}
	return o;
}

static int unpack7(const uint8_t *in, int n, uint8_t *out)
{
	int i = 0, k, o = 0, cnt;

	while (i < n) {
		uint8_t hi = in[i++];
		cnt = n - i < 7 ? n - i : 7;
		for (k = 0; k < cnt; k++)
			out[o++] = (uint8_t)(in[i + k] | (((hi >> k) & 1) << 7));
		i += cnt;
	}
	return o;
}

static void remap_delta(SimPreset *p)
{
	int i, c, e;

	for (i = 0; i < SNP; i++)
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++) {
				p->remapin[i][c][e] ^= (uint8_t)(c + 1);
				p->remapout[i][c][e] ^= (uint8_t)(c + 1);
			}
}

static int bk_chapter_data(Sim *s, int ci)
{
	SimPreset *tmp = NULL;
	const uint8_t *raw;
	long size;
	int preset = s->bk.chpreset[ci];

	free(s->bk.enc);
	s->bk.enc = NULL;
	if (preset == 0) {
		raw = (const uint8_t *)&s->g;
		size = (long)sizeof(SimGlobal);
	} else {
		tmp = (SimPreset *)malloc(sizeof(SimPreset));
		if (!tmp)
			return -1;
		if (s->flash[preset - 1])
			*tmp = *s->flash[preset - 1];
		else
			preset_default(s, tmp, preset);
		remap_delta(tmp);
		raw = (const uint8_t *)tmp;
		size = (long)sizeof(SimPreset);
	}
	s->bk.enclen = rle_enc(raw, size, NULL);
	s->bk.enc = (uint8_t *)malloc((size_t)s->bk.enclen);
	if (s->bk.enc)
		rle_enc(raw, size, s->bk.enc);
	free(tmp);
	s->bk.off = 0;
	return s->bk.enc ? 0 : -1;
}

static void bk_emit(Sim *s)
{
	MsgB b;
	MioMsg req;
	uint8_t pk[128];
	int n, blocks, k, chunk;

	memset(&req, 0, sizeof(req));
	req.sess = s->bk.sess;
	req.trans = s->bk.trans;
	s->bk.seq++;
	rhdr(s, &b, &req, MC_BULK, DC_BULK);
	mb_blk(&b, DB_BULKHDR);
	switch (s->bk.phase) {
	case BK_START:
		mb_byte(&b, BP_START);
		mb_n7(&b, s->bk.seq, 4);
		mb_n7(&b, S_PID, 2);
		mb_n7(&b, SIM_SERIAL, 5);
		mb_byte(&b, 1);
		mb_byte(&b, 0);
		mb_byte(&b, 0);
		mb_byte(&b, 0);
		mb_byte(&b, (uint8_t)s->bk.nchap);
		mb_blkend(&b);
		s->bk.phase = s->bk.nchap ? BK_CHSTART : BK_END;
		s->bk.ci = 0;
		break;
	case BK_CHSTART:
		mb_byte(&b, BP_CHSTART);
		mb_n7(&b, s->bk.seq, 4);
		mb_byte(&b, (uint8_t)(s->bk.ci + 1));
		mb_byte(&b, s->bk.chpreset[s->bk.ci]);
		mb_blkend(&b);
		if (bk_chapter_data(s, s->bk.ci) == 0)
			s->bk.phase = BK_PAGE;
		else
			s->bk.phase = BK_CHEND;
		break;
	case BK_PAGE:
		mb_byte(&b, BP_PAGE);
		mb_n7(&b, s->bk.seq, 4);
		mb_blkend(&b);
		blocks = (s->devoutmax - 40) / 127;
		if (blocks < 1)
			blocks = 1;
		if (blocks > 7)
			blocks = 7;
		for (k = 0; k < blocks && s->bk.off < s->bk.enclen; k++) {
			chunk = (int)(s->bk.enclen - s->bk.off);
			if (chunk > 105)
				chunk = 105;
			n = pack7(s->bk.enc + s->bk.off, chunk, pk);
			s->bk.off += chunk;
			mb_blk(&b, DB_SIMPAGE);
			mb_bytes(&b, pk, n);
			mb_blkend(&b);
		}
		if (s->bk.off >= s->bk.enclen)
			s->bk.phase = BK_CHEND;
		break;
	case BK_CHEND:
		mb_byte(&b, BP_CHEND);
		mb_n7(&b, s->bk.seq, 4);
		mb_blkend(&b);
		s->bk.ci++;
		s->bk.phase = s->bk.ci < s->bk.nchap ? BK_CHSTART : BK_END;
		break;
	default:
		mb_byte(&b, BP_END);
		mb_n7(&b, s->bk.seq, 4);
		mb_blkend(&b);
		s->bk.active = 0;
		free(s->bk.enc);
		s->bk.enc = NULL;
		break;
	}
	n = mb_end(&b);
	if (n > 0 && n <= (int)sizeof(s->bk.last)) {
		memcpy(s->bk.last, s->txb, (size_t)n);
		s->bk.lastlen = n;
		qpush(s, s->txb, n);
	}
}

static int start_backup(Sim *s, const MioMsg *req, uint8_t what, int port, int preset)
{
	int i, k = 0;

	if (port != 0 && port != S_MYPORT)
		return ACK_CMDARG;
	if ((what == BR_PRESET || what == BR_GLOBALPRESET) && (preset < 1 || preset > S_PRESETS))
		return ACK_CMDARG;
	if (what == BR_ALL || what == BR_GLOBAL || what == BR_GLOBALPRESET)
		s->bk.chpreset[k++] = 0;
	if (what == BR_ALL || what == BR_PRESETALL)
		for (i = 1; i <= S_PRESETS; i++)
			s->bk.chpreset[k++] = (uint8_t)i;
	if (what == BR_PRESET || what == BR_GLOBALPRESET)
		s->bk.chpreset[k++] = (uint8_t)preset;
	s->bk.nchap = k;
	s->bk.active = 1;
	s->bk.sess = req->sess;
	s->bk.trans = req->trans;
	s->bk.seq = 0;
	s->bk.phase = BK_START;
	return 0;
}

static void setgroup(Sim *s, int area, const uint8_t *d, int n)
{
	SimPreset *pr = s->area[area];
	SimGPort *g;
	int i, k, c, e;
	uint8_t f1 = 0, f2 = 0;

	for (k = 0; k + 1 < n; k += 2) {
		if (d[k] == 1)
			f1 = d[k + 1];
		else if (d[k] == 2)
			f2 = d[k + 1];
	}
	for (i = 0; i < SNP; i++) {
		g = &s->g.gp[i];
		if (f1 & SGR1_PORTS_ON)
			pr->enable[i] = g->support & (PSUP_IN | PSUP_OUT);
		if (f1 & SGR1_NOROUTES)
			memset(pr->route[i], 0, sizeof(pr->route[i]));
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++) {
				if (f1 & SGR1_NOINPROC)
					pr->remapin[i][c][e] = (uint8_t)(c + 1);
				if (f1 & SGR1_NOOUTPROC)
					pr->remapout[i][c][e] = (uint8_t)(c + 1);
			}
		if (f1 & SGR1_NOINPROC) {
			pr->sysin[i][0] = 0;
			pr->sysin[i][1] &= SYS2_ASENSE;
			memset(pr->chin[i], 0, 16);
			pr->featin[i] = pr->sysin[i][1] ? FEAT_SYSFLT : 0;
		}
		if (f1 & SGR1_NOOUTPROC) {
			pr->sysout[i][0] = 0;
			pr->sysout[i][1] &= SYS2_ASENSE;
			memset(pr->chout[i], 0, 16);
			pr->featout[i] = pr->sysout[i][1] ? FEAT_SYSFLT : 0;
		}
		if ((f2 & SGR2_USBH) && g->type == PT_USBH) {
			g->uhreserve = 0;
			memset(&g->uhr, 0, sizeof(g->uhr));
			g->uhportnumr = 0;
		}
		if ((f2 & SGR2_ETH) && g->type == PT_ETH) {
			g->ethflags &= ETHF_ENABLE;
			g->ethipr = 0;
			g->ethportr = 0;
			g->ethnamer[0] = 0;
		}
	}
}

static void on_setcmdval(Sim *s, const MioMsg *req)
{
	BlkIter bi;
	MioBlk blk;
	ItemIter ii;
	MioItem it;
	int area, preset, code = 0, drop;

	bi_init(&bi, req);
	if (!bi_next(&bi, &blk) || blk.type != DB_CMDVAL) {
		ack(s, req, ACK_BLKTYPE);
		return;
	}
	ii_init(&ii, &blk);
	if (!ii_next(&ii, &it)) {
		ack(s, req, ACK_MALFORMED);
		return;
	}
	area = it.len >= 1 ? it.data[0] : -1;
	preset = it.len >= 2 ? it.data[1] : -1;
	switch (it.id) {
	case CMD_DEVMODE:
		switch (it.val) {
		case DM_REBOOT: ack(s, req, 0); reboot(s, 1, 3000); return;
		case DM_BOOTLOADER: ack(s, req, 0); reboot(s, 0, 3000); return;
		case DM_ERASE: ack(s, req, 0); factory(s); hosted_setup(s); s->presetnum = 1; reboot(s, 1, 4000); return;
		case DM_ERASEBL: ack(s, req, 0); factory(s); hosted_setup(s); s->presetnum = 1; reboot(s, 0, 4000); return;
		case DM_SHUTDOWN: ack(s, req, 0); s->dead = 1; return;
		}
		code = ACK_CMDVAL;
		break;
	case CMD_SAVELOAD:
		if (area < 0 || area > 1) {
			code = ACK_CMDARG;
			break;
		}
		switch (it.val) {
		case SL_SAVEGLOBAL:
		case SL_LOADGLOBAL:
			break;
		case SL_SAVEGP:
		case SL_SAVEPRESET:
			if (preset < 1 || preset > S_PRESETS) {
				code = ACK_CMDARG;
				break;
			}
			if (!s->flash[preset - 1])
				s->flash[preset - 1] = (SimPreset *)malloc(sizeof(SimPreset));
			if (!s->flash[preset - 1]) {
				code = ACK_CMDFAIL;
				break;
			}
			*s->flash[preset - 1] = *s->area[area];
			if (area == 0)
				s->presetnum = (uint8_t)preset;
			break;
		case SL_LOADGP:
		case SL_LOADPRESET:
			if (preset < 1 || preset > S_PRESETS) {
				code = ACK_CMDARG;
				break;
			}
			*s->area[area] = *flash_get(s, preset);
			if (area == 0)
				s->presetnum = (uint8_t)preset;
			break;
		default:
			code = ACK_CMDVAL;
		}
		break;
	case CMD_SETGROUP:
		if (it.val != SG_RESET) {
			code = ACK_CMDVAL;
			break;
		}
		if (area < 0 || area > 1 || it.len < 3) {
			code = ACK_CMDARG;
			break;
		}
		setgroup(s, area, it.data + 1, it.len - 1);
		break;
	case CMD_BULKREQ:
		if (it.val < BR_ALL || it.val > BR_GLOBALPRESET) {
			code = ACK_CMDVAL;
			break;
		}
		code = start_backup(s, req, it.val, area, preset);
		if (!code) {
			ack(s, req, 0);
			bk_emit(s);
			return;
		}
		break;
	case CMD_NOTIFY:
		if (it.val == NT_REGISTER)
			s->notify = 1;
		else if (it.val == NT_UNREGISTER)
			s->notify = 0;
		else
			code = ACK_CMDVAL;
		break;
	default:
		code = ACK_CMDID;
	}
	if (code) {
		ack(s, req, code);
		return;
	}
	check_deaf(s, &drop);
	if (!drop)
		ack(s, req, 0);
}

static void bulkack(Sim *s, const MioMsg *req, uint32_t seq, uint8_t code)
{
	MsgB b;

	rhdr(s, &b, req, MC_BULK, DC_BULK);
	mb_blk(&b, DB_BULKHDR);
	mb_byte(&b, BP_ACK);
	mb_n7(&b, seq, 4);
	mb_byte(&b, code);
	mb_blkend(&b);
	push(s, &b);
}

static void rs_reset(Sim *s)
{
	int i;

	free(s->rs.pk);
	s->rs.pk = NULL;
	free(s->rs.g);
	s->rs.g = NULL;
	for (i = 0; i < S_PRESETS; i++) {
		free(s->rs.p[i]);
		s->rs.p[i] = NULL;
	}
	s->rs.active = 0;
	s->rs.haveg = 0;
}

static int rs_chapter_end(Sim *s)
{
	long size = s->rs.preset ? (long)sizeof(SimPreset) : (long)sizeof(SimGlobal);
	uint8_t *dst = (uint8_t *)malloc((size_t)size);
	long got;

	if (!dst)
		return -1;
	got = rle_dec(s->rs.pk, s->rs.pklen, dst, size);
	if (got != size || *(uint32_t *)dst != (s->rs.preset ? magic_p : magic_g)) {
		free(dst);
		return -1;
	}
	if (s->rs.preset) {
		remap_delta((SimPreset *)dst);
		free(s->rs.p[s->rs.preset - 1]);
		s->rs.p[s->rs.preset - 1] = (SimPreset *)dst;
	} else {
		free(s->rs.g);
		s->rs.g = (SimGlobal *)dst;
		s->rs.haveg = 1;
	}
	s->rs.pklen = 0;
	return 0;
}

static void rs_apply(Sim *s)
{
	uint8_t kuhm[SNP], knum[SNP];
	int i;

	if (s->rs.haveg && s->rs.g) {
		for (i = 0; i < SNP; i++) {
			kuhm[i] = s->g.gp[i].uhm;
			knum[i] = s->g.gp[i].uhportnum;
		}
		s->g = *s->rs.g;
		for (i = 0; i < SNP; i++) {
			s->g.gp[i].uhm = kuhm[i];
			s->g.gp[i].uhportnum = knum[i];
		}
	}
	for (i = 0; i < S_PRESETS; i++) {
		if (s->rs.p[i]) {
			free(s->flash[i]);
			s->flash[i] = s->rs.p[i];
			s->rs.p[i] = NULL;
		}
	}
	*s->area[0] = *flash_get(s, s->presetnum);
}

static void on_bulk(Sim *s, const MioMsg *req)
{
	BlkIter bi;
	MioBlk b;
	uint8_t ptype, code = BA_OK, up[128];
	uint32_t seq;
	int n;

	bi_init(&bi, req);
	if (!bi_next(&bi, &b) || b.type != DB_BULKHDR || b.len < 5)
		return;
	ptype = b.data[0];
	seq = dec7(b.data + 1, 4);
	if (ptype == BP_ACK) {
		if (b.len < 6)
			return;
		if (s->bk.active && req->trans == s->bk.trans) {
			if (b.data[5] == BA_OK)
				bk_emit(s);
			else if (b.data[5] == BA_RESEND && s->bk.lastlen)
				qpush(s, s->bk.last, s->bk.lastlen);
			else if (b.data[5] == BA_ABORT) {
				s->bk.active = 0;
				free(s->bk.enc);
				s->bk.enc = NULL;
			}
		} else if (s->rs.active && b.data[5] == BA_ABORT) {
			rs_reset(s);
			bulkack(s, req, seq, BA_ABORT);
		}
		return;
	}
	if (ptype == BP_START) {
		rs_reset(s);
		if (b.len < 17 || dec7(b.data + 5, 2) != S_PID || dec7(b.data + 7, 5) != SIM_SERIAL) {
			bulkack(s, req, seq, BA_ABORT);
			return;
		}
		s->rs.active = 1;
		s->rs.expect = seq + 1;
		bulkack(s, req, seq, BA_OK);
		return;
	}
	if (!s->rs.active) {
		bulkack(s, req, seq, BA_ABORT);
		return;
	}
	if (seq != s->rs.expect) {
		if (seq + 1 == s->rs.expect) {
			bulkack(s, req, seq, BA_OK);
			return;
		}
		rs_reset(s);
		bulkack(s, req, seq, BA_ABORT);
		return;
	}
	switch (ptype) {
	case BP_CHSTART:
		if (b.len < 7 || b.data[6] > S_PRESETS) {
			code = BA_ABORT;
			break;
		}
		s->rs.preset = b.data[6];
		s->rs.pklen = 0;
		break;
	case BP_PAGE:
		while (bi_next(&bi, &b)) {
			if (b.type != DB_SIMPAGE || b.len < 2)
				continue;
			n = unpack7(b.data + 1, b.len - 1, up);
			if (s->rs.pklen + n > s->rs.pkcap) {
				long cap = s->rs.pkcap ? s->rs.pkcap * 2 : 4096;
				uint8_t *np;
				while (cap < s->rs.pklen + n)
					cap *= 2;
				np = (uint8_t *)realloc(s->rs.pk, (size_t)cap);
				if (!np) {
					code = BA_ABORT;
					break;
				}
				s->rs.pk = np;
				s->rs.pkcap = cap;
			}
			memcpy(s->rs.pk + s->rs.pklen, up, (size_t)n);
			s->rs.pklen += n;
		}
		break;
	case BP_CHEND:
		if (rs_chapter_end(s))
			code = BA_ABORT;
		break;
	case BP_END:
		rs_apply(s);
		break;
	default:
		code = BA_ABORT;
	}
	if (code == BA_ABORT) {
		rs_reset(s);
	} else {
		s->rs.expect++;
		if (ptype == BP_END) {
			s->rs.active = 0;
			rs_reset(s);
		}
	}
	bulkack(s, req, seq, code);
}

int sim_send(void *ctx, const uint8_t *sx, int n)
{
	Sim *s = (Sim *)ctx;
	MioMsg msg;
	MsgB b;
	int r;

	if (s->dead)
		return 0;
	if (s->rebooting) {
		if (plat_ms() < s->offline_until)
			return 0;
		s->rebooting = 0;
		boot(s);
	}
	if (s->deaf)
		return 0;
	r = msg_parse(sx, n, &msg);
	if (r) {
		if (r == PERR_CHECKSUM || r == PERR_LENGTH) {
			memset(&msg, 0, sizeof(msg));
			ack(s, &msg, ACK_MALFORMED);
		}
		return 0;
	}
	if ((msg.pid && msg.pid != S_PID) || (msg.serial && msg.serial != SIM_SERIAL))
		return 0;
	if (s->opmode == 0 && msg.mclass != MC_HSTSESN && msg.mclass != MC_PING
			&& msg.mclass != MC_SETCMDVAL) {
		ack(s, &msg, ACK_MCLASS);
		return 0;
	}
	switch (msg.mclass) {
	case MC_PING:
		rhdr(s, &b, &msg, 0, 0);
		b.len -= 2;
		push(s, &b);
		break;
	case MC_HSTSESN:
		{
			const uint8_t *v;
			int len;
			if (msg_parm(&msg, SI_HSTINSIZEMAX, &v, &len) && len == 2) {
				int hin = (int)dec7(v, 2);
				s->devoutmax = hin < S_DEVOUT ? hin : S_DEVOUT;
			}
			rhdr(s, &b, &msg, MC_DEVSESN, DC_SESSION);
			mb_blk(&b, DB_PARMVAL);
			mb_item(&b, SI_DEVINSIZEMAX);
			mb_n7(&b, S_DEVIN, 2);
			mb_itemend(&b);
			mb_item(&b, SI_DEVOUTSIZEMAX);
			mb_n7(&b, (uint32_t)s->devoutmax, 2);
			mb_itemend(&b);
			mb_item(&b, SI_DEVOPMODE);
			mb_itemval(&b, s->opmode);
			mb_itemend(&b);
			mb_item(&b, SI_DEVMIDIPORT);
			mb_itemval(&b, S_MYPORT);
			mb_itemval(&b, PT_DIN);
			mb_itemval(&b, 1);
			mb_itemval(&b, 1);
			mb_itemend(&b);
			mb_blkend(&b);
			push(s, &b);
		}
		break;
	case MC_GETPARMDEF: on_getparmdef(s, &msg); break;
	case MC_GETPARMVAL: on_getparmval(s, &msg); break;
	case MC_GETCMDDEF: on_getcmddef(s, &msg); break;
	case MC_SETPARMVAL: on_setparmval(s, &msg); break;
	case MC_SETCMDVAL:
		if (s->opmode == 0) {
			BlkIter bi;
			MioBlk blk;
			ItemIter ii;
			MioItem it;
			bi_init(&bi, &msg);
			if (bi_next(&bi, &blk) && blk.type == DB_CMDVAL) {
				ii_init(&ii, &blk);
				if (ii_next(&ii, &it) && it.id == CMD_DEVMODE && it.val == DM_REBOOT) {
					ack(s, &msg, 0);
					reboot(s, 1, 3000);
					break;
				}
			}
			ack(s, &msg, ACK_MCLASS);
			break;
		}
		on_setcmdval(s, &msg);
		break;
	case MC_BULK: on_bulk(s, &msg); break;
	default: ack(s, &msg, ACK_MCLASS);
	}
	return 0;
}

int sim_recv(void *ctx, uint8_t *buf, int cap, long timeout_ms)
{
	Sim *s = (Sim *)ctx;
	int n;

	(void)timeout_ms;
	if (s->qlen < 2)
		return 0;
	n = (s->q[0] << 8) | s->q[1];
	if (n > cap)
		n = cap;
	memcpy(buf, s->q + 2, (size_t)n);
	s->qlen -= n + 2;
	memmove(s->q, s->q + n + 2, (size_t)s->qlen);
	return n;
}
