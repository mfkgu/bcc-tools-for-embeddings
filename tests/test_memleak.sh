#!/bin/sh
# Generate controlled userspace allocation workloads for memleak snapshots.
set -eu

WORK=${TMPDIR:-/tmp}/memleak-test-$$
mkdir -p "$WORK"
trap 'rm -rf "$WORK"' EXIT INT TERM

cat > "$WORK/load.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "normal";
	int rounds = argc > 2 ? atoi(argv[2]) : 100;
	int i;

	if (strcmp(mode, "normal") == 0) {
		for (i = 0; i < rounds; i++) {
			void *p = malloc(100 + (i % 50));

			memset(p, 0, 100 + (i % 50));
			free(p);
		}
	} else if (strcmp(mode, "leak") == 0) {
		for (i = 0; i < rounds; i++) {
			void *p = malloc(100);

			memset(p, 0, 100);
		}
	} else if (strcmp(mode, "realloc") == 0) {
		void *p = malloc(100);

		for (i = 0; i < rounds; i++)
			p = realloc(p, 100 + i);
		free(p);
	} else {
		fprintf(stderr, "unknown mode: %s\n", mode);
		return 2;
	}

	while (1)
		sleep(1);
	return 0;
}
EOF

${CC:-cc} -O0 -g "$WORK/load.c" -o "$WORK/load"
printf 'workload: %s\npid: %d\n' "$WORK/load" $$
"$WORK/load" "${1:-normal}" "${2:-100}" &
child=$!
printf 'workload pid: %d\n' "$child"
printf 'Observe it with: sudo ./memleak --pid %d --interval 1\n' "$child"
wait "$child"
