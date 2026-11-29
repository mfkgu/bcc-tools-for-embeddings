/*
 * 精确计数用例（正常）：用于逐条核对 memleak 的 malloc/free 统计。
 *
 * 行为：启动后先延迟 20 秒等待 memleak 挂载 uprobe，然后每秒调用一次
 * malloc(1024)+free，共 20 轮，最后保持进程存活以便观察。
 *
 * 期望统计（过滤到本进程后）：
 *   ALLOC=20  FREE=20  ALLOC_B=20480  FREE_B=20480  LIVE_B=0  LIVE_N=0
 *
 * 关键点：全程用 write() 而不是 printf，避免 stdio 首次调用时隐式 malloc
 * 污染计数；因此 20 次 malloc 之外没有额外的分配函数调用。
 *
 * 交叉编译：aarch64-linux-gnu-gcc -O0 -g precise_normal.c -o precise_normal
 * 建议用法：先启动 memleak --name precise_normal，再启动本程序。
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALLOC_SIZE	1024
#define TOTAL_ALLOCS	20
#define START_DELAY_SEC	20

static void write_all(const char *s, unsigned int n)
{
	while (n) {
		ssize_t w = write(STDOUT_FILENO, s, n);

		if (w <= 0)
			return;
		s += w;
		n -= (unsigned int)w;
	}
}

static void puts_(const char *s)
{
	unsigned int n = 0;

	while (s[n])
		n++;
	write_all(s, n);
}

static void putuint(unsigned int v)
{
	char buf[16];
	int i = 0;

	if (v == 0) {
		write_all("0", 1);
		return;
	}
	while (v && i < (int)sizeof(buf)) {
		buf[i++] = (char)('0' + (v % 10));
		v /= 10;
	}
	while (i > 0)
		write_all(&buf[--i], 1);
}

int main(void)
{
	unsigned int i;

	puts_("precise_normal: waiting 20s for memleak to attach...\n");
	sleep(START_DELAY_SEC);

	puts_("precise_normal pid=");
	putuint((unsigned int)getpid());
	puts_(": 1 malloc(1024B)+free/sec x 20\n");

	for (i = 0; i < TOTAL_ALLOCS; i++) {
		void *p = malloc(ALLOC_SIZE);

		if (!p) {
			puts_("malloc failed\n");
			return 1;
		}
		memset(p, 0xa5, ALLOC_SIZE);
		free(p);

		puts_("cycle #");
		putuint(i + 1);
		puts_("\n");
		sleep(1);
	}

	puts_("precise_normal: done, expect ALLOC=20 FREE=20 LIVE_B=0 LIVE_N=0\n");
	for (;;)
		sleep(1);
	return 0;
}
