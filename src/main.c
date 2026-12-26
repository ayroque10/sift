#define _GNU_SOURCE
#include "sift.h"

#include <ctype.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    OPT_HIDDEN = 256,
    OPT_COLOR,
    OPT_HELP,
};

static const struct option long_opts[] = {
    {"ignore-case",        no_argument,       0, 'i'},
    {"line-number",        no_argument,       0, 'n'},
    {"count",              no_argument,       0, 'c'},
    {"invert-match",       no_argument,       0, 'v'},
    {"recursive",          no_argument,       0, 'r'},
    {"files-with-matches", no_argument,       0, 'l'},
    {"with-filename",      no_argument,       0, 'H'},
    {"no-filename",        no_argument,       0, 'h'},
    {"hidden",             no_argument,       0, OPT_HIDDEN},
    {"color",              optional_argument, 0, OPT_COLOR},
    {"help",               no_argument,       0, OPT_HELP},
    {"version",            no_argument,       0, 'V'},
    {0, 0, 0, 0},
};

static void usage(FILE *to)
{
    fputs(
"Usage: sift [OPTIONS] PATTERN [PATH...]\n"
"Search for PATTERN (a fixed string) in files and print matching lines.\n"
"\n"
"  -i, --ignore-case         ignore ASCII case distinctions\n"
"  -v, --invert-match        select non-matching lines\n"
"  -n, --line-number         prefix each line with its line number\n"
"  -c, --count               print only a count of selected lines per file\n"
"  -l, --files-with-matches  print only the names of files with a match\n"
"  -r, -R, --recursive       search directories recursively\n"
"  -H, --with-filename       always print file names\n"
"  -h, --no-filename         never print file names\n"
"      --hidden              also search hidden files and directories\n"
"      --color[=WHEN]        highlight matches: auto (default), always, never\n"
"      --help                show this help\n"
"  -V, --version             show version\n"
"\n"
"With no PATH, sift reads standard input (or the current directory with -r).\n"
"Exit status: 0 if a line was selected, 1 if none, 2 on error.\n",
        to);
}

enum color_mode { COLOR_AUTO, COLOR_ALWAYS, COLOR_NEVER };

static bool stdout_wants_color(void)
{
    const char *term = getenv("TERM");

    return isatty(STDOUT_FILENO) && !getenv("NO_COLOR") &&
           term && strcmp(term, "dumb") != 0;
}

int main(int argc, char **argv)
{
    struct sift_opts o = {0};
    enum color_mode cm = COLOR_AUTO;
    int filename_mode = -1; /* -1 = decide automatically */
    int c;

    while ((c = getopt_long(argc, argv, "incvrRlHhV", long_opts, NULL)) != -1) {
        switch (c) {
        case 'i': o.icase = true; break;
        case 'n': o.line_numbers = true; break;
        case 'c': o.count_only = true; break;
        case 'v': o.invert = true; break;
        case 'r':
        case 'R': o.recursive = true; break;
        case 'l': o.list_files = true; break;
        case 'H': filename_mode = 1; break;
        case 'h': filename_mode = 0; break;
        case OPT_HIDDEN: o.include_hidden = true; break;
        case OPT_COLOR:
            if (!optarg || !strcmp(optarg, "always") || !strcmp(optarg, "yes"))
                cm = optarg ? COLOR_ALWAYS : COLOR_AUTO;
            else if (!strcmp(optarg, "never") || !strcmp(optarg, "no"))
                cm = COLOR_NEVER;
            else if (!strcmp(optarg, "auto"))
                cm = COLOR_AUTO;
            else {
                fprintf(stderr, "sift: invalid --color argument '%s'\n", optarg);
                return 2;
            }
            break;
        case OPT_HELP:
            usage(stdout);
            return 0;
        case 'V':
            puts("sift " SIFT_VERSION);
            return 0;
        default:
            usage(stderr);
            return 2;
        }
    }

    if (optind >= argc) {
        usage(stderr);
        return 2;
    }

    o.pattern = argv[optind++];
    o.pat_len = strlen(o.pattern);
    if (memchr(o.pattern, '\n', o.pat_len)) {
        fprintf(stderr, "sift: the pattern must not contain a newline\n");
        return 2;
    }
    if (o.icase) {
        o.pat_lc = malloc(o.pat_len + 1);
        if (!o.pat_lc) {
            fprintf(stderr, "sift: out of memory\n");
            return 2;
        }
        for (size_t i = 0; i <= o.pat_len; i++)
            o.pat_lc[i] = (char)tolower((unsigned char)o.pattern[i]);
    }

    int nfiles = argc - optind;

    if (filename_mode >= 0) {
        o.with_filename = filename_mode == 1;
    } else if (nfiles > 1) {
        o.with_filename = true;
    } else if (o.recursive) {
        /* a single directory gets file names; a single file does not */
        struct stat st;
        const char *p = nfiles ? argv[optind] : ".";
        o.with_filename = stat(p, &st) == 0 && S_ISDIR(st.st_mode);
    }

    o.color = cm == COLOR_ALWAYS || (cm == COLOR_AUTO && stdout_wants_color());

    static char outbuf[1 << 16];
    setvbuf(stdout, outbuf, _IOFBF, sizeof outbuf);

    if (nfiles == 0) {
        if (o.recursive)
            sift_walk("", &o, true);
        else
            sift_search_stdin(&o);
    } else {
        for (int i = optind; i < argc; i++) {
            if (strcmp(argv[i], "-") == 0)
                sift_search_stdin(&o);
            else
                sift_walk(argv[i], &o, true);
        }
    }

    if (fflush(stdout) != 0 || ferror(stdout)) {
        perror("sift: write error");
        o.had_error = true;
    }

    free(o.pat_lc);
    return o.had_error ? 2 : (o.any_match ? 0 : 1);
}
