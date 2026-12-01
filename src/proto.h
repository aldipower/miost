#ifndef PROTO_H
#define PROTO_H

#include <stdint.h>

#define SX_MAX 4096

enum {
	MC_PING = 0x00,
	MC_HSTSESN = 0x01,
	MC_GETPARMDEF = 0x02,
	MC_GETPARMVAL = 0x03,
	MC_GETCMDDEF = 0x04,
	MC_SETPARMVAL = 0x10,
	MC_SETCMDVAL = 0x11,
	MC_ACK = 0x40,
	MC_DEVSESN = 0x41,
	MC_RETPARMDEF = 0x42,
	MC_RETPARMVAL = 0x43,
	MC_RETCMDDEF = 0x44,
	MC_NOTPARMVAL = 0x50,
	MC_BULK = 0x70
};

enum {
	DC_NULL = 0x00,
	DC_SESSION = 0x01,
	DC_DEVINFO = 0x02,
	DC_DEVFEAT = 0x03,
	DC_HWINFO = 0x04,
	DC_MIDIINFO = 0x05,
	DC_PORTINFO = 0x06,
	DC_MIDIFEAT = 0x07,
	DC_BULK = 0x70
};
#define DC_COUNT 8

enum {
	DB_PARMLIST = 0x01,
	DB_PARMDEF = 0x02,
	DB_PARMVAL = 0x03,
	DB_ARGVAL = 0x04,
	DB_CMDDEF = 0x05,
	DB_CMDVAL = 0x06,
	DB_BULKHDR = 0x70
};

enum {
	ARG_AREA = 0x01,
	ARG_SCENE = 0x02,
	ARG_HWTYPE = 0x03,
	ARG_HWID = 0x04,
	ARG_PORT = 0x05,
	ARG_CHANNEL = 0x06,
	ARG_AMP = 0x07,
	ARG_USBHMIDI = 0x08,
	ARG_PRESET = 0x09
};

enum {
	ACK_OK = 0x00,
	ACK_MALFORMED = 0x01,
	ACK_MCLASS = 0x02,
	ACK_DCLASS = 0x03,
	ACK_INTOOBIG = 0x04,
	ACK_OUTTOOBIG = 0x05,
	ACK_BLKLEN = 0x06,
	ACK_BLKTYPE = 0x07,
	ACK_ARGID = 0x08,
	ACK_ARGVAL = 0x09,
	ACK_PARMID = 0x0A,
	ACK_PARMVAL = 0x0B,
	ACK_NAMECHR = 0x0C,
	ACK_CMDID = 0x0D,
	ACK_CMDVAL = 0x0E,
	ACK_CMDARG = 0x0F,
	ACK_NOARG = 0x10,
	ACK_SUBID = 0x11,
	ACK_SUBVAL = 0x12,
	ACK_CMDFAIL = 0x13
};

#define PF_WRITE 0x01
#define PF_REBOOT 0x02
#define PF_CONST 0x02
#define PF_PRESET 0x04
#define PF_SCENE 0x08
#define PF_KNOWN 0x80

enum {
	SI_HSTINSIZEMAX = 0x01,
	SI_DEVINSIZEMAX = 0x10,
	SI_DEVOUTSIZEMAX = 0x11,
	SI_DEVOPMODE = 0x12,
	SI_DEVMIDIPORT = 0x13
};

enum {
	DI_PRODUCTNAME = 0x01,
	DI_MFGNAME = 0x02,
	DI_MODELNUMBER = 0x03,
	DI_SERIAL = 0x04,
	DI_FWVER = 0x05,
	DI_HWVER = 0x06,
	DI_DEVNAMEMAX = 0x07,
	DI_USERDATAMAX = 0x08,
	DI_DININ = 0x09,
	DI_DINOUT = 0x0A,
	DI_USBD = 0x0B,
	DI_USBH = 0x0C,
	DI_ETH = 0x0D,
	DI_CTRL = 0x0E,
	DI_HWNAMEMAX = 0x0F,
	DI_DEVINSIZEMAX = 0x10,
	DI_DEVOUTSIZEMAX = 0x11,
	DI_OPMODE = 0x12,
	DI_MIDIPORT = 0x13,
	DI_PRESETMAX = 0x14,
	DI_PRESETNAMEMAX = 0x15,
	DI_PRESETUSERMAX = 0x16,
	DI_SCENEMAX = 0x17,
	DI_SHADOWMAX = 0x18,
	DI_NOTIFYTIMEOUT = 0x19,
	DI_DEVNAME = 0x40,
	DI_USERDATA = 0x41
};

enum {
	DF_PRESETNUM = 0x01,
	DF_PRESETNAME = 0x02,
	DF_PRESETUSER = 0x03,
	DF_SCENENUM = 0x04
};

enum {
	HWT_DININ = 0x01,
	HWT_DINOUT = 0x02,
	HWT_USBD = 0x03,
	HWT_USBH = 0x04,
	HWT_ETH = 0x05,
	HWT_CTRL = 0x06
};

enum {
	HW_NAME = 0x01,
	HW_USBDFLAGS = 0x10,
	HW_USBDCONNECT = 0x11,
	HW_USBDPORTMAX = 0x12,
	HW_USBDPORTCOUNT = 0x13,
	HW_USBHJACKS = 0x20,
	HW_USBHPORTMAX = 0x21,
	HW_USBHPORTCOUNT = 0x22,
	HW_USBHMULTIMAX = 0x23,
	HW_USBHMULTIROUTE = 0x24,
	HW_UHM_VID = 0x28,
	HW_UHM_PID = 0x29,
	HW_UHM_VNAME = 0x2A,
	HW_UHM_PNAME = 0x2B,
	HW_UHM_SERIAL = 0x2C,
	HW_UHM_IN = 0x2D,
	HW_UHM_OUT = 0x2E,
	HW_UHM_IDENT = 0x2F,
	HW_ETHMAC = 0x30,
	HW_ETHCONNECT = 0x31,
	HW_ETHCURIP = 0x32,
	HW_ETHDEVNAME = 0x33,
	HW_ETHIPMODE = 0x34,
	HW_ETHSTATICIP = 0x35,
	HW_ETHPORTMAX = 0x36,
	HW_ETHPORTCOUNT = 0x37,
	HW_CTRLTYPE = 0x40,
	HW_CTRLFLAGS = 0x41
};

enum {
	MI_PORTCOUNT = 0x01,
	MI_DIN = 0x02,
	MI_CTRL = 0x03,
	MI_USBD = 0x04,
	MI_USBH = 0x05,
	MI_ETH = 0x06,
	MI_PORTNAMEMAX = 0x07,
	MI_USBDNAMEMAX = 0x08,
	MI_ETHNAMEMAX = 0x09,
	MI_FEATURES = 0x0A,
	MI_AMPALGMAX = 0x0B,
	MI_AMPOPMAX = 0x0C,
	MI_AMPCRMMAX = 0x0D,
	MI_AMPLUTMAX = 0x0E,
	MI_AMPOPAMAX = 0x0F,
	MI_AMPNAMEMAX = 0x10,
	MI_AMPUSERMAX = 0x11,
	MI_MONIN = 0x12,
	MI_MONOUT = 0x13
};

enum {
	PT_DIN = 0x01,
	PT_USBD = 0x02,
	PT_USBH = 0x03,
	PT_ETH = 0x04,
	PT_CTRL = 0x05
};

enum {
	CT_PRESETSCENE = 0x01,
	CT_FAILOVER = 0x02,
	CT_AUTOMATION = 0x03
};

enum {
	PI_TYPE = 0x01,
	PI_IDENT = 0x02,
	PI_CONNECT = 0x03,
	PI_ACTIVE = 0x04,
	PI_SUPPORT = 0x05,
	PI_ENABLE = 0x06,
	PI_ROUTE = 0x07,
	PI_FEATIN = 0x08,
	PI_FEATOUT = 0x09,
	PI_NAMEIN = 0x0A,
	PI_NAMEOUT = 0x0B,
	PI_SYSIN = 0x0C,
	PI_SYSOUT = 0x0D,
	PI_CHIN = 0x0E,
	PI_CHOUT = 0x0F,
	PI_REMAPIN = 0x10,
	PI_REMAPOUT = 0x11,
	PI_AMPIN = 0x12,
	PI_AMPOUT = 0x13,
	PI_USBDNAME = 0x1F,
	PI_UH_VID = 0x20,
	PI_UH_PID = 0x21,
	PI_UH_VNAME = 0x22,
	PI_UH_PNAME = 0x23,
	PI_UH_SERIAL = 0x24,
	PI_UH_IN = 0x25,
	PI_UH_OUT = 0x26,
	PI_UH_IDENT = 0x27,
	PI_UH_PORTNUM = 0x28,
	PI_UH_RESERVE = 0x29,
	PI_UH_VIDR = 0x2A,
	PI_UH_PIDR = 0x2B,
	PI_UH_VNAMER = 0x2C,
	PI_UH_PNAMER = 0x2D,
	PI_UH_SERIALR = 0x2E,
	PI_UH_PORTNUMR = 0x2F,
	PI_ETH_FLAGS = 0x30,
	PI_ETH_PORT = 0x31,
	PI_ETH_NAME = 0x32,
	PI_ETH_NAMEN = 0x33,
	PI_ETH_IPX = 0x34,
	PI_ETH_PORTX = 0x35,
	PI_ETH_NAMEX = 0x36,
	PI_ETH_IPR = 0x37,
	PI_ETH_PORTR = 0x38,
	PI_ETH_NAMER = 0x39,
	PI_PRESETSEL = 0x40,
	PI_SCENESEL = 0x41
};

#define PSUP_IN 0x01
#define PSUP_OUT 0x02
#define PSUP_RUNSTAT 0x04

#define FEAT_SYSFLT 0x01
#define FEAT_CHFLT 0x02
#define FEAT_REMAP 0x04
#define FEAT_AMP 0x08

#define SYS1_CLOCK 0x01
#define SYS1_START 0x02
#define SYS1_CONT 0x04
#define SYS1_STOP 0x08
#define SYS1_MTC 0x10
#define SYS1_SPP 0x20
#define SYS1_SONGSEL 0x40
#define SYS2_TUNE 0x01
#define SYS2_ASENSE 0x02
#define SYS2_RESET 0x04
#define SYS2_SYSEX 0x08

#define CHF_NOTEOFF 0x01
#define CHF_NOTEON 0x02
#define CHF_POLYAT 0x04
#define CHF_CC 0x08
#define CHF_PC 0x10
#define CHF_CHAT 0x20
#define CHF_PB 0x40
#define NREMAP 7

#define ETHF_ENABLE 0x01
#define ETHF_INITIATOR 0x02
#define ETHF_BYNAME 0x04

#define SEL_ENABLE 0x01
#define SEL_CC 0x02
#define SEL_CONT 0x04
#define SEL_INVERT 0x08

enum {
	CMD_DEVMODE = 0x01,
	CMD_SAVELOAD = 0x02,
	CMD_SETGROUP = 0x03,
	CMD_BULKREQ = 0x04,
	CMD_NOTIFY = 0x05
};

enum {
	DM_REBOOT = 0x01,
	DM_BOOTLOADER = 0x02,
	DM_ERASE = 0x03,
	DM_ERASEBL = 0x04,
	DM_SHUTDOWN = 0x05
};

enum {
	SL_SAVEGP = 0x01,
	SL_SAVEGLOBAL = 0x02,
	SL_SAVEPRESET = 0x03,
	SL_LOADGP = 0x41,
	SL_LOADGLOBAL = 0x42,
	SL_LOADPRESET = 0x43
};

#define SG_RESET 0x01
#define SGR1_PORTS_ON 0x01
#define SGR1_NOROUTES 0x02
#define SGR1_NOINPROC 0x04
#define SGR1_NOOUTPROC 0x08
#define SGR2_USBH 0x01
#define SGR2_ETH 0x02
#define SGR2_AMP 0x04

enum {
	BR_ALL = 0x01,
	BR_PRESETALL = 0x02,
	BR_GLOBAL = 0x03,
	BR_PRESET = 0x04,
	BR_GLOBALPRESET = 0x05
};

#define NT_REGISTER 0x01
#define NT_UNREGISTER 0x02
#define NT_ALL 0x00

enum {
	BP_START = 0x01,
	BP_END = 0x02,
	BP_CHSTART = 0x03,
	BP_CHEND = 0x04,
	BP_PAGE = 0x05,
	BP_ACK = 0x40
};

enum {
	BA_OK = 0,
	BA_RESEND = 1,
	BA_ABORT = 2
};

enum {
	PERR_SHORT = -1,
	PERR_HEADER = -2,
	PERR_LENGTH = -3,
	PERR_CHECKSUM = -4
};

void enc7(uint8_t *p, uint32_t v, int n);
uint32_t dec7(const uint8_t *p, int n);
void encbax2(uint8_t *out, const uint8_t *in, int n);
void decbax2(uint8_t *out, const uint8_t *in, int n2);
int bitmap_len(int nports);

typedef struct {
	uint8_t *buf;
	int cap;
	int len;
	int lenpos;
	int nblkpos;
	int blkpos;
	int blkcount;
	int itempos;
	int err;
} MsgB;

void mb_init(MsgB *b, uint8_t *buf, int cap, uint16_t pid, uint32_t serial,
	uint32_t sess, uint32_t trans);
void mb_class(MsgB *b, uint8_t mclass, uint8_t dclass);
void mb_byte(MsgB *b, uint8_t v);
void mb_bytes(MsgB *b, const uint8_t *p, int n);
void mb_n7(MsgB *b, uint32_t v, int n);
void mb_str(MsgB *b, const char *s);
void mb_blk(MsgB *b, uint8_t type);
void mb_blkend(MsgB *b);
void mb_arg(MsgB *b, uint8_t id, uint8_t val);
void mb_pid(MsgB *b, uint8_t id);
void mb_pdef(MsgB *b, uint8_t id, uint8_t flags);
void mb_item(MsgB *b, uint8_t id);
void mb_itemval(MsgB *b, uint8_t val);
void mb_itemend(MsgB *b);
int mb_end(MsgB *b);

typedef struct {
	uint16_t pid;
	uint32_t serial;
	uint32_t sess;
	uint32_t trans;
	uint8_t mclass;
	uint8_t dclass;
	const uint8_t *content;
	int clen;
} MioMsg;

typedef struct {
	uint8_t type;
	const uint8_t *data;
	int len;
} MioBlk;

typedef struct {
	const uint8_t *p;
	const uint8_t *end;
	int left;
} BlkIter;

typedef struct {
	const uint8_t *p;
	const uint8_t *end;
	int left;
	uint8_t type;
} ItemIter;

typedef struct {
	uint8_t id;
	uint8_t val;
	const uint8_t *data;
	int len;
} MioItem;

int msg_parse(const uint8_t *sx, int n, MioMsg *m);
int msg_isours(const uint8_t *sx, int n);
void bi_init(BlkIter *it, const MioMsg *m);
int bi_next(BlkIter *it, MioBlk *b);
void ii_init(ItemIter *it, const MioBlk *b);
int ii_next(ItemIter *it, MioItem *item);
int msg_arg(const MioMsg *m, uint8_t argid, int *val);
int msg_parm(const MioMsg *m, uint8_t id, const uint8_t **val, int *len);
int sx_checksum(const uint8_t *p, int n);

#endif
