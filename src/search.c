#define _GNU_SOURCE
#include "sift.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/*
 * Find the first occurrence of the pattern in [hay, hay+hlen).
 * Case-sensitive search uses glibc's memmem (two-way algorithm, very fast);
 * -i uses a simple ASCII case-folding scan that filters on the first byte.
 */
const char *sift_find(const char *hay, size_t hlen, const struct sift_opts *o)
{
    size_t n = o->pat_len;

    if (n == 0)
        return hay;
    if (hlen < n)
        return NULL;
    if (!o->icase)
        return memmem(hay, hlen, o->pattern, n);

    const unsigned char first = (unsigned char)o->pat_lc[0];
    const char *last = hay + (hlen - n); /* last valid start position */

    for (const char *p = hay; p <= last; p++) {
        if ((unsigned char)tolower((unsigned char)*p) != first)
            continue;
        size_t i = 1;
        while (i < n && (unsigned char)tolower((unsigned char)p[i]) ==
                            (unsigned char)o->pat_lc[i])
            i++;
        if (i == n)
            return p;
    }
    return NULL;
}

static unsigned long count_newlines(const char *from, const char *to)
{
    unsigned long n = 0;

    while (from < to) {
        const char *nl = memchr(from, '\n', (size_t)(to - from));
        if (!nl)
            break;
        n++;
        from = nl + 1;
    }
    return n;
}

static bool looks_binary(const char *buf, size_t len)
{
    size_t n = len < 8192 ? len : 8192;
    return memchr(buf, '\0', n) != NULL;
}

/*
 * Scan a buffer and return the number of selected lines.
 *   emit       - print each selected line
 *   stop_first - return as soon as one line is selected
 *
 * Normal mode jumps from match to match across the whole buffer (so most
 * of the work happens inside memmem), then widens each hit to its line.
 * Invert mode has to look at every line.
 */
static long scan(const char *buf, size_t len, const char *path,
                 const struct sift_opts *o, bool emit, bool stop_first)
{
    const char *end = buf + len;
    long count = 0;
    unsigned long lineno = 1;
    const char *counted = buf; /* newlines before this point are in lineno */

    if (!o->invert) {
        const char *pos = buf;

        while (pos < end) {
            const char *m = sift_find(pos, (size_t)(end - pos), o);
            if (!m)
                break;

            const char *ls = memrchr(buf, '\n', (size_t)(m - buf));
            ls = ls ? ls + 1 : buf;
            const char *nl = memchr(m, '\n', (size_t)(end - m));
            const char *le = nl ? nl : end;

            count++;
            if (emit) {
                if (o->line_numbers) {
                    lineno += count_newlines(counted, ls);
                    counted = ls;
                }
                out_line(o, path, lineno, ls, (size_t)(le - ls));
            }
            if (stop_first)
                break;
            pos = nl ? nl + 1 : end;
        }
        return count;
    }

    const char *p = buf;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *le = nl ? nl : end;

        if (!sift_find(p, (size_t)(le - p), o)) {
            count++;
            if (emit)
                out_line(o, path, lineno, p, (size_t)(le - p));
            if (stop_first)
                break;
        }
        lineno++;
        p = nl ? nl + 1 : end;
    }
    return count;
}

static void search_buffer(const char *buf, size_t len, const char *path,
                          struct sift_opts *o)
{
    long n;

    if (o->list_files) {
        n = scan(buf, len, path, o, false, true);
        if (n > 0)
            out_path(o, path);
    } else if (o->count_only) {
        n = scan(buf, len, path, o, false, false);
        out_count(o, path, n);
    } else if (looks_binary(buf, len)) {
        n = scan(buf, len, path, o, false, true);
        if (n > 0)
            out_binary(o, path);
    } else {
        n = scan(buf, len, path, o, true, false);
    }

    if (n > 0)
        o->any_match = true;
}

static void warn_errno(const char *path, struct sift_opts *o)
{
    fprintf(stderr, "sift: %s: %s\n", path, strerror(errno));
    o->had_error = true;
}

static char *read_all(int fd, size_t *out_len)
{
    size_t cap = 1 << 16, len = 0;
    char *buf = malloc(cap);

    if (!buf)
        return NULL;
    for (;;) {
        if (len == cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
        ssize_t r = read(fd, buf + len, cap - len);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            free(buf);
            return NULL;
        }
        if (r == 0)
            break;
        len += (size_t)r;
    }
    *out_len = len;
    return buf;
}

static void search_fd(int fd, const char *path, struct sift_opts *o)
{
    struct stat st;

    if (fstat(fd, &st) < 0) {
        warn_errno(path, o);
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        fprintf(stderr, "sift: %s: Is a directory\n", path);
        o->had_error = true;
        return;
    }

    /*
     * Regular files are memory-mapped: no copying, and the kernel does the
     * read-ahead. (Caveat: if another process truncates the file while we
     * scan it, we can get SIGBUS. Size-0 "regular" files such as those in
     * /proc fall through to read() because their st_size lies.)
     */
    if (S_ISREG(st.st_mode) && st.st_size > 0) {
        size_t size = (size_t)st.st_size;
        void *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            madvise(map, size, MADV_SEQUENTIAL);
            search_buffer(map, size, path, o);
            munmap(map, size);
            return;
        }
    }

    size_t len = 0;
    char *buf = read_all(fd, &len);
    if (!buf) {
        warn_errno(path, o);
        return;
    }
    search_buffer(buf, len, path, o);
    free(buf);
}

void sift_search_file(const char *path, struct sift_opts *o)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);

    if (fd < 0) {
        warn_errno(path, o);
        return;
    }
    search_fd(fd, path, o);
    close(fd);
}

void sift_search_stdin(struct sift_opts *o)
{
    search_fd(STDIN_FILENO, "(standard input)", o);
}
