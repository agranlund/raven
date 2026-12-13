/*
 * xtos - standalone TOS program runner
 * usage: xtos [-e NAME=VALUE]... program.ttp [args...]
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"

uint8_t binary[1];      /* unused, crosstos needs it */

#define TPA_SIZE    0           /* largest block */

static uint8_t *load(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long n;

    if (!f) {
        perror(path);
        exit(127);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
	fseek(f, 0, SEEK_SET);

	buf = malloc(n);
    if (!buf || fread(buf, 1, n, f) != (size_t)n) {
        fprintf(stderr, "xtos: failed reading %s\n", path);
        exit(127);
    }
    fclose(f);
    return buf;
}

int main(int argc, char **argv, char **envp)
{
    const char *env[64];
    int nenv = 0, i;
    char cmd[1024] = "";
    uint32_t sys_pd, a;
    uint8_t *prg;

    for (i = 1; i < argc && !strcmp(argv[i], "-e") && i + 1 < argc; i += 2) {
        if (nenv < 64) {
            env[nenv++] = argv[i + 1];
		}
	}

    if (i >= argc) {
        fprintf(stderr, "usage: xtos [-e NAME=VALUE]... program [args...]\n");
        return 127;
    }

    prg = load(argv[i++]);
    for (; i < argc; i++) {
        if (strlen(cmd) + strlen(argv[i]) + 2 > sizeof(cmd)) {
            fprintf(stderr, "xtos: cmdline too long\n");
            return 127;
        }
        if (*cmd) {
            strcat(cmd, " ");
		}
        strcat(cmd, argv[i]);
    }
    sys_pd = cpu_init(argc, argv, envp);

    /* environment */
    a = cpu_read_long(sys_pd + 44);
    for (i = 0; i < nenv; i++) {
        const char *s = env[i];
        do cpu_write_byte(a++, *s); while (*s++);
    }
    if (nenv) {
        cpu_write_byte(a, 0);
	}

    if (!cpu_load(prg, TPA_SIZE, cmd, sys_pd)) {
        fprintf(stderr, "xtos: not a valid TOS program\n");
        return 127;
    }

    for (;;) {
        cpu_run(8000000);
	}
}
