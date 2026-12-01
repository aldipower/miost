#ifndef SIM_H
#define SIM_H

#include <stdint.h>

#define SIM_SERIAL 0x0DE30001UL

typedef struct Sim Sim;

Sim *sim_new(void);
void sim_free(Sim *s);
int sim_send(void *ctx, const uint8_t *sx, int n);
int sim_recv(void *ctx, uint8_t *buf, int cap, long timeout_ms);
int sim_is_deaf(const Sim *s);

#endif
