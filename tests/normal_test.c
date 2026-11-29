#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALLOC_SIZE 1024

int main(void)
{
	unsigned long n = 0;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("normal_test pid=%d: alloc+free %d bytes every 10ms\n",
	       getpid(), ALLOC_SIZE);

	for (;;) {
		void *p = malloc(ALLOC_SIZE);

		if (!p) {
			perror("malloc");
			return 1;
		}
		memset(p, 0xa5, ALLOC_SIZE);
		free(p);
		n++;
		if (n % 100 == 0)
			printf("cycles=%lu\n", n);
		usleep(10000);
	}
	return 0;
}
