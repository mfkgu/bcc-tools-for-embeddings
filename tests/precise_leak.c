/*
 * 精确计数用例（异常/泄漏）：用于逐条核对 memleak 的 malloc/free 统计。
 *
 * 行为：启动后先延迟 20 秒等待 memleak 挂载 uprobe，然后每秒调用一次
 * malloc(1024)，共 20 次，且从不 free，最后保持进程存活以便观察。
 *
 * 期望统计（过滤到本进程后）：
 *   ALLOC=20  FREE=0  ALLOC_B=20480  LIVE_B=20480  LIVE_N=20
 *
 * 关键点：全程用 write() 而不是 printf，避免 stdio 首次调用时隐式 malloc
 * 污染计数；因此 20 次 malloc 之外没有额外的分配函数调用。
 *
 * 交叉编译：aarch64-linux-gnu-gcc -O0 -g precise_leak.c -o precise_leak
 * 建议用法：先启动 memleak --name precise_leak，再启动本程序。
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALLOC_SIZE	1024
#define TOTAL_ALLOCS	20
#define START_DELAY_SEC	20

/* 只依赖 write 系统调用输出，绝不触发 libc 的分配函数。 */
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
	static void *keep[TOTAL_ALLOCS];
	unsigned int i;

	puts_("precise_leak: waiting 20s for memleak to attach...\n");
	sleep(START_DELAY_SEC);

	puts_("precise_leak pid=");
	putuint((unsigned int)getpid());
	puts_(": 1 malloc(1024B)/sec x 20, never free\n");

	for (i = 0; i < TOTAL_ALLOCS; i++) {
		void *p = malloc(ALLOC_SIZE);

		if (!p) {
			puts_("malloc failed\n");
			return 1;
		}
		memset(p, 0x5a, ALLOC_SIZE);
		keep[i] = p;

		puts_("malloc #");
		putuint(i + 1);
		puts_("\n");
		sleep(1);
	}

	puts_("precise_leak: done, expect ALLOC=20 FREE=0 LIVE_B=20480 LIVE_N=20\n");
	for (;;)
		sleep(1);
	return 0;
}
