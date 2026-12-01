#ifndef ATARI_H
#define ATARI_H

#include <stdint.h>

void midi_open(void);
void midi_close(void);
void midi_flush(void);
int midi_send(void *ctx, const uint8_t *sx, int n);
int midi_recv(void *ctx, uint8_t *buf, int cap, long timeout);

int file_write_all(const char *path, const uint8_t *data, long n);
uint8_t *file_read_all(const char *path, long *n);
void file_free(uint8_t *p);
void cur_dir(char *buf);

#endif
