#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mio.h"

#define T_REQ 2500L
#define T_CMD 5000L
#define T_CONNECT 700L
#define READ_ATTEMPTS 3

static const uint8_t pf_hwcommon[] = { HW_NAME };
static const uint8_t pf_usbd[] = { HW_USBDFLAGS, HW_USBDCONNECT, HW_USBDPORTMAX, HW_USBDPORTCOUNT };
static const uint8_t pf_usbh[] = { HW_USBHJACKS, HW_USBHPORTMAX, HW_USBHPORTCOUNT,
	HW_USBHMULTIMAX, HW_USBHMULTIROUTE };
static const uint8_t pf_uhm[] = { HW_UHM_VID, HW_UHM_PID, HW_UHM_VNAME, HW_UHM_PNAME,
	HW_UHM_SERIAL, HW_UHM_IN, HW_UHM_OUT, HW_UHM_IDENT };
static const uint8_t pf_eth[] = { HW_ETHMAC, HW_ETHCONNECT, HW_ETHCURIP, HW_ETHDEVNAME,
	HW_ETHIPMODE, HW_ETHSTATICIP, HW_ETHPORTMAX, HW_ETHPORTCOUNT };
static const uint8_t pf_ctrl[] = { HW_CTRLTYPE, HW_CTRLFLAGS };

static const uint8_t pi_common[] = { PI_TYPE, PI_IDENT, PI_CONNECT, PI_ACTIVE, PI_SUPPORT,
	PI_ENABLE, PI_ROUTE, PI_FEATIN, PI_FEATOUT, PI_NAMEIN, PI_NAMEOUT, PI_SYSIN, PI_SYSOUT };
static const uint8_t pi_usbd[] = { PI_USBDNAME };
static const uint8_t pi_usbh[] = { PI_UH_VID, PI_UH_PID, PI_UH_VNAME, PI_UH_PNAME,
	PI_UH_SERIAL, PI_UH_IN, PI_UH_OUT, PI_UH_IDENT, PI_UH_PORTNUM, PI_UH_RESERVE,
	PI_UH_VIDR, PI_UH_PIDR, PI_UH_VNAMER, PI_UH_PNAMER, PI_UH_SERIALR, PI_UH_PORTNUMR };
static const uint8_t pi_eth[] = { PI_ETH_FLAGS, PI_ETH_PORT, PI_ETH_NAME, PI_ETH_NAMEN,
	PI_ETH_IPX, PI_ETH_PORTX, PI_ETH_NAMEX, PI_ETH_IPR, PI_ETH_PORTR, PI_ETH_NAMER };
static const uint8_t pi_ctrl[] = { PI_PRESETSEL, PI_SCENESEL };

#define NA(a) ((int)(sizeof(a) / sizeof((a)[0])))

void mio_init(Mio *m, const MioLink *link)
{
	memset(m, 0, sizeof(*m));
	m->link = *link;
	m->sess = plat_rand() & 0x0FFFFFFFUL;
	m->trans = plat_rand() & 0xFFFFUL;
	m->devinmax = 256;
	m->devoutmax = 256;
}

void mio_free(Mio *m)
{
	free(m->ports);
	m->ports = NULL;
	m->nports = 0;
}

static void begin(Mio *m, MsgB *b)
{
	m->trans = (m->trans + 1) & 0x0FFFFFFFUL;
	mb_init(b, m->tx, SX_MAX, m->pid, m->serial, m->sess, m->trans);
}

static void cpystr(char *d, const uint8_t *s, int n)
{
	int i;

	if (n > NAMELEN)
		n = NAMELEN;
	for (i = 0; i < n && s[i]; i++)
		d[i] = (char)(s[i] & 0x7F);
	d[i] = 0;
}

static void ports_alloc(Mio *m, int n)
{
	int i, c, e;

	free(m->ports);
	m->ports = NULL;
	m->nports = 0;
	if (n <= 0)
		return;
	if (n > MAXPORTS)
		n = MAXPORTS;
	m->ports = (MioPort *)calloc((size_t)n, sizeof(MioPort));
	if (!m->ports)
		return;
	m->nports = (uint8_t)n;
	for (i = 0; i < n; i++) {
		m->ports[i].num = (uint8_t)(i + 1);
		for (c = 0; c < 16; c++)
			for (e = 0; e < NREMAP; e++) {
				m->ports[i].remapin[c][e] = (uint8_t)(c + 1);
				m->ports[i].remapout[c][e] = (uint8_t)(c + 1);
			}
	}
}

MioPort *mio_port(Mio *m, int p)
{
	if (!m->ports || p < 1 || p > m->nports)
		return NULL;
	return &m->ports[p - 1];
}

static int argv_of(const MioMsg *msg, const Arg *ra, int nra, uint8_t id, int def)
{
	int v, i;

	if (msg_arg(msg, id, &v))
		return v;
	for (i = 0; i < nra; i++)
		if (ra[i].id == id)
			return ra[i].val;
	return def;
}

static void dec_session(Mio *m, const MioItem *it)
{
	switch (it->id) {
	case SI_DEVINSIZEMAX:
		if (it->len >= 2)
			m->devinmax = (int)dec7(it->data, 2);
		break;
	case SI_DEVOUTSIZEMAX:
		if (it->len >= 2)
			m->devoutmax = (int)dec7(it->data, 2);
		break;
	case SI_DEVOPMODE:
		m->opmode = it->len ? it->data[0] : 0;
		break;
	case SI_DEVMIDIPORT:
		if (it->len >= 4)
			memcpy(m->myport, it->data, 4);
		break;
	}
}

static uint8_t clampu8(int v, int max)
{
	return (uint8_t)(v > max ? max : v);
}

static void dec_devinfo(Mio *m, const MioItem *it)
{
	int v = it->len ? it->data[0] : 0;

	switch (it->id) {
	case DI_PRODUCTNAME: cpystr(m->product, it->data, it->len); break;
	case DI_MFGNAME: cpystr(m->mfg, it->data, it->len); break;
	case DI_MODELNUMBER: cpystr(m->modelno, it->data, it->len); break;
	case DI_SERIAL: cpystr(m->serialstr, it->data, it->len); break;
	case DI_FWVER:
		if (it->len >= 4)
			memcpy(m->fw, it->data, 4);
		break;
	case DI_HWVER:
		if (it->len >= 2)
			memcpy(m->hwver, it->data, 2);
		break;
	case DI_DEVNAMEMAX: m->devnamemax = clampu8(v, NAMELEN); break;
	case DI_USERDATAMAX: m->userdatamax = (uint8_t)v; break;
	case DI_DININ:
	case DI_DINOUT:
	case DI_USBD:
	case DI_USBH:
	case DI_ETH:
	case DI_CTRL:
		m->hwcount[it->id - 8] = clampu8(v, MAXHW);
		break;
	case DI_HWNAMEMAX: m->hwnamemax = clampu8(v, NAMELEN); break;
	case DI_DEVINSIZEMAX:
	case DI_DEVOUTSIZEMAX:
	case DI_OPMODE:
	case DI_MIDIPORT:
		dec_session(m, it);
		break;
	case DI_PRESETMAX: m->presetmax = clampu8(v, MAXPRESETS); break;
	case DI_PRESETNAMEMAX: m->presetnamemax = clampu8(v, NAMELEN); break;
	case DI_PRESETUSERMAX: m->presetusermax = (uint8_t)v; break;
	case DI_SCENEMAX: m->scenemax = (uint8_t)v; break;
	case DI_SHADOWMAX: m->shadowmax = (uint8_t)v; break;
	case DI_NOTIFYTIMEOUT: m->notifytimeout = (uint8_t)v; break;
	case DI_DEVNAME: cpystr(m->devname, it->data, it->len); break;
	}
}

static void dec_devfeat(Mio *m, const MioItem *it, int preset)
{
	int v = it->len ? it->data[0] : 0;

	switch (it->id) {
	case DF_PRESETNUM: m->presetnum = (uint8_t)v; break;
	case DF_PRESETNAME:
		if (preset >= 1 && preset <= MAXPRESETS)
			cpystr(m->presetnames[preset - 1], it->data, it->len);
		else
			cpystr(m->presetname, it->data, it->len);
		break;
	case DF_SCENENUM: m->scenenum = (uint8_t)v; break;
	}
}

static void dec_hw(Mio *m, const MioItem *it, int type, int id, int uhm)
{
	MioHw *h;
	UsbDev *u = NULL;
	uint8_t tmp[6];
	int v = it->len ? it->data[0] : 0;
	int i;

	if (type < 1 || type > 6 || id < 1 || id > MAXHW)
		return;
	h = &m->hw[type][id - 1];
	if (uhm >= 1 && uhm <= MAXUHM && id <= MAXUHC)
		u = &m->uhm[id - 1][uhm - 1];
	switch (it->id) {
	case HW_NAME: cpystr(h->name, it->data, it->len); break;
	case HW_USBDFLAGS: h->usbdflags = (uint8_t)v; break;
	case HW_USBDCONNECT: h->usbdconnect = (uint8_t)v; break;
	case HW_USBDPORTMAX: h->usbdmax = (uint8_t)v; break;
	case HW_USBDPORTCOUNT: h->usbdcount = (uint8_t)v; break;
	case HW_USBHJACKS: h->jacks = (uint8_t)v; break;
	case HW_USBHPORTMAX: h->uhmax = (uint8_t)v; break;
	case HW_USBHPORTCOUNT: h->uhcount = (uint8_t)v; break;
	case HW_USBHMULTIMAX: h->uhmultimax = (uint8_t)v; break;
	case HW_USBHMULTIROUTE: h->uhmultiroute = (uint8_t)v; break;
	case HW_UHM_VID: if (u && it->len >= 3) u->vid = (uint16_t)dec7(it->data, 3); break;
	case HW_UHM_PID: if (u && it->len >= 3) u->pid = (uint16_t)dec7(it->data, 3); break;
	case HW_UHM_VNAME: if (u) cpystr(u->vname, it->data, it->len); break;
	case HW_UHM_PNAME: if (u) cpystr(u->pname, it->data, it->len); break;
	case HW_UHM_SERIAL: if (u) cpystr(u->serial, it->data, it->len); break;
	case HW_UHM_IN: if (u) u->nin = (uint8_t)v; break;
	case HW_UHM_OUT: if (u) u->nout = (uint8_t)v; break;
	case HW_UHM_IDENT: if (u) u->ident = (uint8_t)v; break;
	case HW_ETHMAC:
		if (it->len >= 12) {
			decbax2(tmp, it->data, 12);
			for (i = 0; i < 6; i++)
				h->mac[i] = tmp[5 - i];
		}
		break;
	case HW_ETHCONNECT: h->ethconnect = (uint8_t)v; break;
	case HW_ETHCURIP:
		if (it->len >= 15)
			for (i = 0; i < 3; i++)
				h->curip[i] = dec7(it->data + 5 * i, 5);
		break;
	case HW_ETHDEVNAME: cpystr(h->ethdevname, it->data, it->len); break;
	case HW_ETHIPMODE: h->ipmode = (uint8_t)v; break;
	case HW_ETHSTATICIP:
		if (it->len >= 15)
			for (i = 0; i < 3; i++)
				h->staticip[i] = dec7(it->data + 5 * i, 5);
		break;
	case HW_ETHPORTMAX: h->ethmax = (uint8_t)v; break;
	case HW_ETHPORTCOUNT: h->ethcount = (uint8_t)v; break;
	case HW_CTRLTYPE: h->ctrltype = (uint8_t)v; break;
	case HW_CTRLFLAGS: h->ctrlflags = (uint8_t)v; break;
	}
}

static void dec_monitor(Mio *m, const MioItem *it, int out)
{
	uint8_t bits[MAXPORTS / 8];
	int n = it->len, i;

	if (n > MAXPORTS / 4)
		n = MAXPORTS / 4;
	memset(bits, 0, sizeof(bits));
	decbax2(bits, it->data, n);
	for (i = 0; i < m->nports; i++) {
		uint8_t on = (uint8_t)((bits[i / 8] >> (i % 8)) & 1);
		if (out)
			m->ports[i].monout = on;
		else
			m->ports[i].monin = on;
	}
}

static void dec_midiinfo(Mio *m, const MioItem *it)
{
	int v = it->len ? it->data[0] : 0;

	switch (it->id) {
	case MI_PORTCOUNT:
		if (v > MAXPORTS)
			v = MAXPORTS;
		if (v != m->nports || !m->ports)
			ports_alloc(m, v);
		break;
	case MI_DIN: m->ndin = (uint8_t)v; break;
	case MI_CTRL: m->nctrl = (uint8_t)v; break;
	case MI_USBD: m->nusbd = (uint8_t)v; break;
	case MI_USBH: m->nusbh = (uint8_t)v; break;
	case MI_ETH: m->neth = (uint8_t)v; break;
	case MI_PORTNAMEMAX: m->portnamemax = clampu8(v, NAMELEN); break;
	case MI_USBDNAMEMAX: m->usbdnamemax = clampu8(v, NAMELEN); break;
	case MI_ETHNAMEMAX: m->ethnamemax = clampu8(v, NAMELEN); break;
	case MI_FEATURES: m->features = (uint8_t)v; break;
	case MI_MONIN: dec_monitor(m, it, 0); break;
	case MI_MONOUT: dec_monitor(m, it, 1); break;
	}
}

static void dec_selector(Selector *s, const uint8_t *d, int n)
{
	int i = 0;

	while (i + 1 < n) {
		uint8_t sub = d[i];
		if (sub == 0x02) {
			if (i + 4 > n)
				break;
			s->chmask = (uint16_t)dec7(d + i + 1, 3);
			i += 4;
			continue;
		}
		switch (sub) {
		case 0x01: s->flags = d[i + 1]; break;
		case 0x03: s->cc = d[i + 1]; break;
		case 0x04: s->min = d[i + 1]; break;
		case 0x05: s->max = d[i + 1]; break;
		case 0x06: s->on = d[i + 1]; break;
		}
		i += 2;
	}
}

static void dec_port(Mio *m, const MioItem *it, int p, int ch)
{
	MioPort *pt = mio_port(m, p);
	int v = it->len ? it->data[0] : 0;
	int i, n;
	uint8_t *sys;
	uint8_t (*rm)[NREMAP];

	if (!pt)
		return;
	if (ch < 1 || ch > 16)
		ch = 1;
	switch (it->id) {
	case PI_TYPE: pt->type = (uint8_t)v; break;
	case PI_IDENT:
		if (it->len >= 2) {
			pt->id1 = it->data[0];
			pt->id2 = it->data[1];
		}
		break;
	case PI_CONNECT: pt->connect = (uint8_t)v; break;
	case PI_ACTIVE: pt->active = (uint8_t)v; break;
	case PI_SUPPORT: pt->support = (uint8_t)v; break;
	case PI_ENABLE: pt->enable = (uint8_t)v; break;
	case PI_ROUTE:
		n = it->len;
		if (n > MAXPORTS / 4)
			n = MAXPORTS / 4;
		memset(pt->route, 0, sizeof(pt->route));
		decbax2(pt->route, it->data, n);
		break;
	case PI_FEATIN: pt->featin = (uint8_t)v; break;
	case PI_FEATOUT: pt->featout = (uint8_t)v; break;
	case PI_NAMEIN: cpystr(pt->namein, it->data, it->len); break;
	case PI_NAMEOUT: cpystr(pt->nameout, it->data, it->len); break;
	case PI_SYSIN:
	case PI_SYSOUT:
		sys = it->id == PI_SYSIN ? pt->sysin : pt->sysout;
		for (i = 0; i + 1 < it->len; i += 2)
			if (it->data[i] == 1 || it->data[i] == 2)
				sys[it->data[i] - 1] = it->data[i + 1];
		break;
	case PI_CHIN:
	case PI_CHOUT:
		for (i = 0; i + 1 < it->len; i += 2)
			if (it->data[i] == 1) {
				if (it->id == PI_CHIN)
					pt->chin[ch - 1] = it->data[i + 1];
				else
					pt->chout[ch - 1] = it->data[i + 1];
			}
		break;
	case PI_REMAPIN:
	case PI_REMAPOUT:
		rm = it->id == PI_REMAPIN ? pt->remapin : pt->remapout;
		for (i = 0; i + 1 < it->len; i += 2)
			if (it->data[i] >= 1 && it->data[i] <= NREMAP)
				rm[ch - 1][it->data[i] - 1] = it->data[i + 1];
		break;
	case PI_USBDNAME: cpystr(pt->usbdname, it->data, it->len); break;
	case PI_UH_VID: if (it->len >= 3) pt->uh.vid = (uint16_t)dec7(it->data, 3); break;
	case PI_UH_PID: if (it->len >= 3) pt->uh.pid = (uint16_t)dec7(it->data, 3); break;
	case PI_UH_VNAME: cpystr(pt->uh.vname, it->data, it->len); break;
	case PI_UH_PNAME: cpystr(pt->uh.pname, it->data, it->len); break;
	case PI_UH_SERIAL: cpystr(pt->uh.serial, it->data, it->len); break;
	case PI_UH_IN: pt->uh.nin = (uint8_t)v; break;
	case PI_UH_OUT: pt->uh.nout = (uint8_t)v; break;
	case PI_UH_IDENT: pt->uh.ident = (uint8_t)v; break;
	case PI_UH_PORTNUM: pt->uhportnum = (uint8_t)v; break;
	case PI_UH_RESERVE: pt->uhreserve = (uint8_t)v; break;
	case PI_UH_VIDR: if (it->len >= 3) pt->uhr.vid = (uint16_t)dec7(it->data, 3); break;
	case PI_UH_PIDR: if (it->len >= 3) pt->uhr.pid = (uint16_t)dec7(it->data, 3); break;
	case PI_UH_VNAMER: cpystr(pt->uhr.vname, it->data, it->len); break;
	case PI_UH_PNAMER: cpystr(pt->uhr.pname, it->data, it->len); break;
	case PI_UH_SERIALR: cpystr(pt->uhr.serial, it->data, it->len); break;
	case PI_UH_PORTNUMR: pt->uhportnumr = (uint8_t)v; break;
	case PI_ETH_FLAGS: pt->ethflags = (uint8_t)v; break;
	case PI_ETH_PORT: if (it->len >= 3) pt->ethport = (uint16_t)dec7(it->data, 3); break;
	case PI_ETH_NAME: cpystr(pt->ethname, it->data, it->len); break;
	case PI_ETH_NAMEN: cpystr(pt->ethnamen, it->data, it->len); break;
	case PI_ETH_IPX: if (it->len >= 5) pt->ethipx = dec7(it->data, 5); break;
	case PI_ETH_PORTX: if (it->len >= 3) pt->ethportx = (uint16_t)dec7(it->data, 3); break;
	case PI_ETH_NAMEX: cpystr(pt->ethnamex, it->data, it->len); break;
	case PI_ETH_IPR: if (it->len >= 5) pt->ethipr = dec7(it->data, 5); break;
	case PI_ETH_PORTR: if (it->len >= 3) pt->ethportr = (uint16_t)dec7(it->data, 3); break;
	case PI_ETH_NAMER: cpystr(pt->ethnamer, it->data, it->len); break;
	case PI_PRESETSEL: dec_selector(&pt->psel, it->data, it->len); break;
	case PI_SCENESEL: dec_selector(&pt->ssel, it->data, it->len); break;
	}
}

static void apply(Mio *m, const MioMsg *msg, const Arg *ra, int nra)
{
	BlkIter bi;
	MioBlk b;
	ItemIter ii;
	MioItem it;
	int a1 = 0, a2 = 0, a3 = 0;

	switch (msg->dclass) {
	case DC_DEVFEAT:
		a1 = argv_of(msg, ra, nra, ARG_PRESET, 0);
		break;
	case DC_HWINFO:
		a1 = argv_of(msg, ra, nra, ARG_HWTYPE, 0);
		a2 = argv_of(msg, ra, nra, ARG_HWID, 0);
		a3 = argv_of(msg, ra, nra, ARG_USBHMIDI, 0);
		break;
	case DC_PORTINFO:
		a1 = argv_of(msg, ra, nra, ARG_PORT, 0);
		a2 = argv_of(msg, ra, nra, ARG_CHANNEL, 1);
		break;
	}
	bi_init(&bi, msg);
	while (bi_next(&bi, &b)) {
		if (b.type != DB_PARMVAL)
			continue;
		ii_init(&ii, &b);
		while (ii_next(&ii, &it)) {
			switch (msg->dclass) {
			case DC_SESSION: dec_session(m, &it); break;
			case DC_DEVINFO: dec_devinfo(m, &it); break;
			case DC_DEVFEAT: dec_devfeat(m, &it, a1); break;
			case DC_HWINFO: dec_hw(m, &it, a1, a2, a3); break;
			case DC_MIDIINFO: dec_midiinfo(m, &it); break;
			case DC_PORTINFO: dec_port(m, &it, a1, a2); break;
			}
		}
	}
}

static void mark_port(Mio *m, int p, int what)
{
	m->notified |= what;
	m->notifiedports[(p - 1) / 8] |= (uint8_t)(1 << ((p - 1) % 8));
}

static int filters_differ(const MioPort *a, const MioPort *b)
{
	return a->featin != b->featin || a->featout != b->featout
		|| memcmp(a->sysin, b->sysin, sizeof(a->sysin))
		|| memcmp(a->sysout, b->sysout, sizeof(a->sysout))
		|| memcmp(a->chin, b->chin, sizeof(a->chin))
		|| memcmp(a->chout, b->chout, sizeof(a->chout))
		|| memcmp(a->remapin, b->remapin, sizeof(a->remapin))
		|| memcmp(a->remapout, b->remapout, sizeof(a->remapout));
}

static void notified_port(Mio *m, const MioMsg *msg)
{
	static MioPort old;
	int p = argv_of(msg, NULL, 0, ARG_PORT, 0), names;
	MioPort *pt = mio_port(m, p);

	if (!pt) {
		apply(m, msg, NULL, 0);
		return;
	}
	old = *pt;
	apply(m, msg, NULL, 0);
	if (!memcmp(&old, pt, sizeof(old)))
		return;
	if (old.type != pt->type || old.active != pt->active || old.support != pt->support) {
		m->changed = 1;
		return;
	}
	mark_port(m, p, NOTE_PORTS);
	names = strcmp(old.namein, pt->namein) || strcmp(old.nameout, pt->nameout);
	if (names || old.enable != pt->enable || memcmp(old.route, pt->route, sizeof(old.route)))
		m->notified |= NOTE_ROUTES;
	if (names || filters_differ(&old, pt))
		m->notified |= NOTE_FILTERS;
}

static void midi_counts(const Mio *m, uint8_t *c)
{
	c[0] = m->nports;
	c[1] = m->ndin;
	c[2] = m->nctrl;
	c[3] = m->nusbd;
	c[4] = m->nusbh;
	c[5] = m->neth;
	c[6] = m->portnamemax;
	c[7] = m->usbdnamemax;
	c[8] = m->ethnamemax;
	c[9] = m->features;
}

static void notified_midiinfo(Mio *m, const MioMsg *msg)
{
	static uint8_t mon[MAXPORTS][2];
	uint8_t before[10], after[10];
	MioPort *ports = m->ports;
	int i;

	midi_counts(m, before);
	for (i = 0; i < m->nports; i++) {
		mon[i][0] = m->ports[i].monin;
		mon[i][1] = m->ports[i].monout;
	}
	apply(m, msg, NULL, 0);
	midi_counts(m, after);
	if (ports != m->ports || memcmp(before, after, sizeof(before))) {
		m->changed = 1;
		return;
	}
	for (i = 0; i < m->nports; i++)
		if (mon[i][0] != m->ports[i].monin || mon[i][1] != m->ports[i].monout) {
			m->notified |= NOTE_LEDS;
			return;
		}
}

static void notified_device(Mio *m, const MioMsg *msg)
{
	static char product[NAMELEN + 1], devname[NAMELEN + 1], presetname[NAMELEN + 1];
	uint8_t presetnum = m->presetnum, hwcount[7];

	strcpy(product, m->product);
	strcpy(devname, m->devname);
	strcpy(presetname, m->presetname);
	memcpy(hwcount, m->hwcount, sizeof(hwcount));
	apply(m, msg, NULL, 0);
	if (presetnum != m->presetnum || strcmp(product, m->product)
			|| strcmp(devname, m->devname) || strcmp(presetname, m->presetname)
			|| memcmp(hwcount, m->hwcount, sizeof(hwcount)))
		m->notified |= NOTE_INFO;
}

static void take_notification(Mio *m, const MioMsg *msg)
{
	switch (msg->dclass) {
	case DC_PORTINFO: notified_port(m, msg); break;
	case DC_MIDIINFO: notified_midiinfo(m, msg); break;
	case DC_DEVINFO:
	case DC_DEVFEAT: notified_device(m, msg); break;
	default: apply(m, msg, NULL, 0); break;
	}
}

static int link_send(Mio *m, int n)
{
	if (m->link.send(m->link.ctx, m->tx, n) != 0)
		return E_LINK;
	m->lastsend = plat_ms();
	return 0;
}

static int is_request(uint8_t mclass)
{
	return mclass >= MC_HSTSESN && mclass < MC_ACK;
}

static void req_start(Mio *m, int txlen)
{
	MioMsg msg;
	BlkIter bi;
	MioBlk b;
	ItemIter ii;
	MioItem it;
	int v;

	memset(&m->req, 0, sizeof(m->req));
	if (msg_parse(m->tx, txlen, &msg))
		return;
	m->req.mclass = msg.mclass;
	m->req.dclass = msg.dclass;
	if (msg_arg(&msg, ARG_PORT, &v))
		m->req.port = (uint8_t)v;
	if (msg_arg(&msg, ARG_CHANNEL, &v))
		m->req.channel = (uint8_t)v;
	if (msg_arg(&msg, ARG_PRESET, &v))
		m->req.preset = (uint8_t)v;
	bi_init(&bi, &msg);
	while (bi_next(&bi, &b)) {
		if (b.type == DB_ARGVAL)
			continue;
		ii_init(&ii, &b);
		if (ii_next(&ii, &it))
			m->req.id = it.id;
		break;
	}
}

static int sort_incoming(Mio *m, int n, uint32_t trans, MioMsg *msg)
{
	if (msg_parse(m->rx, n, msg) != 0) {
		if (msg_isours(m->rx, n))
			m->req.damaged++;
		else
			m->req.foreign++;
		return 1;
	}
	if (msg->mclass == MC_NOTPARMVAL) {
		m->req.notifications++;
		take_notification(m, msg);
		return 1;
	}
	if (msg->sess != m->sess) {
		m->req.foreign++;
		return 1;
	}
	if (is_request(msg->mclass)) {
		m->req.echoes++;
		return 1;
	}
	if (msg->trans != trans || msg->mclass == MC_BULK) {
		m->req.late++;
		return 1;
	}
	return 0;
}

static int xact_once(Mio *m, int txlen, MioMsg *resp, long timeout)
{
	long t0, left;
	int n, r;
	MioMsg msg;

	m->async.pending = 0;
	r = link_send(m, txlen);
	if (r)
		return r;
	t0 = plat_ms();
	for (;;) {
		left = timeout - (plat_ms() - t0);
		if (left < 0)
			return E_TIMEOUT;
		n = m->link.recv(m->link.ctx, m->rx, SX_MAX, left);
		if (n == 0)
			return E_TIMEOUT;
		if (n < 0)
			return E_LINK;
		if (sort_incoming(m, n, m->trans, &msg))
			continue;
		if (msg.mclass == MC_ACK && msg.clen >= 5 && msg.content[4] != ACK_OK) {
			m->lasterr = msg.content[4];
			return E_ACK - msg.content[4];
		}
		*resp = msg;
		return 0;
	}
}

int mio_xact(Mio *m, int txlen, MioMsg *resp, long timeout)
{
	req_start(m, txlen);
	m->req.attempts = 1;
	return xact_once(m, txlen, resp, timeout);
}

static int xact_read(Mio *m, int txlen, MioMsg *resp)
{
	int r;

	for (;;) {
		req_start(m, txlen);
		do {
			m->req.attempts++;
			r = xact_once(m, txlen, resp, T_REQ);
		} while (r == E_TIMEOUT && m->req.attempts < READ_ATTEMPTS);
		if (r != E_TIMEOUT || !m->keep_trying)
			return r;
		if (!m->keep_trying(m)) {
			m->req.abandoned = 1;
			return r;
		}
	}
}

int mio_connect(Mio *m, int attempts)
{
	MsgB b;
	MioMsg resp;
	int i, n, r = E_NODEV;

	m->connected = 0;
	for (i = 0; i < attempts; i++) {
		m->pid = 0;
		m->serial = 0;
		begin(m, &b);
		mb_class(&b, MC_HSTSESN, DC_SESSION);
		mb_blk(&b, DB_PARMVAL);
		mb_item(&b, SI_HSTINSIZEMAX);
		mb_n7(&b, HOST_IN_MAX, 2);
		mb_itemend(&b);
		mb_blkend(&b);
		n = mb_end(&b);
		if (n < 0)
			return E_BUILD;
		r = mio_xact(m, n, &resp, T_CONNECT);
		if (r == 0 && resp.mclass == MC_DEVSESN) {
			m->pid = resp.pid;
			m->serial = resp.serial;
			apply(m, &resp, NULL, 0);
			m->connected = 1;
			return 0;
		}
		if (IS_ACKERR(r))
			return r;
	}
	return r == E_TIMEOUT ? E_NODEV : r;
}

int mio_ping(Mio *m)
{
	MsgB b;
	MioMsg resp;
	int n;

	begin(m, &b);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	return mio_xact(m, n, &resp, T_REQ);
}

int mio_known(const Mio *m, uint8_t dclass, uint8_t id)
{
	if (dclass >= DC_COUNT || !m->pdef[dclass][0])
		return 1;
	return (m->pdef[dclass][id & 0x7F] & PF_KNOWN) != 0;
}

int mio_writable(const Mio *m, uint8_t dclass, uint8_t id)
{
	uint8_t f;

	if (dclass >= DC_COUNT || !m->pdef[dclass][0])
		return 1;
	f = m->pdef[dclass][id & 0x7F];
	return (f & PF_KNOWN) && (f & PF_WRITE);
}

int mio_cmdok(const Mio *m, uint8_t cmd, uint8_t val)
{
	if (!m->cmdsknown)
		return 1;
	return m->cmds[cmd & 7][val & 0x7F];
}

static int get_ids(Mio *m, uint8_t dclass, const Arg *args, int nargs,
	const uint8_t *ids, int nids)
{
	MsgB b;
	MioMsg resp;
	int i, n, r, h;

	begin(m, &b);
	mb_class(&b, MC_GETPARMVAL, dclass);
	if (nargs) {
		mb_blk(&b, DB_ARGVAL);
		for (i = 0; i < nargs; i++)
			mb_arg(&b, args[i].id, args[i].val);
		mb_blkend(&b);
	}
	mb_blk(&b, DB_PARMLIST);
	for (i = 0; i < nids; i++)
		mb_pid(&b, ids[i]);
	mb_blkend(&b);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	r = xact_read(m, n, &resp);
	if (r == 0) {
		if (resp.mclass != MC_RETPARMVAL)
			return E_PROTO;
		apply(m, &resp, args, nargs);
		return 0;
	}
	if (IS_ACKERR(r)) {
		int code = ACKCODE(r);
		if (nids > 1 && (code == ACK_OUTTOOBIG || code == ACK_PARMID
				|| code == ACK_INTOOBIG)) {
			h = nids / 2;
			r = get_ids(m, dclass, args, nargs, ids, h);
			if (r && !IS_ACKERR(r))
				return r;
			return get_ids(m, dclass, args, nargs, ids + h, nids - h);
		}
		if (nids == 1 && code == ACK_PARMID)
			return 0;
	}
	return r;
}

int mio_get(Mio *m, uint8_t dclass, const Arg *args, int nargs,
	const uint8_t *ids, int nids)
{
	uint8_t list[128];
	int i, k = 0;

	for (i = 0; i < nids && k < 120; i++)
		if (mio_known(m, dclass, ids[i]))
			list[k++] = ids[i];
	if (!k)
		return 0;
	return get_ids(m, dclass, args, nargs, list, k);
}

int mio_set(Mio *m, uint8_t dclass, const Arg *args, int nargs,
	uint8_t id, const uint8_t *val, int len)
{
	MsgB b;
	MioMsg resp, sent;
	int i, n, r;
	uint8_t f;

	begin(m, &b);
	mb_class(&b, MC_SETPARMVAL, dclass);
	if (nargs) {
		mb_blk(&b, DB_ARGVAL);
		for (i = 0; i < nargs; i++)
			mb_arg(&b, args[i].id, args[i].val);
		mb_blkend(&b);
	}
	mb_blk(&b, DB_PARMVAL);
	mb_item(&b, id);
	for (i = 0; i < len; i++)
		mb_itemval(&b, (uint8_t)(val[i] & 0x7F));
	mb_itemend(&b);
	mb_blkend(&b);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	r = mio_xact(m, n, &resp, T_REQ);
	if (r)
		return r;
	if (msg_parse(m->tx, n, &sent) == 0)
		apply(m, &sent, args, nargs);
	f = dclass < DC_COUNT ? m->pdef[dclass][id & 0x7F] : 0;
	if (f & PF_PRESET)
		m->dirty_preset = 1;
	else
		m->dirty_global = 1;
	if ((f & PF_WRITE) && (f & PF_REBOOT))
		m->need_reboot = 1;
	return 0;
}

static int set_str(Mio *m, uint8_t dclass, const Arg *args, int nargs, uint8_t id,
	const char *s, int max)
{
	uint8_t buf[NAMELEN];
	int n = 0;

	if (max <= 0 || max > NAMELEN)
		max = NAMELEN;
	while (s[n] && n < max) {
		buf[n] = (uint8_t)(s[n] & 0x7F);
		n++;
	}
	return mio_set(m, dclass, args, nargs, id, buf, n);
}

int mio_cmd(Mio *m, uint8_t cmd, uint8_t val, const uint8_t *args, int nargs)
{
	MsgB b;
	MioMsg resp;
	int i, n;

	begin(m, &b);
	mb_class(&b, MC_SETCMDVAL, DC_NULL);
	mb_blk(&b, DB_CMDVAL);
	mb_item(&b, cmd);
	mb_itemval(&b, val);
	for (i = 0; i < nargs; i++)
		mb_itemval(&b, (uint8_t)(args[i] & 0x7F));
	mb_itemend(&b);
	mb_blkend(&b);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	return mio_xact(m, n, &resp, T_CMD);
}

static int load_pdef(Mio *m, uint8_t dclass)
{
	MsgB b;
	MioMsg resp;
	BlkIter bi;
	MioBlk blk;
	ItemIter ii;
	MioItem it;
	int n, r;

	begin(m, &b);
	mb_class(&b, MC_GETPARMDEF, dclass);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	r = xact_read(m, n, &resp);
	if (r)
		return r;
	if (resp.mclass != MC_RETPARMDEF)
		return E_PROTO;
	memset(m->pdef[dclass], 0, sizeof(m->pdef[dclass]));
	m->pdef[dclass][0] = PF_KNOWN;
	bi_init(&bi, &resp);
	while (bi_next(&bi, &blk)) {
		if (blk.type != DB_PARMDEF)
			continue;
		ii_init(&ii, &blk);
		while (ii_next(&ii, &it))
			if (it.id)
				m->pdef[dclass][it.id & 0x7F] = (uint8_t)(it.val | PF_KNOWN);
	}
	return 0;
}

static void cmddef_items(Mio *m, const uint8_t *p, const uint8_t *end, int count)
{
	int i, size;

	while (count-- > 0 && p + 2 <= end) {
		size = p[0];
		if (size < 2 || p + size > end)
			return;
		for (i = 2; i < size; i++)
			m->cmds[p[1] & 7][p[i] & 0x7F] = 1;
		p += size;
	}
}

static int load_cmddef(Mio *m)
{
	MsgB b;
	MioMsg resp;
	BlkIter bi;
	MioBlk blk;
	int n, r, found = 0;

	begin(m, &b);
	mb_class(&b, MC_GETCMDDEF, DC_NULL);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	r = xact_read(m, n, &resp);
	if (r)
		return r;
	if (resp.mclass != MC_RETCMDDEF)
		return E_PROTO;
	memset(m->cmds, 0, sizeof(m->cmds));
	bi_init(&bi, &resp);
	while (bi_next(&bi, &blk)) {
		if (blk.type != DB_CMDDEF || blk.len < 1)
			continue;
		cmddef_items(m, blk.data + 1, blk.data + blk.len, blk.data[0]);
		found = 1;
	}
	if (!found && resp.clen >= 3)
		cmddef_items(m, resp.content + 3, resp.content + resp.clen, resp.content[2]);
	m->cmdsknown = 1;
	return 0;
}

int mio_load_device(Mio *m)
{
	static const uint8_t di[] = { DI_PRODUCTNAME, DI_MFGNAME, DI_MODELNUMBER, DI_SERIAL,
		DI_FWVER, DI_HWVER, DI_DEVNAMEMAX, DI_USERDATAMAX, DI_DININ, DI_DINOUT, DI_USBD,
		DI_USBH, DI_ETH, DI_CTRL, DI_HWNAMEMAX, DI_DEVINSIZEMAX, DI_DEVOUTSIZEMAX,
		DI_OPMODE, DI_MIDIPORT, DI_PRESETMAX, DI_PRESETNAMEMAX, DI_PRESETUSERMAX,
		DI_SCENEMAX, DI_SHADOWMAX, DI_NOTIFYTIMEOUT, DI_DEVNAME };
	static const uint8_t df[] = { DF_PRESETNUM, DF_PRESETNAME, DF_SCENENUM };
	int r;

	r = mio_get(m, DC_DEVINFO, NULL, 0, di, NA(di));
	if (r)
		return r;
	return mio_get(m, DC_DEVFEAT, NULL, 0, df, NA(df));
}

int mio_load_presetnames(Mio *m)
{
	static const uint8_t id[] = { DF_PRESETNAME };
	Arg a;
	int p, r;

	for (p = 1; p <= m->presetmax; p++) {
		m->presetnames[p - 1][0] = 0;
		a.id = ARG_PRESET;
		a.val = (uint8_t)p;
		r = mio_get(m, DC_DEVFEAT, &a, 1, id, 1);
		if (r)
			return r;
	}
	return 0;
}

static int load_hwport(Mio *m, int type, int id)
{
	uint8_t ids[16];
	Arg a[3];
	int k = 0, i, r;

	a[0].id = ARG_HWTYPE;
	a[0].val = (uint8_t)type;
	a[1].id = ARG_HWID;
	a[1].val = (uint8_t)id;
	ids[k++] = pf_hwcommon[0];
#define ADD(arr) for (i = 0; i < NA(arr); i++) ids[k++] = arr[i]
	switch (type) {
	case HWT_USBD: ADD(pf_usbd); break;
	case HWT_USBH: ADD(pf_usbh); break;
	case HWT_ETH: ADD(pf_eth); break;
	case HWT_CTRL: ADD(pf_ctrl); break;
	}
#undef ADD
	r = mio_get(m, DC_HWINFO, a, 2, ids, k);
	if (r || type != HWT_USBH || id > MAXUHC)
		return r;
	for (i = 1; i <= m->hw[type][id - 1].uhcount && i <= MAXUHM; i++) {
		memset(&m->uhm[id - 1][i - 1], 0, sizeof(UsbDev));
		a[2].id = ARG_USBHMIDI;
		a[2].val = (uint8_t)i;
		r = mio_get(m, DC_HWINFO, a, 3, pf_uhm, NA(pf_uhm));
		if (r)
			return r;
	}
	return 0;
}

int mio_load_hw(Mio *m)
{
	int t, i, r;

	for (t = HWT_DININ; t <= HWT_CTRL; t++)
		for (i = 1; i <= m->hwcount[t]; i++) {
			r = load_hwport(m, t, i);
			if (r)
				return r;
		}
	return 0;
}

static int load_midiinfo(Mio *m)
{
	static const uint8_t mi[] = { MI_PORTCOUNT, MI_DIN, MI_CTRL, MI_USBD, MI_USBH, MI_ETH,
		MI_PORTNAMEMAX, MI_USBDNAMEMAX, MI_ETHNAMEMAX, MI_FEATURES };

	return mio_get(m, DC_MIDIINFO, NULL, 0, mi, NA(mi));
}

int mio_load_port(Mio *m, int p)
{
	MioPort *pt = mio_port(m, p);
	const uint8_t *ids = NULL;
	Arg a;
	int n = 0, r;

	if (!pt)
		return E_PROTO;
	a.id = ARG_PORT;
	a.val = (uint8_t)p;
	r = mio_get(m, DC_PORTINFO, &a, 1, pi_common, NA(pi_common));
	if (r)
		return r;
	switch (pt->type) {
	case PT_USBD: ids = pi_usbd; n = NA(pi_usbd); break;
	case PT_USBH: ids = pi_usbh; n = NA(pi_usbh); break;
	case PT_ETH: ids = pi_eth; n = NA(pi_eth); break;
	case PT_CTRL: ids = pi_ctrl; n = NA(pi_ctrl); break;
	}
	if (n)
		r = mio_get(m, DC_PORTINFO, &a, 1, ids, n);
	return r;
}

int mio_load_channel(Mio *m, int p, int ch)
{
	MioPort *pt = mio_port(m, p);
	uint8_t ids[4];
	Arg a[2];
	int k = 0;

	if (!pt)
		return E_PROTO;
	if (pt->support & PSUP_IN) {
		ids[k++] = PI_CHIN;
		ids[k++] = PI_REMAPIN;
	}
	if (pt->support & PSUP_OUT) {
		ids[k++] = PI_CHOUT;
		ids[k++] = PI_REMAPOUT;
	}
	if (!k)
		return 0;
	a[0].id = ARG_PORT;
	a[0].val = (uint8_t)p;
	a[1].id = ARG_CHANNEL;
	a[1].val = (uint8_t)ch;
	return mio_get(m, DC_PORTINFO, a, 2, ids, k);
}

int mio_load_channels(Mio *m, int p)
{
	MioPort *pt = mio_port(m, p);
	int ch, r;

	if (!pt)
		return E_PROTO;
	for (ch = 1; ch <= 16; ch++) {
		r = mio_load_channel(m, p, ch);
		if (r)
			return r;
	}
	pt->chloaded = 1;
	return 0;
}

int mio_port_chactive(const MioPort *pt)
{
	return ((pt->featin | pt->featout) & (FEAT_CHFLT | FEAT_REMAP)) != 0;
}

static void add_known(const Mio *m, uint8_t *ids, int *k, uint8_t id)
{
	if (mio_known(m, DC_PORTINFO, id))
		ids[(*k)++] = id;
}

int mio_channel_start(Mio *m, int p, int ch)
{
	MioPort *pt = mio_port(m, p);
	MioAsync *a = &m->async;
	MsgB b;
	uint8_t ids[4];
	int i, k = 0, n, r;

	if (!pt)
		return E_PROTO;
	if (pt->support & PSUP_IN) {
		add_known(m, ids, &k, PI_CHIN);
		add_known(m, ids, &k, PI_REMAPIN);
	}
	if (pt->support & PSUP_OUT) {
		add_known(m, ids, &k, PI_CHOUT);
		add_known(m, ids, &k, PI_REMAPOUT);
	}
	if (!k)
		return 1;
	a->args[0].id = ARG_PORT;
	a->args[0].val = (uint8_t)p;
	a->args[1].id = ARG_CHANNEL;
	a->args[1].val = (uint8_t)ch;
	begin(m, &b);
	mb_class(&b, MC_GETPARMVAL, DC_PORTINFO);
	mb_blk(&b, DB_ARGVAL);
	for (i = 0; i < 2; i++)
		mb_arg(&b, a->args[i].id, a->args[i].val);
	mb_blkend(&b);
	mb_blk(&b, DB_PARMLIST);
	for (i = 0; i < k; i++)
		mb_pid(&b, ids[i]);
	mb_blkend(&b);
	n = mb_end(&b);
	if (n < 0 || n > (int)sizeof(a->tx))
		return E_BUILD;
	memcpy(a->tx, m->tx, (size_t)n);
	a->len = n;
	a->trans = m->trans;
	req_start(m, n);
	m->req.attempts = 1;
	r = link_send(m, n);
	if (r)
		return r;
	a->t0 = plat_ms();
	a->pending = 1;
	return 0;
}

int mio_channel_poll(Mio *m)
{
	MioAsync *a = &m->async;
	MioMsg msg;
	int n;

	if (!a->pending)
		return E_ABORT;
	while ((n = m->link.recv(m->link.ctx, m->rx, SX_MAX, 0)) > 0) {
		if (sort_incoming(m, n, a->trans, &msg))
			continue;
		a->pending = 0;
		if (msg.mclass == MC_ACK && msg.clen >= 5 && msg.content[4] != ACK_OK) {
			m->lasterr = msg.content[4];
			return E_ACK - msg.content[4];
		}
		if (msg.mclass != MC_RETPARMVAL)
			return E_PROTO;
		apply(m, &msg, a->args, 2);
		return 0;
	}
	if (n < 0) {
		a->pending = 0;
		return E_LINK;
	}
	if (plat_ms() - a->t0 < T_REQ)
		return 1;
	if (m->req.attempts < READ_ATTEMPTS) {
		memcpy(m->tx, a->tx, (size_t)a->len);
		if (link_send(m, a->len)) {
			a->pending = 0;
			return E_LINK;
		}
		m->req.attempts++;
		a->t0 = plat_ms();
		return 1;
	}
	a->pending = 0;
	return E_TIMEOUT;
}

static int load_ports(Mio *m, ProgressFn fn, void *u, int done, int total)
{
	int p, r;

	m->chgen++;
	for (p = 1; p <= m->nports; p++) {
		MioPort *pt = &m->ports[p - 1];
		pt->chloaded = 0;
		memset(pt->chin, 0, sizeof(pt->chin));
		memset(pt->chout, 0, sizeof(pt->chout));
		memset(pt->remapin, 0, sizeof(pt->remapin));
		memset(pt->remapout, 0, sizeof(pt->remapout));
		r = mio_load_port(m, p);
		if (r)
			return r;
		if (fn)
			fn(u, done + p, total);
	}
	return 0;
}

int mio_load_preset_state(Mio *m, ProgressFn fn, void *u)
{
	static const uint8_t df[] = { DF_PRESETNUM, DF_PRESETNAME, DF_SCENENUM };
	int r;

	r = mio_get(m, DC_DEVFEAT, NULL, 0, df, NA(df));
	if (r)
		return r;
	r = load_ports(m, fn, u, 1, m->nports + 1);
	if (!r) {
		m->dirty_preset = 0;
		m->changed = 1;
	}
	return r;
}

int mio_load(Mio *m, ProgressFn fn, void *u)
{
	int dc, r, total, done = 0, t;

	total = 12;
	for (dc = DC_DEVINFO; dc <= DC_PORTINFO; dc++) {
		r = load_pdef(m, (uint8_t)dc);
		if (r && !(IS_ACKERR(r) && ACKCODE(r) == ACK_DCLASS))
			return r;
		if (fn)
			fn(u, ++done, total);
	}
	r = load_cmddef(m);
	if (r && !IS_ACKERR(r))
		return r;
	r = mio_load_device(m);
	if (r)
		return r;
	if (fn)
		fn(u, ++done, total);
	r = load_midiinfo(m);
	if (r)
		return r;
	if (!m->ports)
		return E_PROTO;
	total = done + 2 + m->presetmax + m->nports;
	for (t = HWT_DININ; t <= HWT_CTRL; t++)
		total += m->hwcount[t];
	if (fn)
		fn(u, ++done, total);
	r = mio_load_presetnames(m);
	if (r)
		return r;
	done += m->presetmax;
	if (fn)
		fn(u, done, total);
	r = mio_load_hw(m);
	if (r)
		return r;
	for (t = HWT_DININ; t <= HWT_CTRL; t++)
		done += m->hwcount[t];
	if (fn)
		fn(u, done, total);
	r = load_ports(m, fn, u, done, total);
	if (r)
		return r;
	m->dirty_preset = 0;
	m->dirty_global = 0;
	m->need_reboot = 0;
	m->changed = 1;
	return 0;
}

int mio_poll_monitor(Mio *m)
{
	static const uint8_t ids[] = { MI_MONIN, MI_MONOUT };

	return mio_get(m, DC_MIDIINFO, NULL, 0, ids, 2);
}

const char *mio_model(uint16_t pid)
{
	switch (pid) {
	case 0x0E: return "mioXL";
	case 0x0F: return "mioXM";
	case 0x10: return "mioXC";
	}
	return "?";
}

void mio_port_label(const Mio *m, const MioPort *pt, char *buf)
{
	switch (pt->type) {
	case PT_DIN:
		if (pt->id1 && pt->id2 && pt->id1 == pt->id2)
			sprintf(buf, "DIN %d", pt->id1);
		else if (pt->id1 && pt->id2)
			sprintf(buf, "DIN %d/%d", pt->id1, pt->id2);
		else if (pt->id2)
			sprintf(buf, "DIN %d out", pt->id2);
		else
			sprintf(buf, "DIN %d in", pt->id1);
		break;
	case PT_USBD:
		if (m->hwcount[HWT_USBD] > 1)
			sprintf(buf, "USB%d-%d", pt->id1, pt->id2);
		else
			sprintf(buf, "USB %d", pt->id2);
		break;
	case PT_USBH:
		if (m->hwcount[HWT_USBH] > 1)
			sprintf(buf, "Host%d-%d", pt->id1, pt->id2);
		else
			sprintf(buf, "Host %d", pt->id2);
		break;
	case PT_ETH:
		if (m->hwcount[HWT_ETH] > 1)
			sprintf(buf, "RTP%d-%d", pt->id1, pt->id2);
		else
			sprintf(buf, "RTP %d", pt->id2);
		break;
	case PT_CTRL:
		sprintf(buf, "Ctrl %d", pt->id1);
		break;
	default:
		sprintf(buf, "Port %d", pt->num);
	}
}

int mio_route_get(const MioPort *pt, int dst)
{
	if (dst < 1 || dst > MAXPORTS)
		return 0;
	return (pt->route[(dst - 1) / 8] >> ((dst - 1) % 8)) & 1;
}

void mio_route_put(MioPort *pt, int dst, int on)
{
	uint8_t bit;

	if (dst < 1 || dst > MAXPORTS)
		return;
	bit = (uint8_t)(1 << ((dst - 1) % 8));
	if (on)
		pt->route[(dst - 1) / 8] |= bit;
	else
		pt->route[(dst - 1) / 8] &= (uint8_t)~bit;
}

int mio_port_hasflt(const MioPort *pt, int out)
{
	const uint8_t *sys = out ? pt->sysout : pt->sysin;
	const uint8_t *ch = out ? pt->chout : pt->chin;
	int i;

	if (sys[0] || sys[1])
		return 1;
	for (i = 0; i < 16; i++)
		if (ch[i])
			return 1;
	return 0;
}

int mio_port_hasremap(const MioPort *pt, int out)
{
	int c, e;

	for (c = 0; c < 16; c++)
		for (e = 0; e < NREMAP; e++) {
			uint8_t v = out ? pt->remapout[c][e] : pt->remapin[c][e];
			if (v && v != c + 1)
				return 1;
		}
	return 0;
}

int mio_is_myport(const Mio *m, int p)
{
	return m->connected && m->myport[0] && m->myport[0] == p;
}

static int port_set(Mio *m, int p, uint8_t id, const uint8_t *val, int len)
{
	Arg a;

	a.id = ARG_PORT;
	a.val = (uint8_t)p;
	return mio_set(m, DC_PORTINFO, &a, 1, id, val, len);
}

static int port_setch(Mio *m, int p, int ch, uint8_t id, const uint8_t *val, int len)
{
	Arg a[2];

	a[0].id = ARG_PORT;
	a[0].val = (uint8_t)p;
	a[1].id = ARG_CHANNEL;
	a[1].val = (uint8_t)ch;
	return mio_set(m, DC_PORTINFO, a, 2, id, val, len);
}

static int port_setstr(Mio *m, int p, uint8_t id, const char *s, int max)
{
	Arg a;

	a.id = ARG_PORT;
	a.val = (uint8_t)p;
	return set_str(m, DC_PORTINFO, &a, 1, id, s, max);
}

int mio_set_route(Mio *m, int p, const uint8_t *route)
{
	uint8_t enc[MAXPORTS / 4];
	int len = bitmap_len(m->nports);

	encbax2(enc, route, len / 2);
	return port_set(m, p, PI_ROUTE, enc, len);
}

static uint8_t want_feat(const Mio *m, const MioPort *pt, int out)
{
	uint8_t cur = out ? pt->featout : pt->featin;
	uint8_t keep = pt->chloaded ? 0 : (FEAT_CHFLT | FEAT_REMAP);
	uint8_t f = cur & (uint8_t)~((FEAT_SYSFLT | FEAT_CHFLT | FEAT_REMAP) & ~keep);
	const uint8_t *sys = out ? pt->sysout : pt->sysin;
	const uint8_t *ch = out ? pt->chout : pt->chin;
	int i;

	if (sys[0] || sys[1])
		f |= FEAT_SYSFLT;
	if (pt->chloaded) {
		for (i = 0; i < 16; i++)
			if (ch[i])
				f |= FEAT_CHFLT;
		if (mio_port_hasremap(pt, out))
			f |= FEAT_REMAP;
	}
	if (m->features)
		f = (uint8_t)((f & m->features) | (cur & (uint8_t)~m->features));
	return f;
}

static void enc_selector(const Selector *s, uint8_t *d)
{
	d[0] = 0x01;
	d[1] = s->flags;
	d[2] = 0x02;
	enc7(d + 3, s->chmask, 3);
	d[6] = 0x03;
	d[7] = s->cc;
	d[8] = 0x04;
	d[9] = s->min;
	d[10] = 0x05;
	d[11] = s->max;
	d[12] = 0x06;
	d[13] = s->on;
}

static int commit_dir(Mio *m, MioPort *cur, const MioPort *nw, int out)
{
	const uint8_t *nsys = out ? nw->sysout : nw->sysin;
	uint8_t *csys = out ? cur->sysout : cur->sysin;
	const uint8_t *nch = out ? nw->chout : nw->chin;
	uint8_t *cch = out ? cur->chout : cur->chin;
	const uint8_t (*nrm)[NREMAP] = out ? nw->remapout : nw->remapin;
	uint8_t (*crm)[NREMAP] = out ? cur->remapout : cur->remapin;
	uint8_t buf[14], f;
	int p = cur->num, c, e, r, touched = 0;

	if (memcmp(nsys, csys, 2)) {
		buf[0] = 1;
		buf[1] = nsys[0];
		buf[2] = 2;
		buf[3] = nsys[1];
		r = port_set(m, p, out ? PI_SYSOUT : PI_SYSIN, buf, 4);
		if (r)
			return r;
		touched = 1;
	}
	for (c = 0; c < 16 && cur->chloaded; c++) {
		if (nch[c] != cch[c]) {
			buf[0] = 1;
			buf[1] = nch[c];
			r = port_setch(m, p, c + 1, out ? PI_CHOUT : PI_CHIN, buf, 2);
			if (r)
				return r;
			touched = 1;
		}
		if (memcmp(nrm[c], crm[c], NREMAP)) {
			for (e = 0; e < NREMAP; e++) {
				buf[2 * e] = (uint8_t)(e + 1);
				buf[2 * e + 1] = nrm[c][e];
			}
			r = port_setch(m, p, c + 1, out ? PI_REMAPOUT : PI_REMAPIN, buf, 14);
			if (r)
				return r;
			touched = 1;
		}
	}
	if (!touched)
		return 0;
	f = want_feat(m, cur, out);
	if (f != (out ? cur->featout : cur->featin)
			&& mio_writable(m, DC_PORTINFO, out ? PI_FEATOUT : PI_FEATIN))
		return port_set(m, p, out ? PI_FEATOUT : PI_FEATIN, &f, 1);
	return 0;
}

int mio_port_commit(Mio *m, MioPort *cur, const MioPort *nw)
{
	uint8_t buf[16];
	int p = cur->num, r;

	if (strcmp(cur->namein, nw->namein)) {
		r = port_setstr(m, p, PI_NAMEIN, nw->namein, m->portnamemax);
		if (r)
			return r;
	}
	if (strcmp(cur->nameout, nw->nameout)) {
		r = port_setstr(m, p, PI_NAMEOUT, nw->nameout, m->portnamemax);
		if (r)
			return r;
	}
	if (cur->type == PT_USBD && strcmp(cur->usbdname, nw->usbdname)) {
		r = port_setstr(m, p, PI_USBDNAME, nw->usbdname, m->usbdnamemax);
		if (r)
			return r;
	}
	if (cur->active != nw->active) {
		buf[0] = nw->active;
		r = port_set(m, p, PI_ACTIVE, buf, 1);
		if (r)
			return r;
	}
	if (cur->enable != nw->enable) {
		buf[0] = nw->enable;
		r = port_set(m, p, PI_ENABLE, buf, 1);
		if (r)
			return r;
	}
	if (memcmp(cur->route, nw->route, sizeof(cur->route))) {
		r = mio_set_route(m, p, nw->route);
		if (r)
			return r;
	}
	r = commit_dir(m, cur, nw, 0);
	if (r)
		return r;
	r = commit_dir(m, cur, nw, 1);
	if (r)
		return r;
	if (cur->type == PT_ETH) {
		if (strcmp(cur->ethname, nw->ethname)) {
			r = port_setstr(m, p, PI_ETH_NAME, nw->ethname, m->ethnamemax);
			if (r)
				return r;
		}
		if (cur->ethipr != nw->ethipr) {
			enc7(buf, nw->ethipr, 5);
			r = port_set(m, p, PI_ETH_IPR, buf, 5);
			if (r)
				return r;
		}
		if (cur->ethportr != nw->ethportr) {
			enc7(buf, nw->ethportr, 3);
			r = port_set(m, p, PI_ETH_PORTR, buf, 3);
			if (r)
				return r;
		}
		if (strcmp(cur->ethnamer, nw->ethnamer)) {
			r = port_setstr(m, p, PI_ETH_NAMER, nw->ethnamer, m->ethnamemax);
			if (r)
				return r;
		}
		if (cur->ethflags != nw->ethflags) {
			buf[0] = nw->ethflags;
			r = port_set(m, p, PI_ETH_FLAGS, buf, 1);
			if (r)
				return r;
		}
	}
	if (cur->type == PT_CTRL) {
		if (memcmp(&cur->psel, &nw->psel, sizeof(Selector))) {
			enc_selector(&nw->psel, buf);
			r = port_set(m, p, PI_PRESETSEL, buf, 14);
			if (r)
				return r;
		}
		if (memcmp(&cur->ssel, &nw->ssel, sizeof(Selector))) {
			enc_selector(&nw->ssel, buf);
			r = port_set(m, p, PI_SCENESEL, buf, 14);
			if (r)
				return r;
		}
	}
	return 0;
}

int mio_set_devname(Mio *m, const char *name)
{
	return set_str(m, DC_DEVINFO, NULL, 0, DI_DEVNAME, name, m->devnamemax);
}

int mio_set_presetname(Mio *m, const char *name)
{
	return set_str(m, DC_DEVFEAT, NULL, 0, DF_PRESETNAME, name, m->presetnamemax);
}

int mio_hw_set(Mio *m, int type, int id, uint8_t parm, const uint8_t *val, int len)
{
	Arg a[2];

	a[0].id = ARG_HWTYPE;
	a[0].val = (uint8_t)type;
	a[1].id = ARG_HWID;
	a[1].val = (uint8_t)id;
	return mio_set(m, DC_HWINFO, a, 2, parm, val, len);
}

int mio_hw_setname(Mio *m, int type, int id, const char *name)
{
	Arg a[2];

	a[0].id = ARG_HWTYPE;
	a[0].val = (uint8_t)type;
	a[1].id = ARG_HWID;
	a[1].val = (uint8_t)id;
	return set_str(m, DC_HWINFO, a, 2, HW_NAME, name, m->hwnamemax);
}

int mio_set_network(Mio *m, int eth, int dynamic, const uint32_t *ip3)
{
	uint8_t buf[15], mode;
	int i, r;

	if (!dynamic && ip3) {
		for (i = 0; i < 3; i++)
			enc7(buf + 5 * i, ip3[i], 5);
		r = mio_hw_set(m, HWT_ETH, eth, HW_ETHSTATICIP, buf, 15);
		if (r)
			return r;
	}
	mode = (uint8_t)(dynamic ? 1 : 0);
	if (m->hw[HWT_ETH][eth - 1].ipmode == mode)
		return 0;
	return mio_hw_set(m, HWT_ETH, eth, HW_ETHIPMODE, &mode, 1);
}

int mio_usbh_reserve(Mio *m, int p, int uhc, int uhmid, int portnum)
{
	MioPort *pt = mio_port(m, p);
	const UsbDev *u;
	uint8_t buf[3];
	char name[NAMELEN + 8];
	int r;

	if (!pt || uhc < 1 || uhc > MAXUHC || uhmid < 1 || uhmid > MAXUHM)
		return E_PROTO;
	u = &m->uhm[uhc - 1][uhmid - 1];
	buf[0] = 1;
	if ((r = port_set(m, p, PI_UH_RESERVE, buf, 1)) != 0)
		return r;
	enc7(buf, u->vid, 3);
	if ((r = port_set(m, p, PI_UH_VIDR, buf, 3)) != 0)
		return r;
	enc7(buf, u->pid, 3);
	if ((r = port_set(m, p, PI_UH_PIDR, buf, 3)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_VNAMER, u->vname, NAMELEN)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_PNAMER, u->pname, NAMELEN)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_SERIALR, u->serial, NAMELEN)) != 0)
		return r;
	buf[0] = (uint8_t)portnum;
	if ((r = port_set(m, p, PI_UH_PORTNUMR, buf, 1)) != 0)
		return r;
	if (u->nin > 1 || u->nout > 1)
		sprintf(name, "%s %d", u->pname, portnum);
	else
		strcpy(name, u->pname);
	name[m->portnamemax ? m->portnamemax : NAMELEN] = 0;
	if ((r = port_setstr(m, p, PI_NAMEIN, name, m->portnamemax)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_NAMEOUT, name, m->portnamemax)) != 0)
		return r;
	return mio_load_port(m, p);
}

int mio_usbh_release(Mio *m, int p)
{
	uint8_t z[3] = { 0, 0, 0 };
	int r;

	if ((r = port_set(m, p, PI_UH_VIDR, z, 3)) != 0)
		return r;
	if ((r = port_set(m, p, PI_UH_PIDR, z, 3)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_VNAMER, "", 0)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_PNAMER, "", 0)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_UH_SERIALR, "", 0)) != 0)
		return r;
	if ((r = port_set(m, p, PI_UH_RESERVE, z, 1)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_NAMEIN, "USB Host", 0)) != 0)
		return r;
	if ((r = port_setstr(m, p, PI_NAMEOUT, "USB Host", 0)) != 0)
		return r;
	return mio_load_port(m, p);
}

int mio_save(Mio *m, int preset)
{
	static const uint8_t df[] = { DF_PRESETNUM, DF_PRESETNAME };
	uint8_t a[2];
	int r;

	a[0] = 0;
	a[1] = (uint8_t)preset;
	r = mio_cmd(m, CMD_SAVELOAD, SL_SAVEGP, a, 2);
	if (r)
		return r;
	m->dirty_preset = 0;
	m->dirty_global = 0;
	if (preset >= 1 && preset <= MAXPRESETS)
		strcpy(m->presetnames[preset - 1], m->presetname);
	mio_get(m, DC_DEVFEAT, NULL, 0, df, NA(df));
	m->changed = 1;
	return 0;
}

int mio_load_presetnum(Mio *m, int preset)
{
	uint8_t a[2];
	int r;

	a[0] = 0;
	a[1] = (uint8_t)preset;
	r = mio_cmd(m, CMD_SAVELOAD, SL_LOADPRESET, a, 2);
	if (r)
		return r;
	return mio_load_preset_state(m, NULL, NULL);
}

int mio_rename_preset(Mio *m, int preset, const char *name)
{
	Arg area;
	uint8_t a[2];
	int r;

	if (m->shadowmax < 1)
		return E_PROTO;
	a[0] = 1;
	a[1] = (uint8_t)preset;
	r = mio_cmd(m, CMD_SAVELOAD, SL_LOADPRESET, a, 2);
	if (r)
		return r;
	area.id = ARG_AREA;
	area.val = 1;
	r = set_str(m, DC_DEVFEAT, &area, 1, DF_PRESETNAME, name, m->presetnamemax);
	if (r)
		return r;
	r = mio_cmd(m, CMD_SAVELOAD, SL_SAVEPRESET, a, 2);
	if (r)
		return r;
	if (preset >= 1 && preset <= MAXPRESETS)
		strncpy(m->presetnames[preset - 1], name, NAMELEN);
	if (preset == m->presetnum)
		cpystr(m->presetname, (const uint8_t *)name, (int)strlen(name));
	return 0;
}

int mio_setgroup_reset(Mio *m, uint8_t f1, uint8_t f2)
{
	uint8_t a[5];
	int r;

	a[0] = 0;
	a[1] = 0x01;
	a[2] = f1;
	a[3] = 0x02;
	a[4] = f2;
	r = mio_cmd(m, CMD_SETGROUP, SG_RESET, a, 5);
	if (r)
		return r;
	r = mio_load_preset_state(m, NULL, NULL);
	m->dirty_preset = 1;
	return r;
}

int mio_devmode(Mio *m, uint8_t mode)
{
	int r = mio_cmd(m, CMD_DEVMODE, mode, NULL, 0);

	if (r == 0 || r == E_TIMEOUT)
		m->connected = 0;
	return r;
}

int mio_set_scene(Mio *m, int scene)
{
	uint8_t v = (uint8_t)scene;

	return mio_set(m, DC_DEVFEAT, NULL, 0, DF_SCENENUM, &v, 1);
}

int mio_notify(Mio *m, int on)
{
	uint8_t a = NT_ALL;
	int r = mio_cmd(m, CMD_NOTIFY, (uint8_t)(on ? NT_REGISTER : NT_UNREGISTER), &a, 1);

	if (r == 0)
		m->notify = on;
	return r;
}

int mio_service(Mio *m)
{
	MioMsg msg;
	int n;

	if (m->async.pending)
		return m->changed || m->notified;
	while ((n = m->link.recv(m->link.ctx, m->rx, SX_MAX, 0)) > 0) {
		if (msg_parse(m->rx, n, &msg) == 0 && msg.mclass == MC_NOTPARMVAL)
			take_notification(m, &msg);
	}
	if (m->connected && m->notify && m->notifytimeout
			&& plat_ms() - m->lastsend > (long)m->notifytimeout * 400L)
		mio_ping(m);
	return m->changed || m->notified;
}

int bulk_info(const uint8_t *sx, int n, uint8_t *ptype, uint32_t *seq,
	uint16_t *pid, uint32_t *serial, uint8_t fw[4], uint8_t *nchap)
{
	MioMsg msg;
	BlkIter bi;
	MioBlk b;

	if (msg_parse(sx, n, &msg) || msg.mclass != MC_BULK)
		return -1;
	bi_init(&bi, &msg);
	if (!bi_next(&bi, &b) || b.type != DB_BULKHDR || b.len < 5)
		return -1;
	*ptype = b.data[0];
	*seq = dec7(b.data + 1, 4);
	if (b.data[0] == BP_START && b.len >= 17) {
		if (pid)
			*pid = (uint16_t)dec7(b.data + 5, 2);
		if (serial)
			*serial = dec7(b.data + 7, 5);
		if (fw)
			memcpy(fw, b.data + 12, 4);
		if (nchap)
			*nchap = b.data[16];
	}
	return 0;
}

static int send_bulkack(Mio *m, uint32_t trans, uint32_t seq, uint8_t code)
{
	MsgB b;
	int n;

	mb_init(&b, m->tx, SX_MAX, m->pid, m->serial, m->sess, trans);
	mb_class(&b, MC_BULK, DC_BULK);
	mb_blk(&b, DB_BULKHDR);
	mb_byte(&b, BP_ACK);
	mb_n7(&b, seq, 4);
	mb_byte(&b, code);
	mb_blkend(&b);
	n = mb_end(&b);
	if (n < 0)
		return E_BUILD;
	return link_send(m, n);
}

static int recv_bulk(Mio *m, uint32_t trans, int want_ack, long timeout,
	AbortFn ab, void *u, int *len, int *bad)
{
	long t0 = plat_ms(), left;
	int n;
	uint8_t ptype;
	uint32_t seq;
	MioMsg msg;

	*bad = 0;
	memset(&m->req, 0, sizeof(m->req));
	m->req.mclass = MC_BULK;
	m->req.attempts = 1;
	for (;;) {
		if (ab && ab(u))
			return E_ABORT;
		left = timeout - (plat_ms() - t0);
		if (left < 0)
			return E_TIMEOUT;
		n = m->link.recv(m->link.ctx, m->rx, SX_MAX, left > 200 ? 200 : left);
		if (n < 0)
			return E_LINK;
		if (n == 0)
			continue;
		if (!msg_isours(m->rx, n)) {
			m->req.foreign++;
			continue;
		}
		if (msg_parse(m->rx, n, &msg)) {
			*bad = 1;
			return 0;
		}
		if (msg.mclass == MC_NOTPARMVAL) {
			m->req.notifications++;
			take_notification(m, &msg);
			continue;
		}
		if (is_request(msg.mclass)) {
			m->req.echoes++;
			continue;
		}
		if (msg.mclass != MC_BULK || msg.trans != trans
				|| bulk_info(m->rx, n, &ptype, &seq, NULL, NULL, NULL, NULL)) {
			m->req.late++;
			continue;
		}
		if ((ptype == BP_ACK) != (want_ack != 0)) {
			m->req.echoes++;
			continue;
		}
		*len = n;
		return 0;
	}
}

int mio_backup(Mio *m, uint8_t what, uint8_t preset, SinkFn sink, void *su,
	ProgressFn fn, AbortFn ab, void *u)
{
	uint8_t args[2], ptype, nchap = 0, fw[4];
	uint32_t trans, seq, expect = 1;
	uint16_t pid;
	uint32_t serial;
	int nargs = 1, r, n = 0, bad, chap = 0;
	long timeout = 20000L;

	args[0] = 0;
	if (what == BR_PRESET || what == BR_GLOBALPRESET)
		args[nargs++] = preset;
	r = mio_cmd(m, CMD_BULKREQ, what, args, nargs);
	if (r)
		return r;
	trans = m->trans;
	for (;;) {
		r = recv_bulk(m, trans, 0, timeout, ab, u, &n, &bad);
		if (r == E_ABORT) {
			send_bulkack(m, trans, expect, BA_ABORT);
			return E_ABORT;
		}
		if (r)
			return r;
		if (bad) {
			send_bulkack(m, trans, expect, BA_RESEND);
			continue;
		}
		bulk_info(m->rx, n, &ptype, &seq, &pid, &serial, fw, &nchap);
		if (seq < expect) {
			send_bulkack(m, trans, seq, BA_OK);
			continue;
		}
		if (seq > expect) {
			send_bulkack(m, trans, expect, BA_ABORT);
			return E_PROTO;
		}
		if (sink(su, m->rx, n)) {
			send_bulkack(m, trans, seq, BA_ABORT);
			return E_FILE;
		}
		r = send_bulkack(m, trans, seq, BA_OK);
		if (r)
			return r;
		if (ptype == BP_CHSTART)
			chap++;
		if (fn)
			fn(u, chap, nchap ? nchap : 1);
		if (ptype == BP_END)
			return 0;
		expect++;
		timeout = 10000L;
	}
}

int mio_restore(Mio *m, SourceFn src, void *su, int nmsgs,
	ProgressFn fn, AbortFn ab, void *u)
{
	uint32_t trans = (m->trans + 1) & 0x0FFFFFFFUL;
	uint8_t ptype, code;
	uint32_t seq, aseq;
	int n, r, alen, bad, tries, i = 0;
	long timeout;

	m->async.pending = 0;
	m->trans = trans;
	while ((n = src(su, m->tx, SX_MAX)) > 0) {
		if (n < 24 || !msg_isours(m->tx, n))
			return E_FILE;
		if (n > m->devinmax && m->devinmax > 0)
			return E_ACK - ACK_INTOOBIG;
		enc7(m->tx + 5, m->pid, 2);
		enc7(m->tx + 7, m->serial, 5);
		enc7(m->tx + 12, m->sess, 4);
		enc7(m->tx + 16, trans, 4);
		m->tx[n - 2] = (uint8_t)sx_checksum(m->tx + 5, n - 7);
		if (bulk_info(m->tx, n, &ptype, &seq, NULL, NULL, NULL, NULL))
			return E_FILE;
		timeout = i == 0 ? 20000L : 10000L;
		for (tries = 0;; tries++) {
			if (tries > 4)
				return E_PROTO;
			r = link_send(m, n);
			if (r)
				return r;
			r = recv_bulk(m, trans, 1, timeout, ab, u, &alen, &bad);
			if (r == E_ABORT) {
				MsgB b;
				int k;
				mb_init(&b, m->tx, SX_MAX, m->pid, m->serial, m->sess, trans);
				mb_class(&b, MC_BULK, DC_BULK);
				mb_blk(&b, DB_BULKHDR);
				mb_byte(&b, BP_ACK);
				mb_n7(&b, seq, 4);
				mb_byte(&b, BA_ABORT);
				mb_blkend(&b);
				k = mb_end(&b);
				if (k > 0)
					link_send(m, k);
				return E_ABORT;
			}
			if (r)
				return r;
			if (bad)
				continue;
			code = alen > 0 ? m->rx[alen - 3] : BA_ABORT;
			bulk_info(m->rx, alen, &ptype, &aseq, NULL, NULL, NULL, NULL);
			if (code == BA_OK)
				break;
			if (code == BA_ABORT)
				return E_DEVABORT;
		}
		i++;
		if (fn)
			fn(u, i, nmsgs);
	}
	if (n < 0)
		return E_FILE;
	return 0;
}

void ip_str(uint32_t ip, char *buf)
{
	sprintf(buf, "%u.%u.%u.%u", (unsigned)((ip >> 24) & 255), (unsigned)((ip >> 16) & 255),
		(unsigned)((ip >> 8) & 255), (unsigned)(ip & 255));
}

int ip_parse(const char *s, uint32_t *ip)
{
	uint32_t v = 0;
	int part, digits, i;

	for (i = 0; i < 4; i++) {
		part = 0;
		digits = 0;
		while (*s == ' ')
			s++;
		while (*s >= '0' && *s <= '9') {
			part = part * 10 + (*s++ - '0');
			if (++digits > 3)
				return -1;
		}
		if (!digits || part > 255)
			return -1;
		v = (v << 8) | (uint32_t)part;
		while (*s == ' ')
			s++;
		if (i < 3) {
			if (*s != '.')
				return -1;
			s++;
		}
	}
	if (*s)
		return -1;
	*ip = v;
	return 0;
}
