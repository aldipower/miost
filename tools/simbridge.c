#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../src/proto.h"
#include "../src/mio.h"
#include "../src/sim.h"

long plat_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long)(ts.tv_sec * 1000L + ts.tv_nsec / 1000000L);
}

uint32_t plat_rand(void)
{
	return (uint32_t)rand();
}

int main(int argc, char **argv)
{
	FILE *out, *in;
	Sim *s;
	uint8_t acc[SX_MAX], buf[SX_MAX];
	int acclen = 0, insx = 0, c, n, verbose = argc > 3;
	long rx = 0, tx = 0;

	if (argc < 3) {
		fprintf(stderr, "usage: simbridge TOATARI FROMATARI [-v]\n"
			"then: hatari ... --midi-in TOATARI --midi-out FROMATARI\n");
		return 2;
	}
	out = fopen(argv[1], "ab");
	in = fopen(argv[2], "rb");
	s = sim_new();
	if (!out || !in || !s) {
		perror("simbridge");
		return 1;
	}
	for (;;) {
		c = fgetc(in);
		if (c == EOF) {
			clearerr(in);
			usleep(2000);
			continue;
		}
		rx++;
		if (c >= 0xF8)
			continue;
		if (c == 0xF0) {
			insx = 1;
			acclen = 0;
		}
		if (!insx)
			continue;
		if (acclen < SX_MAX)
			acc[acclen++] = (uint8_t)c;
		if (c != 0xF7)
			continue;
		insx = 0;
		if (verbose)
			fprintf(stderr, "<- %d bytes class %02X\n", acclen, acclen > 22 ? acc[22] : 0);
		sim_send(s, acc, acclen);
		while ((n = sim_recv(s, buf, sizeof(buf), 0)) > 0) {
			fwrite(buf, 1, (size_t)n, out);
			fflush(out);
			tx += n;
			if (verbose)
				fprintf(stderr, "-> %d bytes class %02X (rx %ld tx %ld)\n", n,
					n > 22 ? buf[22] : 0, rx, tx);
		}
	}
}
