#include <stdint.h>
#include <string.h>
#include <mint/osbind.h>
#include <mint/ostruct.h>
#include "proto.h"
#include "mio.h"
#include "atari.h"

#define MIDIBUF 16384
#define GAP_MS 400L

static char midibuf[MIDIBUF];
static _IOREC *mrec;
static _IOREC saved;
static int midi_is_open;

static uint8_t acc[SX_MAX];
static int acclen;
static int insx;
static long lastbyte;

static long rd_hz200(void)
{
	return *(volatile long *)0x4BAL;
}

long plat_ms(void)
{
	return Supexec(rd_hz200) * 5L;
}

uint32_t plat_rand(void)
{
	return ((uint32_t)Random() << 8) ^ (uint32_t)plat_ms();
}

static long swap_in(void)
{
	short sr;

	__asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr));
	saved = *mrec;
	mrec->ibuf = midibuf;
	mrec->ibufsiz = MIDIBUF;
	mrec->ibufhd = 0;
	mrec->ibuftl = 0;
	mrec->ibuflow = MIDIBUF / 4;
	mrec->ibufhi = MIDIBUF / 4 * 3;
	__asm__ volatile ("move.w %0,%%sr" : : "d"(sr));
	return 0;
}

static long swap_out(void)
{
	short sr;

	__asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr));
	*mrec = saved;
	mrec->ibufhd = 0;
	mrec->ibuftl = 0;
	__asm__ volatile ("move.w %0,%%sr" : : "d"(sr));
	return 0;
}

void midi_open(void)
{
	if (midi_is_open)
		return;
	mrec = (_IOREC *)Iorec(2);
	Supexec(swap_in);
	midi_is_open = 1;
	insx = 0;
	acclen = 0;
}

void midi_close(void)
{
	if (!midi_is_open)
		return;
	Supexec(swap_out);
	midi_is_open = 0;
}

void midi_flush(void)
{
	while (Bconstat(3))
		Bconin(3);
	insx = 0;
	acclen = 0;
}

int midi_send(void *ctx, const uint8_t *sx, int n)
{
	(void)ctx;
	if (n <= 0)
		return 0;
	Midiws(n - 1, sx);
	return 0;
}

int midi_recv(void *ctx, uint8_t *buf, int cap, long timeout)
{
	long t0 = plat_ms(), now;
	int c, got;

	(void)ctx;
	for (;;) {
		got = 0;
		while (Bconstat(3)) {
			c = (int)(Bconin(3) & 0xFF);
			got = 1;
			if (c >= 0xF8)
				continue;
			if (c == 0xF0) {
				insx = 1;
				acclen = 0;
				acc[acclen++] = (uint8_t)c;
				continue;
			}
			if (!insx)
				continue;
			if (c == 0xF7) {
				acc[acclen++] = (uint8_t)c;
				insx = 0;
				if (acclen > cap)
					continue;
				memcpy(buf, acc, (size_t)acclen);
				return acclen;
			}
			if (c & 0x80) {
				insx = 0;
				continue;
			}
			if (acclen < SX_MAX - 1)
				acc[acclen++] = (uint8_t)c;
			else
				insx = 0;
		}
		now = plat_ms();
		if (got)
			lastbyte = now;
		if (insx) {
			if (now - lastbyte > GAP_MS)
				insx = 0;
			else if (timeout > 0)
				continue;
		}
		if (now - t0 >= timeout)
			return 0;
	}
}

int file_write_all(const char *path, const uint8_t *data, long n)
{
	long fh = Fcreate(path, 0);

	if (fh < 0)
		return -1;
	if (n > 0 && Fwrite((short)fh, n, data) != n) {
		Fclose((short)fh);
		return -1;
	}
	Fclose((short)fh);
	return 0;
}

uint8_t *file_read_all(const char *path, long *n)
{
	long fh = Fopen(path, 0), size;
	uint8_t *p;

	if (fh < 0)
		return NULL;
	size = Fseek(0, (short)fh, 2);
	Fseek(0, (short)fh, 0);
	if (size <= 0 || size > 1024L * 1024L) {
		Fclose((short)fh);
		return NULL;
	}
	p = (uint8_t *)Malloc(size);
	if (!p) {
		Fclose((short)fh);
		return NULL;
	}
	if (Fread((short)fh, size, p) != size) {
		Mfree(p);
		Fclose((short)fh);
		return NULL;
	}
	Fclose((short)fh);
	*n = size;
	return p;
}

void file_free(uint8_t *p)
{
	if (p)
		Mfree(p);
}

void cur_dir(char *buf)
{
	short drv = Dgetdrv();

	buf[0] = (char)('A' + drv);
	buf[1] = ':';
	Dgetpath(buf + 2, 0);
	if (!buf[2])
		strcpy(buf + 2, "\\");
	else if (buf[strlen(buf) - 1] != '\\')
		strcat(buf, "\\");
}
