#ifndef SIFT_H
#define SIFT_H

#include <stdbool.h>
#include <stddef.h>

#define SIFT_VERSION "0.1.0"

struct sift_opts {
    /* what to look for */
    const char *pattern;
    size_t pat_len;
    char *pat_lc;        /* lower-cased copy of pattern, used by -i */

    /* behaviour flags */
    bool icase;
    bool invert;
    bool count_only;
    bool list_files;
    bool line_numbers;
    bool recursive;
    bool include_hidden;
    bool with_filename;
    bool color;

    /* results, updated while running */
    bool any_match;
    bool had_error;
};

/* search.c */
const char *sift_find(const char *hay, size_t hlen, const struct sift_opts *o);
void sift_search_file(const char *path, struct sift_opts *o);
void sift_search_stdin(struct sift_opts *o);

/* walk.c */
void sift_walk(const char *path, struct sift_opts *o, bool top_level);

/* output.c */
void out_line(const struct sift_opts *o, const char *path, unsigned long lineno,
              const char *line, size_t len);
void out_count(const struct sift_opts *o, const char *path, long n);
void out_path(const struct sift_opts *o, const char *path);
void out_binary(const struct sift_opts *o, const char *path);

#endif /* SIFT_H */
