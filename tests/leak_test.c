#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_ALLOCS 50000
#define ALLOC_SIZE 1024

static void *keep[MAX_ALLOCS];

int main(void)
{
	int i = 0;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("leak_test pid=%d: allocate %d bytes every 20ms, never free\n",
	       getpid(), ALLOC_SIZE);

	while (i < MAX_ALLOCS) {
		void *p = malloc(ALLOC_SIZE);

		if (!p) {
			fprintf(stderr, "malloc failed at %d\n", i);
			break;
		}
		memset(p, 0x5a, ALLOC_SIZE);
		keep[i++] = p;
		usleep(20000);
	}

	printf("allocated %d blocks (%d KB), holding forever\n", i,
	       i * ALLOC_SIZE / 1024);
	while (1)
		sleep(1);
	return 0;
}
