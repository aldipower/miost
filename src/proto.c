#include <string.h>
#include "proto.h"

static const uint8_t hdr[5] = { 0xF0, 0x00, 0x01, 0x73, 0x7D };

void enc7(uint8_t *p, uint32_t v, int n)
{
	int i;

	for (i = n - 1; i >= 0; i--) {
		p[i] = (uint8_t)(v & 0x7F);
		v >>= 7;
	}
}

uint32_t dec7(const uint8_t *p, int n)
{
	uint32_t v = 0;
	int i;

	for (i = 0; i < n; i++)
		v = (v << 7) | (p[i] & 0x7F);
	return v;
}

void encbax2(uint8_t *out, const uint8_t *in, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		out[2 * i] = in[i] & 0x0F;
		out[2 * i + 1] = (in[i] >> 4) & 0x0F;
	}
}

void decbax2(uint8_t *out, const uint8_t *in, int n2)
{
	int i;

	for (i = 0; i + 1 < n2; i += 2)
		out[i / 2] = (uint8_t)((in[i] & 0x0F) | ((in[i + 1] & 0x0F) << 4));
}

int bitmap_len(int nports)
{
	if (nports < 1)
		return 2;
	return (((nports - 1) / 8) + 1) * 2;
}

int sx_checksum(const uint8_t *p, int n)
{
	unsigned sum = 0;

	while (n-- > 0)
		sum += *p++;
	return (int)((0x100 - (sum & 0xFF)) & 0x7F);
}

static void put(MsgB *b, uint8_t v)
{
	if (b->len >= b->cap) {
		b->err = 1;
		return;
	}
	b->buf[b->len++] = v;
}

void mb_init(MsgB *b, uint8_t *buf, int cap, uint16_t pid, uint32_t serial,
	uint32_t sess, uint32_t trans)
{
	uint8_t tmp[15];

	b->buf = buf;
	b->cap = cap;
	b->len = 0;
	b->err = 0;
	b->nblkpos = -1;
	b->blkpos = -1;
	b->blkcount = -1;
	b->itempos = -1;
	mb_bytes(b, hdr, 5);
	enc7(tmp, pid, 2);
	enc7(tmp + 2, serial, 5);
	enc7(tmp + 7, sess, 4);
	enc7(tmp + 11, trans, 4);
	mb_bytes(b, tmp, 15);
	b->lenpos = b->len;
	put(b, 0);
	put(b, 0);
}

void mb_class(MsgB *b, uint8_t mclass, uint8_t dclass)
{
	put(b, mclass);
	put(b, dclass);
}

void mb_byte(MsgB *b, uint8_t v)
{
	put(b, (uint8_t)(v & 0x7F));
}

void mb_bytes(MsgB *b, const uint8_t *p, int n)
{
	while (n-- > 0)
		put(b, *p++);
}

void mb_n7(MsgB *b, uint32_t v, int n)
{
	uint8_t tmp[5];

	enc7(tmp, v, n);
	mb_bytes(b, tmp, n);
}

void mb_str(MsgB *b, const char *s)
{
	while (*s)
		put(b, (uint8_t)(*s++ & 0x7F));
}

void mb_blk(MsgB *b, uint8_t type)
{
	if (b->nblkpos < 0) {
		b->nblkpos = b->len;
		put(b, 0);
	}
	if (!b->err)
		b->buf[b->nblkpos]++;
	b->blkpos = b->len;
	put(b, 0);
	put(b, type);
	if (type != DB_BULKHDR) {
		b->blkcount = b->len;
		put(b, 0);
	} else {
		b->blkcount = -1;
	}
}

static void count(MsgB *b)
{
	if (b->blkcount >= 0 && !b->err)
		b->buf[b->blkcount]++;
}

void mb_blkend(MsgB *b)
{
	int size = b->len - b->blkpos;

	if (b->err)
		return;
	if (size > 0x7F)
		b->err = 1;
	else
		b->buf[b->blkpos] = (uint8_t)size;
	b->blkpos = -1;
	b->blkcount = -1;
}

void mb_arg(MsgB *b, uint8_t id, uint8_t val)
{
	count(b);
	put(b, id);
	put(b, val);
}

void mb_pid(MsgB *b, uint8_t id)
{
	count(b);
	put(b, id);
}

void mb_pdef(MsgB *b, uint8_t id, uint8_t flags)
{
	count(b);
	put(b, id);
	put(b, flags);
}

void mb_item(MsgB *b, uint8_t id)
{
	count(b);
	b->itempos = b->len;
	put(b, 0);
	put(b, id);
}

void mb_itemval(MsgB *b, uint8_t val)
{
	put(b, val);
}

void mb_itemend(MsgB *b)
{
	int size = b->len - b->itempos;

	if (b->err)
		return;
	if (size > 0x7F)
		b->err = 1;
	else
		b->buf[b->itempos] = (uint8_t)size;
	b->itempos = -1;
}

int mb_end(MsgB *b)
{
	int clen = b->len - (b->lenpos + 2);

	if (b->err || clen > 0x3FFF)
		return -1;
	enc7(b->buf + b->lenpos, (uint32_t)clen, 2);
	put(b, (uint8_t)sx_checksum(b->buf + 5, b->len - 5));
	put(b, 0xF7);
	return b->err ? -1 : b->len;
}

int msg_isours(const uint8_t *sx, int n)
{
	return n >= 5 && memcmp(sx, hdr, 5) == 0;
}

int msg_parse(const uint8_t *sx, int n, MioMsg *m)
{
	int clen;

	if (n < 24)
		return PERR_SHORT;
	if (!msg_isours(sx, n) || sx[n - 1] != 0xF7)
		return PERR_HEADER;
	clen = (int)dec7(sx + 20, 2);
	if (n != 24 + clen)
		return PERR_LENGTH;
	if (sx_checksum(sx + 5, 18 + clen) != 0)
		return PERR_CHECKSUM;
	m->pid = (uint16_t)dec7(sx + 5, 2);
	m->serial = dec7(sx + 7, 5);
	m->sess = dec7(sx + 12, 4);
	m->trans = dec7(sx + 16, 4);
	m->content = sx + 22;
	m->clen = clen;
	m->mclass = clen >= 1 ? sx[22] : MC_PING;
	m->dclass = clen >= 2 ? sx[23] : DC_NULL;
	return 0;
}

void bi_init(BlkIter *it, const MioMsg *m)
{
	it->end = m->content + m->clen;
	if (m->clen >= 3) {
		it->left = m->content[2];
		it->p = m->content + 3;
	} else {
		it->left = 0;
		it->p = it->end;
	}
}

int bi_next(BlkIter *it, MioBlk *b)
{
	int size;

	if (it->left <= 0 || it->p + 2 > it->end)
		return 0;
	size = it->p[0];
	if (size < 2 || it->p + size > it->end)
		return 0;
	b->type = it->p[1];
	b->data = it->p + 2;
	b->len = size - 2;
	it->p += size;
	it->left--;
	return 1;
}

void ii_init(ItemIter *it, const MioBlk *b)
{
	it->type = b->type;
	it->end = b->data + b->len;
	if (b->type == DB_BULKHDR || b->len < 1) {
		it->left = 0;
		it->p = it->end;
		return;
	}
	it->left = b->data[0];
	it->p = b->data + 1;
}

int ii_next(ItemIter *it, MioItem *item)
{
	int size;

	if (it->left <= 0 || it->p >= it->end)
		return 0;
	switch (it->type) {
	case DB_PARMLIST:
		item->id = it->p[0];
		item->val = 0;
		item->data = it->p + 1;
		item->len = 0;
		it->p += 1;
		break;
	case DB_ARGVAL:
	case DB_PARMDEF:
		if (it->p + 2 > it->end)
			return 0;
		item->id = it->p[0];
		item->val = it->p[1];
		item->data = it->p + 1;
		item->len = 1;
		it->p += 2;
		break;
	case DB_PARMVAL:
	case DB_CMDDEF:
	case DB_CMDVAL:
		size = it->p[0];
		if (size < 2 || it->p + size > it->end)
			return 0;
		item->id = it->p[1];
		if (it->type == DB_CMDVAL) {
			if (size < 3)
				return 0;
			item->val = it->p[2];
			item->data = it->p + 3;
			item->len = size - 3;
		} else {
			item->val = size > 2 ? it->p[2] : 0;
			item->data = it->p + 2;
			item->len = size - 2;
		}
		it->p += size;
		break;
	default:
		return 0;
	}
	it->left--;
	return 1;
}

int msg_arg(const MioMsg *m, uint8_t argid, int *val)
{
	BlkIter bi;
	MioBlk b;
	ItemIter ii;
	MioItem item;

	bi_init(&bi, m);
	while (bi_next(&bi, &b)) {
		if (b.type != DB_ARGVAL)
			continue;
		ii_init(&ii, &b);
		while (ii_next(&ii, &item)) {
			if (item.id == argid) {
				*val = item.val;
				return 1;
			}
		}
	}
	return 0;
}

int msg_parm(const MioMsg *m, uint8_t id, const uint8_t **val, int *len)
{
	BlkIter bi;
	MioBlk b;
	ItemIter ii;
	MioItem item;

	bi_init(&bi, m);
	while (bi_next(&bi, &b)) {
		if (b.type != DB_PARMVAL)
			continue;
		ii_init(&ii, &b);
		while (ii_next(&ii, &item)) {
			if (item.id == id) {
				*val = item.data;
				*len = item.len;
				return 1;
			}
		}
	}
	return 0;
}
