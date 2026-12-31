#include <stdio.h>
#include <stdlib.h>

/* rts the Supexec'd sfp004 probe so the flag stays 0 (same as fpupatch) */
static const char *sfp_find =
	"41fa 0028 7008 2240 2011 2288 4279 ???????? 41d7 ???? 0003 fa42 33fc 8000 ????????"
	"33fc ffff ???????? 4fd0 2280 4e75  2f0a 487a ffcc 3f3c 0026 4e4e";
static const char *sfp_replace =
	"41fa 0028 7008 2240 2011 2288 4279 ???????? 41d7 ???? 0003 fa42 33fc 8000 ????????"
	"33fc ffff ???????? 4fd0 2280 4e75  4e75 487a ffcc 3f3c 0026 4e4e";

static int hexval(char c) {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	return c - 'A' + 10;
}

static int parse(const char *s, int *out)
{
	int n = 0;
	while (*s) {
		if (*s == ' ') {
			s++;
			continue;
		}
		if (*s == '?') {
			out[n] = -1;
		}
		else {
			out[n] = (hexval(s[0]) << 4) | hexval(s[1]);
		}
		n++;
		s += 2;
	}
	return n;
}

static int match(const unsigned char *p, const int *pat, int n)
{
	int i;
	for (i = 0; i < n; i++) {
		if (pat[i] >= 0 && p[i] != pat[i]) {
			return 0;
		}
	}
	return 1;
}

static int patchfile(const char *name) {
	int find[128];
	int repl[128];
	unsigned long patched = 0;
	unsigned char *buf;
	long size, i;
	int n, j;
	FILE *f;

	n = parse(sfp_find, find);
	parse(sfp_replace, repl);

	f = fopen(name, "rb");
	if (f == NULL) {
		fprintf(stderr, "patchsfp: failed opening %s\n", name);
		return 1;
	}
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc(size);
	if ((buf == NULL) || ((long)fread(buf, 1, size, f) != size)) {
		fprintf(stderr, "patchsfp: failed reading %s\n", name);
		fclose(f);
		free(buf);
		return 1;
	}
	fclose(f);

	for (i = 0; i + n <= size; i++) {
		if (match(buf + i, find, n)) {
			for (j = 0; j < n; j++) {
				if (repl[j] >= 0) {
					buf[i + j] = (unsigned char)repl[j];
				}
			}
			patched = (unsigned long)i;
		}
	}

	if (patched) {
		f = fopen(name, "wb");
		if ((f == NULL) || ((long)fwrite(buf, 1, size, f) != size)) {
			fprintf(stderr, "patchsfp: failed writing %s\n", name);
			if (f) {
				fclose(f);
			}
			free(buf);
			return 1;
		}
		fclose(f);
		printf("patchsfp: patched %s at %08lx\n", name, patched);
	}

	free(buf);
	return 0;
}

int main(int argc, char **argv)
{
	int rc = 0;
	int i;
	if (argc < 2) {
		fprintf(stderr, "usage: patchsfp file [file...]\n");
		return 1;
	}
	for (i = 1; i < argc; i++) {
		rc |= patchfile(argv[i]);
	}
	return rc;
}
