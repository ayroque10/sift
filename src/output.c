#include "sift.h"

#include <stdio.h>

/* SGR sequences, same palette GNU grep uses by default */
#define SGR_PATH   "\033[35m"
#define SGR_LINENO "\033[32m"
#define SGR_SEP    "\033[36m"
#define SGR_MATCH  "\033[1;31m"
#define SGR_RESET  "\033[0m"

static void paint(const struct sift_opts *o, const char *sgr, const char *s)
{
    if (o->color)
        fputs(sgr, stdout);
    fputs(s, stdout);
    if (o->color)
        fputs(SGR_RESET, stdout);
}

void out_line(const struct sift_opts *o, const char *path, unsigned long lineno,
              const char *line, size_t len)
{
    if (o->with_filename) {
        paint(o, SGR_PATH, path);
        paint(o, SGR_SEP, ":");
    }
    if (o->line_numbers) {
        char num[32];
        snprintf(num, sizeof num, "%lu", lineno);
        paint(o, SGR_LINENO, num);
        paint(o, SGR_SEP, ":");
    }

    if (o->color && !o->invert && o->pat_len > 0) {
        const char *p = line, *end = line + len;

        while (p < end) {
            const char *m = sift_find(p, (size_t)(end - p), o);
            if (!m)
                break;
            fwrite(p, 1, (size_t)(m - p), stdout);
            fputs(SGR_MATCH, stdout);
            fwrite(m, 1, o->pat_len, stdout);
            fputs(SGR_RESET, stdout);
            p = m + o->pat_len;
        }
        fwrite(p, 1, (size_t)(end - p), stdout);
    } else {
        fwrite(line, 1, len, stdout);
    }
    putchar('\n');
}

void out_count(const struct sift_opts *o, const char *path, long n)
{
    if (o->with_filename) {
        paint(o, SGR_PATH, path);
        paint(o, SGR_SEP, ":");
    }
    printf("%ld\n", n);
}

void out_path(const struct sift_opts *o, const char *path)
{
    paint(o, SGR_PATH, path);
    putchar('\n');
}

void out_binary(const struct sift_opts *o, const char *path)
{
    (void)o;
    printf("Binary file %s matches\n", path);
}
