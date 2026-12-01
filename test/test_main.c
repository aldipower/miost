#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/proto.h"
#include "../src/mio.h"
#include "../src/sim.h"

static int fails, checks;
static long clock_skew;

#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKEQ(a, b) do { long _a = (long)(a), _b = (long)(b); checks++; if (_a != _b) { fails++; printf("FAIL %s:%d: %s == %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)

long plat_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long)(ts.tv_sec * 1000L + ts.tv_nsec / 1000000L) + clock_skew;
}

uint32_t plat_rand(void)
{
	return (uint32_t)rand();
}

static int bytes_eq(const uint8_t *a, const uint8_t *b, int n)
{
	return memcmp(a, b, (size_t)n) == 0;
}

static void test_encodings(void)
{
	uint8_t b[16];
	static const uint8_t devid[] = { 0x15, 0x3C, 0x01, 0x11, 0x51, 0x2C, 0x78 };
	static const uint8_t ip[] = { 0x0C, 0x05, 0x20, 0x02, 0x64 };
	static const uint8_t mac_in[] = { 0x56, 0x34, 0x12, 0x42, 0x7A, 0xAC };
	static const uint8_t mac_sx[] = { 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x02, 0x04, 0x0A, 0x07, 0x0C, 0x0A };
	static const uint8_t route_sx[] = { 0x06, 0x04, 0x0C, 0x03, 0x08, 0x00 };
	uint8_t route[3];

	enc7(b, 0x1234, 2);
	CHECK(b[0] == 0x24 && b[1] == 0x34);
	enc7(b, 0x2CA5, 2);
	CHECK(b[0] == 0x59 && b[1] == 0x25);
	enc7(b, 0x0080, 2);
	CHECK(b[0] == 0x01 && b[1] == 0x00);
	enc7(b, 0x0ABC, 2);
	enc7(b + 2, 0x12345678UL, 5);
	CHECK(bytes_eq(b, devid, 7));
	CHECKEQ(dec7(devid + 2, 5), 0x12345678UL);
	enc7(b, 0xC0A80164UL, 5);
	CHECK(bytes_eq(b, ip, 5));
	CHECKEQ(dec7(ip, 5), 0xC0A80164UL);
	enc7(b, 0x0A000005UL, 5);
	CHECKEQ(dec7(b, 5), 0x0A000005UL);
	CHECKEQ(b[0], 0x00);
	enc7(b, 0x01234567UL, 4);
	CHECK(b[0] == 0x09 && b[1] == 0x0D && b[2] == 0x0A && b[3] == 0x67);
	enc7(b, 0xFD80, 3);
	CHECK(b[0] == 0x03 && b[1] == 0x7B && b[2] == 0x00);
	enc7(b, 0x2608, 2);
	CHECK(b[0] == 0x4C && b[1] == 0x08);
	b[0] = 0xDA;
	encbax2(b + 1, b, 1);
	CHECK(b[1] == 0x0A && b[2] == 0x0D);
	encbax2(b, mac_in, 6);
	CHECK(bytes_eq(b, mac_sx, 12));
	memset(route, 0, sizeof(route));
	decbax2(route, route_sx, 6);
	CHECKEQ(route[0], (1 << 1) | (1 << 2) | (1 << 6));
	CHECKEQ(route[1], (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5));
	CHECKEQ(route[2], 1 << 3);
	CHECKEQ(bitmap_len(20), 6);
	CHECKEQ(bitmap_len(8), 2);
	CHECKEQ(bitmap_len(9), 4);
	CHECKEQ(bitmap_len(67), 18);
}

static void test_builder(void)
{
	static const uint8_t ping[] = { 0xF0, 0x00, 0x01, 0x73, 0x7D, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x00, 0x00, 0xF7 };
	static const uint8_t hst[] = { 0xF0, 0x00, 0x01, 0x73, 0x7D, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x0A, 0x01, 0x01, 0x01, 0x07, 0x03, 0x01, 0x04,
		0x01, 0x04, 0x00 };
	static const uint8_t getpv[] = { 0x00, 0x0D, 0x03, 0x02, 0x02, 0x05, 0x04, 0x01, 0x01,
		0x01, 0x05, 0x01, 0x02, 0x07, 0x40 };
	static const uint8_t savegp[] = { 0x00, 0x0B, 0x11, 0x00, 0x01, 0x08, 0x06, 0x01, 0x05,
		0x02, 0x01, 0x00, 0x08 };
	uint8_t buf[256];
	MsgB b;
	MioMsg m;
	int n;

	mb_init(&b, buf, sizeof(buf), 0, 0, 0, 0);
	n = mb_end(&b);
	CHECKEQ(n, 24);
	CHECK(bytes_eq(buf, ping, 24));
	CHECKEQ(msg_parse(buf, n, &m), 0);
	CHECKEQ(m.mclass, MC_PING);

	mb_init(&b, buf, sizeof(buf), 0, 0, 0, 0);
	mb_class(&b, MC_HSTSESN, DC_SESSION);
	mb_blk(&b, DB_PARMVAL);
	mb_item(&b, SI_HSTINSIZEMAX);
	mb_n7(&b, 512, 2);
	mb_itemend(&b);
	mb_blkend(&b);
	n = mb_end(&b);
	CHECKEQ(n, 34);
	CHECK(bytes_eq(buf, hst, 32));
	CHECKEQ(buf[33], 0xF7);
	CHECKEQ(sx_checksum(buf + 5, n - 6), 0);

	mb_init(&b, buf, sizeof(buf), 5, 0x01020304UL, 0, 0);
	mb_class(&b, MC_GETPARMVAL, DC_DEVINFO);
	mb_blk(&b, DB_ARGVAL);
	mb_arg(&b, ARG_AREA, 1);
	mb_blkend(&b);
	mb_blk(&b, DB_PARMLIST);
	mb_pid(&b, DI_DEVNAMEMAX);
	mb_pid(&b, DI_DEVNAME);
	mb_blkend(&b);
	n = mb_end(&b);
	CHECK(bytes_eq(buf + 20, getpv, sizeof(getpv)));
	CHECKEQ(msg_parse(buf, n, &m), 0);
	CHECKEQ(m.pid, 5);
	CHECKEQ(m.serial, 0x01020304UL);
	{
		int v = -1;
		CHECK(msg_arg(&m, ARG_AREA, &v) && v == 1);
	}

	mb_init(&b, buf, sizeof(buf), 5, 0, 0, 0);
	mb_class(&b, MC_SETCMDVAL, DC_NULL);
	mb_blk(&b, DB_CMDVAL);
	mb_item(&b, CMD_SAVELOAD);
	mb_itemval(&b, SL_SAVEGP);
	mb_itemval(&b, 0);
	mb_itemval(&b, 8);
	mb_itemend(&b);
	mb_blkend(&b);
	n = mb_end(&b);
	CHECK(bytes_eq(buf + 20, savegp, sizeof(savegp)));

	buf[n - 2] ^= 1;
	CHECKEQ(msg_parse(buf, n, &m), PERR_CHECKSUM);
}

static void test_parse_devsesn(void)
{
	static const uint8_t body[] = { 0x00, 0x05, 0x01, 0x02, 0x03, 0x04, 0x05, 0, 0, 0, 0, 0, 0, 0, 0,
		0x00, 0x17, 0x41, 0x01, 0x01, 0x14, 0x03, 0x04, 0x04, 0x10, 0x02, 0x00, 0x04, 0x11, 0x02,
		0x00, 0x03, 0x12, 0x01, 0x06, 0x13, 0x05, 0x02, 0x01, 0x01 };
	uint8_t sx[64];
	MioMsg m;
	const uint8_t *v;
	int len, n = 0;

	sx[n++] = 0xF0; sx[n++] = 0x00; sx[n++] = 0x01; sx[n++] = 0x73; sx[n++] = 0x7D;
	memcpy(sx + n, body, sizeof(body));
	n += (int)sizeof(body);
	sx[n] = (uint8_t)sx_checksum(sx + 5, n - 5);
	n++;
	sx[n++] = 0xF7;
	CHECKEQ(msg_parse(sx, n, &m), 0);
	CHECKEQ(m.mclass, MC_DEVSESN);
	CHECK(msg_parm(&m, SI_DEVINSIZEMAX, &v, &len) && len == 2 && dec7(v, 2) == 256);
	CHECK(msg_parm(&m, SI_DEVMIDIPORT, &v, &len) && len == 4 && v[0] == 5 && v[1] == PT_USBD);
}

typedef struct {
	uint8_t *buf;
	long len, cap, pos;
	int nmsgs;
} MemFile;

static int mem_sink(void *u, const uint8_t *sx, int n)
{
	MemFile *f = (MemFile *)u;

	if (f->len + n > f->cap) {
		long cap = f->cap ? f->cap * 2 : 65536;
		while (cap < f->len + n)
			cap *= 2;
		f->buf = (uint8_t *)realloc(f->buf, (size_t)cap);
		f->cap = cap;
	}
	memcpy(f->buf + f->len, sx, (size_t)n);
	f->len += n;
	f->nmsgs++;
	return 0;
}

static int mem_source(void *u, uint8_t *buf, int cap)
{
	MemFile *f = (MemFile *)u;
	int n = 0;

	if (f->pos >= f->len)
		return 0;
	while (f->pos + n < f->len && f->buf[f->pos + n] != 0xF7)
		n++;
	n++;
	if (n > cap)
		return -1;
	memcpy(buf, f->buf + f->pos, (size_t)n);
	f->pos += n;
	return n;
}

static int keep_trying_calls;

static int keep_trying_once(Mio *m)
{
	(void)m;
	return ++keep_trying_calls < 2;
}

static void test_client_sim(void)
{
	Sim *s = sim_new();
	Mio *m = (Mio *)malloc(sizeof(Mio));
	MioLink link;
	MioPort np, *pt;
	MemFile mf;
	char label[32];
	int r, p, i;

	link.send = sim_send;
	link.recv = sim_recv;
	link.ctx = s;
	mio_init(m, &link);

	r = mio_connect(m, 2);
	CHECKEQ(r, 0);
	CHECKEQ(m->pid, 0x0E);
	CHECKEQ(m->serial, SIM_SERIAL);
	CHECKEQ(m->myport[0], 1);
	CHECKEQ(m->myport[1], PT_DIN);
	CHECKEQ(m->opmode, 1);

	r = mio_load(m, NULL, NULL);
	CHECKEQ(r, 0);
	CHECK(strcmp(m->product, "mioXL") == 0);
	CHECK(strcmp(m->devname, "mioXL Demo") == 0);
	CHECKEQ(m->nports, 67);
	CHECKEQ(m->presetmax, 8);
	CHECKEQ(m->presetnum, 1);
	CHECK(strcmp(m->presetname, "Studio") == 0);
	CHECK(strcmp(m->presetnames[1], "Live") == 0);
	CHECK(strcmp(m->presetnames[7], "Preset 8") == 0);
	CHECKEQ(m->hwcount[HWT_DINOUT], 12);
	CHECKEQ(m->hw[HWT_ETH][0].mac[0], 0x02);
	CHECKEQ(m->hw[HWT_ETH][0].mac[5], 0x01);
	CHECKEQ(m->hw[HWT_ETH][0].curip[0], 0xC0A8012FUL);
	CHECK(strcmp(m->uhm[0][1].pname, "PadMaster") == 0);
	CHECKEQ(m->uhm[0][1].nout, 2);
	CHECKEQ(m->features, FEAT_SYSFLT | FEAT_CHFLT | FEAT_REMAP);
	CHECK(mio_writable(m, DC_PORTINFO, PI_ROUTE));
	CHECK(!mio_writable(m, DC_PORTINFO, PI_TYPE));
	CHECK(mio_cmdok(m, CMD_SAVELOAD, SL_SAVEGP));

	pt = mio_port(m, 1);
	CHECK(strcmp(pt->namein, "Atari STe") == 0);
	CHECK(mio_route_get(pt, 2) && mio_route_get(pt, 3) && mio_route_get(pt, 4));
	CHECK(!mio_route_get(pt, 5));
	mio_port_label(m, pt, label);
	CHECK(strcmp(label, "DIN 1") == 0);
	mio_port_label(m, mio_port(m, 10), label);
	CHECK(strcmp(label, "DIN 10 out") == 0);
	mio_port_label(m, mio_port(m, 29), label);
	CHECK(strcmp(label, "Host 1") == 0);
	CHECKEQ(mio_port(m, 29)->uhreserve, 1);
	CHECK(strcmp(mio_port(m, 29)->uh.pname, "KeyStation 49") == 0);
	CHECKEQ(mio_port(m, 5)->sysin[0], SYS1_CLOCK);
	CHECKEQ(mio_port(m, 5)->sysin[1], SYS2_ASENSE);
	CHECKEQ(mio_port(m, 55)->active, 0);
	CHECKEQ(mio_port(m, 67)->type, PT_CTRL);

	r = mio_load_channels(m, 2);
	CHECKEQ(r, 0);
	CHECKEQ(mio_port(m, 2)->chout[9], CHF_PC);
	CHECK(mio_port_hasflt(mio_port(m, 2), 1));
	CHECK(!mio_port_hasflt(mio_port(m, 2), 0));
	r = mio_load_channels(m, 29);
	CHECKEQ(r, 0);
	CHECKEQ(mio_port(m, 29)->remapin[0][1], 2);
	CHECK(mio_port_hasremap(mio_port(m, 29), 0));

	{
		MioPort *p2 = mio_port(m, 2), n2;
		CHECK(p2->featout & FEAT_CHFLT);
		p2->chloaded = 0;
		memset(p2->chout, 0, sizeof(p2->chout));
		n2 = *p2;
		n2.sysout[0] ^= SYS1_STOP;
		CHECKEQ(mio_port_commit(m, p2, &n2), 0);
		CHECKEQ(mio_load_port(m, 2), 0);
		CHECK(mio_port(m, 2)->featout & FEAT_CHFLT);
		CHECKEQ(mio_load_channels(m, 2), 0);
		CHECKEQ(mio_port(m, 2)->chout[9], CHF_PC);
		n2 = *mio_port(m, 2);
		n2.sysout[0] ^= SYS1_STOP;
		CHECKEQ(mio_port_commit(m, mio_port(m, 2), &n2), 0);
	}

	CHECKEQ(mio_load_channels(m, 3), 0);
	np = *mio_port(m, 3);
	strcpy(np.namein, "TX81Z Rack");
	strcpy(np.nameout, "TX81Z Rack");
	np.chin[0] = CHF_CC | CHF_PB;
	np.sysout[1] = SYS2_ASENSE;
	for (i = 0; i < NREMAP; i++)
		np.remapout[3][i] = 9;
	mio_route_put(&np, 30, 1);
	r = mio_port_commit(m, mio_port(m, 3), &np);
	CHECKEQ(r, 0);
	CHECK(m->dirty_preset);
	mio_port(m, 3)->namein[0] = 0;
	mio_port(m, 3)->chin[0] = 0;
	CHECKEQ(mio_load_port(m, 3), 0);
	CHECKEQ(mio_load_channels(m, 3), 0);
	pt = mio_port(m, 3);
	CHECK(strcmp(pt->namein, "TX81Z Rack") == 0);
	CHECKEQ(pt->chin[0], CHF_CC | CHF_PB);
	CHECKEQ(pt->sysout[1], SYS2_ASENSE);
	CHECKEQ(pt->remapout[3][0], 9);
	CHECK(pt->featin & FEAT_CHFLT);
	CHECK(pt->featout & FEAT_SYSFLT);
	CHECK(pt->featout & FEAT_REMAP);
	CHECK(mio_route_get(pt, 30));

	np = *pt;
	strcpy(np.namein, "Bad\x01Name");
	r = mio_port_commit(m, pt, &np);
	CHECK(IS_ACKERR(r) && ACKCODE(r) == ACK_NAMECHR);

	r = mio_set_presetname(m, "Studio 2");
	CHECKEQ(r, 0);
	r = mio_save(m, 4);
	CHECKEQ(r, 0);
	CHECKEQ(m->presetnum, 4);
	CHECK(!m->dirty_preset);
	CHECK(strcmp(m->presetnames[3], "Studio 2") == 0);
	r = mio_load_presetnum(m, 2);
	CHECKEQ(r, 0);
	CHECKEQ(m->presetnum, 2);
	CHECK(strcmp(m->presetname, "Live") == 0);
	CHECK(!mio_route_get(mio_port(m, 3), 30));
	r = mio_load_presetnum(m, 4);
	CHECKEQ(r, 0);
	CHECK(mio_route_get(mio_port(m, 3), 30));

	r = mio_rename_preset(m, 6, "Ambient");
	CHECKEQ(r, 0);
	CHECKEQ(mio_load_presetnames(m), 0);
	CHECK(strcmp(m->presetnames[5], "Ambient") == 0);
	CHECKEQ(m->presetnum, 4);

	{
		uint32_t ip3[3] = { 0x0A000005UL, 0xFF000000UL, 0x0A000001UL };
		r = mio_set_network(m, 1, 0, ip3);
		CHECKEQ(r, 0);
		CHECKEQ(m->hw[HWT_ETH][0].ipmode, 0);
		CHECKEQ(m->hw[HWT_ETH][0].staticip[0], 0x0A000005UL);
		CHECK(m->need_reboot);
		CHECKEQ(mio_load_hw(m), 0);
		CHECKEQ(m->hw[HWT_ETH][0].staticip[0], 0x0A000005UL);
		CHECKEQ(m->hw[HWT_ETH][0].curip[0], 0x0A000005UL);
	}

	r = mio_usbh_release(m, 29);
	CHECKEQ(r, 0);
	CHECKEQ(mio_port(m, 29)->uhreserve, 0);
	r = mio_usbh_reserve(m, 31, 1, 2, 2);
	CHECKEQ(r, 0);
	pt = mio_port(m, 31);
	CHECKEQ(pt->uhreserve, 1);
	CHECKEQ(pt->uhr.vid, 0x1F3A);
	CHECKEQ(pt->uhportnumr, 2);
	CHECK(strcmp(pt->namein, "PadMaster 2") == 0);

	memset(&mf, 0, sizeof(mf));
	r = mio_backup(m, BR_ALL, 0, mem_sink, &mf, NULL, NULL, NULL);
	CHECKEQ(r, 0);
	CHECK(mf.nmsgs > 10);
	{
		uint8_t pt8, fw[4], nchap;
		uint32_t seq, serial;
		uint16_t pid;
		int n0 = (int)((uint8_t *)memchr(mf.buf, 0xF7, (size_t)mf.len) - mf.buf + 1);
		CHECKEQ(bulk_info(mf.buf, n0, &pt8, &seq, &pid, &serial, fw, &nchap), 0);
		CHECKEQ(pt8, BP_START);
		CHECKEQ(seq, 1);
		CHECKEQ(pid, 0x0E);
		CHECKEQ(serial, SIM_SERIAL);
		CHECKEQ(nchap, 9);
	}
	printf("  backup: %d messages, %ld bytes\n", mf.nmsgs, mf.len);

	r = mio_set_devname(m, "Changed");
	CHECKEQ(r, 0);
	r = mio_rename_preset(m, 2, "Gone");
	CHECKEQ(r, 0);
	mf.pos = 0;
	r = mio_restore(m, mem_source, &mf, mf.nmsgs, NULL, NULL, NULL);
	CHECKEQ(r, 0);
	CHECKEQ(mio_load(m, NULL, NULL), 0);
	CHECK(strcmp(m->devname, "mioXL Demo") == 0);
	CHECK(strcmp(m->presetnames[1], "Live") == 0);
	CHECK(strcmp(m->presetnames[5], "Ambient") == 0);
	CHECK(strcmp(mio_port(m, 31)->namein, "PadMaster 2") == 0);

	{
		MemFile bad = mf;
		uint8_t *copy = (uint8_t *)malloc((size_t)mf.len);
		memcpy(copy, mf.buf, (size_t)mf.len);
		bad.buf = copy;
		bad.pos = 0;
		CHECKEQ(copy[27], BP_START);
		enc7(copy + 32, 0x0F, 2);
		r = mio_restore(m, mem_source, &bad, mf.nmsgs, NULL, NULL, NULL);
		CHECKEQ(r, E_DEVABORT);
		free(copy);
	}

	r = mio_setgroup_reset(m, SGR1_NOROUTES, 0);
	CHECKEQ(r, 0);
	for (p = 1; p <= m->nports; p++)
		CHECK(!mio_port(m, p)->route[0] && !mio_port(m, p)->route[1]);
	CHECK(m->dirty_preset);
	r = mio_load_presetnum(m, 1);
	CHECKEQ(r, 0);
	CHECK(mio_route_get(mio_port(m, 1), 2));

	{
		MsgB b;
		MioMsg resp;
		int n;
		m->trans++;
		mb_init(&b, m->tx, SX_MAX, m->pid, m->serial, m->sess, m->trans);
		mb_class(&b, MC_HSTSESN, DC_SESSION);
		mb_blk(&b, DB_PARMVAL);
		mb_item(&b, SI_HSTINSIZEMAX);
		mb_n7(&b, 90, 2);
		mb_itemend(&b);
		mb_blkend(&b);
		n = mb_end(&b);
		CHECKEQ(mio_xact(m, n, &resp, 1000), 0);
		m->product[0] = 0;
		m->devname[0] = 0;
		CHECKEQ(mio_load_device(m), 0);
		CHECK(strcmp(m->product, "mioXL") == 0);
		CHECK(strcmp(m->devname, "mioXL Demo") == 0);
		CHECKEQ(mio_connect(m, 1), 0);
	}

	CHECKEQ(mio_ping(m), 0);
	CHECKEQ(mio_notify(m, 1), 0);
	CHECKEQ(mio_poll_monitor(m), 0);

	{
		MioPort *pt = mio_port(m, 1), want;
		int ch;
		CHECKEQ(mio_load_channels(m, 1), 0);
		want = *pt;
		memset(pt->chin, 0x55, sizeof(pt->chin));
		memset(pt->chout, 0x55, sizeof(pt->chout));
		memset(pt->remapin, 0x55, sizeof(pt->remapin));
		memset(pt->remapout, 0x55, sizeof(pt->remapout));
		for (ch = 1; ch <= 16; ch++) {
			CHECKEQ(mio_channel_start(m, 1, ch), 0);
			do
				r = mio_channel_poll(m);
			while (r == 1);
			CHECKEQ(r, 0);
		}
		CHECK(bytes_eq(pt->chin, want.chin, sizeof(want.chin)));
		CHECK(bytes_eq(pt->chout, want.chout, sizeof(want.chout)));
		CHECK(bytes_eq((uint8_t *)pt->remapin, (uint8_t *)want.remapin, sizeof(want.remapin)));
		CHECK(bytes_eq((uint8_t *)pt->remapout, (uint8_t *)want.remapout, sizeof(want.remapout)));
		CHECKEQ(mio_channel_start(m, 1, 1), 0);
		CHECKEQ(mio_ping(m), 0);
		CHECKEQ(mio_channel_poll(m), E_ABORT);
		CHECKEQ(mio_ping(m), 0);
	}
	{
		MioPort t;
		memset(&t, 0, sizeof(t));
		CHECK(!mio_port_chactive(&t));
		t.featin = FEAT_SYSFLT;
		CHECK(!mio_port_chactive(&t));
		t.featout = FEAT_CHFLT;
		CHECK(mio_port_chactive(&t));
		t.featout = 0;
		t.featin = FEAT_REMAP;
		CHECK(mio_port_chactive(&t));
	}

	np = *mio_port(m, 1);
	np.sysin[1] |= SYS2_SYSEX;
	r = mio_port_commit(m, mio_port(m, 1), &np);
	CHECKEQ(r, 0);
	CHECK(sim_is_deaf(s));
	r = mio_ping(m);
	CHECKEQ(r, E_TIMEOUT);
	CHECKEQ(m->req.attempts, 1);

	m->keep_trying = keep_trying_once;
	r = mio_poll_monitor(m);
	CHECKEQ(r, E_TIMEOUT);
	CHECKEQ(keep_trying_calls, 2);
	CHECKEQ(m->req.attempts, 3);
	CHECK(m->req.abandoned);
	CHECKEQ(m->req.mclass, MC_GETPARMVAL);
	CHECKEQ(m->req.dclass, DC_MIDIINFO);
	CHECKEQ(m->req.id, MI_MONIN);

	CHECKEQ(mio_channel_start(m, 1, 3), 0);
	CHECKEQ(mio_channel_poll(m), 1);
	clock_skew += 3000;
	CHECKEQ(mio_channel_poll(m), 1);
	CHECKEQ(m->req.attempts, 2);
	clock_skew += 3000;
	CHECKEQ(mio_channel_poll(m), 1);
	CHECKEQ(m->req.attempts, 3);
	clock_skew += 3000;
	CHECKEQ(mio_channel_poll(m), E_TIMEOUT);
	CHECKEQ(m->req.port, 1);
	CHECKEQ(m->req.channel, 3);
	CHECKEQ(mio_channel_poll(m), E_ABORT);

	free(mf.buf);
	mio_free(m);
	free(m);
	sim_free(s);
}

int main(void)
{
	srand(1);
	test_encodings();
	test_builder();
	test_parse_devsesn();
	test_client_sim();
	printf("%d checks, %d failures\n", checks, fails);
	return fails ? 1 : 0;
}
