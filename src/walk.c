#define _GNU_SOURCE
#include "sift.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int dot_filter(const struct dirent *d)
{
    return strcmp(d->d_name, ".") != 0 && strcmp(d->d_name, "..") != 0;
}

static void walk_dir(const char *path, struct sift_opts *o)
{
    /* An empty path means "the current directory, without a ./ prefix". */
    const char *dir = path[0] ? path : ".";
    struct dirent **names;
    int n = scandir(dir, &names, dot_filter, alphasort);

    if (n < 0) {
        fprintf(stderr, "sift: %s: %s\n", dir, strerror(errno));
        o->had_error = true;
        return;
    }

    size_t plen = strlen(path);
    bool need_slash = plen > 0 && path[plen - 1] != '/';

    for (int i = 0; i < n; i++) {
        const char *name = names[i]->d_name;

        if (o->include_hidden || name[0] != '.') {
            size_t size = plen + 1 + strlen(name) + 1;
            char *child = malloc(size);

            if (!child) {
                fprintf(stderr, "sift: out of memory\n");
                o->had_error = true;
            } else {
                snprintf(child, size, "%s%s%s", path, need_slash ? "/" : "", name);
                sift_walk(child, o, false);
                free(child);
            }
        }
        free(names[i]);
    }
    free(names);
}

/*
 * Search one path. Paths named on the command line (top_level) are followed
 * even if they are symlinks; during recursion we use lstat() and only look
 * at regular files, which skips symlinks (no cycles), sockets, devices, etc.
 */
void sift_walk(const char *path, struct sift_opts *o, bool top_level)
{
    const char *real = path[0] ? path : ".";
    struct stat st;
    int rc = top_level ? stat(real, &st) : lstat(real, &st);

    if (rc < 0) {
        fprintf(stderr, "sift: %s: %s\n", real, strerror(errno));
        o->had_error = true;
        return;
    }

    if (S_ISDIR(st.st_mode)) {
        if (o->recursive) {
            walk_dir(path, o);
        } else {
            fprintf(stderr, "sift: %s: Is a directory\n", real);
            o->had_error = true;
        }
        return;
    }

    if (top_level || S_ISREG(st.st_mode))
        sift_search_file(real, o);
}
