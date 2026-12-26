#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg) {
    fprintf(stderr, "%s\n", msg);
    exit(1);
}

static unsigned long long parse_ull(const char *s) {
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 0);
    if (!s[0] || *end) die("bad numeric arg");
    return v;
}

int main(int argc, char **argv) {
    size_t cols = 16;
    unsigned long long limit = 0, skip = 0;
    int has_limit = 0;
    const char *path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            cols = (size_t)parse_ull(argv[++i]);
            if (!cols || cols > 256) die("cols must be 1..256");
        } else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            limit = parse_ull(argv[++i]);
            has_limit = 1;
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            skip = parse_ull(argv[++i]);
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "usage: %s [-c cols] [-s off] [-n len] [file]\n", argv[0]);
            return 1;
        } else {
            path = argv[i];
        }
    }

    FILE *fp = stdin;
    if (path && strcmp(path, "-") != 0) {
        fp = fopen(path, "rb");
        if (!fp) {
            perror(path);
            return 1;
        }
    }

    unsigned char *buf = malloc(cols);
    if (!buf) die("oom");

    if (skip) {
        if (fp == stdin || fseek(fp, (long)skip, SEEK_SET) != 0) {
            unsigned long long left = skip;
            while (left) {
                size_t want = left < cols ? (size_t)left : cols;
                size_t got = fread(buf, 1, want, fp);
                if (!got) break;
                left -= got;
            }
        }
    }

    unsigned long long off = skip, rem = limit;
    for (;;) {
        size_t want = cols;
        if (has_limit) {
            if (!rem) break;
            if (rem < want) want = (size_t)rem;
        }
        size_t n = fread(buf, 1, want, fp);
        if (!n) break;

        printf("%08llx: ", off);
        for (size_t i = 0; i < cols; i++) {
            if (i < n) printf("%02x", buf[i]);
            else fputs("  ", stdout);
            if (i & 1) putchar(' ');
        }
        putchar(' ');
        for (size_t i = 0; i < n; i++) {
            unsigned char c = buf[i];
            putchar((c >= 32 && c < 127) ? c : '.');
        }
        putchar('\n');

        off += n;
        if (has_limit) rem -= n;
    }

    free(buf);
    if (fp != stdin) fclose(fp);
    return 0;
}