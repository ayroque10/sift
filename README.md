# sift

A small, fast, grep-like fixed-string file searcher in C.

    make            # build to build/sift
    make test       # 58 checks, most compared against GNU grep -F
    make SAN=1 test # same, under AddressSanitizer + UBSan (run `make clean` first)

    sift [OPTIONS] PATTERN [PATH...]
      -i  ignore ASCII case      -v  invert match        -n  line numbers
      -c  count per file         -l  list matching files -r  recurse
      -H/-h  force/suppress file names
      --hidden        include dotfiles/dot-directories (skipped by default)
      --color[=WHEN]  auto (default) | always | never

Exit status: 0 = a line was selected, 1 = none, 2 = error.

## Not done yet

- Thread pool: scan files in parallel (pthreads) and keep output ordered
- Honour .gitignore
- Regex (POSIX regcomp first, or your own Thompson NFA)
- Faster -i (SIMD or Horspool on a case-folded table)
