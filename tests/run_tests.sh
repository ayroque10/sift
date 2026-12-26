#!/usr/bin/env bash
# Compares sift against GNU grep in fixed-string mode (grep -F) on a set of
# fixtures, then checks behaviour that has no grep equivalent.
set -u
set -o pipefail

SIFT=${SIFT:-$(cd "$(dirname "$0")/.." && pwd)/build/sift}
[ -x "$SIFT" ] || { echo "sift binary not found, run 'make' first"; exit 2; }

T=$(mktemp -d)
O=$(mktemp -d)
trap 'rm -rf "$T" "$O"' EXIT
cd "$T" || exit 2

# ---------------------------------------------------------------- fixtures
printf 'Hello World\nhello again\nnothing here\nHELLO\nfoo.bar\nabc\nlast Hello' > a.txt
printf 'no match\nanother Hello line\n\nhello\n' > b.txt
: > empty.txt
mkdir -p sub/deeper .hidden
printf 'Hello from c\nbye\n' > sub/c.txt
printf 'deep hello\nHello deep\n' > sub/deeper/d.txt
printf 'Hello hidden\n' > .hidden/e.txt
printf 'bin\0ary Hello\n' > bin.dat
seq 1 200000 > big.txt

pass=0
fail=0
ok()  { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); echo "FAIL: $1"; }

S() { "$SIFT" --color=never "$@"; }
G() { grep -F --color=never "$@"; }

# same NAME 'sift command' 'grep command': stdout and exit status must match
same() {
    local name=$1 sc gc
    eval "$2" >"$O/s.out" 2>/dev/null; sc=$?
    eval "$3" >"$O/g.out" 2>/dev/null; gc=$?
    if cmp -s "$O/s.out" "$O/g.out" && [ "$sc" -eq "$gc" ]; then
        ok
    else
        bad "$name (exit sift=$sc grep=$gc)"
        diff "$O/s.out" "$O/g.out" | head -5
    fi
}

expect() { # NAME EXPECTED ACTUAL
    if [ "$2" == "$3" ]; then ok; else bad "$1: expected [$2] got [$3]"; fi
}

# ------------------------------------------------------- oracle comparisons
same "plain"                'S Hello a.txt'              'G Hello a.txt'
same "line numbers"         'S -n Hello a.txt'           'G -n Hello a.txt'
same "last line, no \\n"    'S -n last a.txt'            'G -n last a.txt'
same "count"                'S -c Hello a.txt'           'G -c Hello a.txt'
same "ignore case"          'S -i hello a.txt'           'G -i hello a.txt'
same "ignore case + -n"     'S -in HELLO a.txt'          'G -in HELLO a.txt'
same "invert"               'S -v hello a.txt'           'G -v hello a.txt'
same "invert + -n"          'S -vn Hello a.txt'          'G -vn Hello a.txt'
same "invert + -i + -c"     'S -vic hello a.txt'         'G -vic hello a.txt'
same "literal dot"          'S -n foo.bar a.txt'         'G -n foo.bar a.txt'
same "dot is not a regex"   'S a.c a.txt'                'G a.c a.txt'
same "no match"             'S zzz a.txt'                'G zzz a.txt'
same "two files"            'S Hello a.txt b.txt'        'G Hello a.txt b.txt'
same "two files -n"         'S -n Hello a.txt b.txt empty.txt' 'G -n Hello a.txt b.txt empty.txt'
same "two files -c"         'S -c Hello a.txt b.txt empty.txt' 'G -c Hello a.txt b.txt empty.txt'
same "-h"                   'S -h Hello a.txt b.txt'     'G -h Hello a.txt b.txt'
same "-H"                   'S -H Hello a.txt'           'G -H Hello a.txt'
same "-l"                   'S -l Hello a.txt b.txt empty.txt sub/c.txt' 'G -l Hello a.txt b.txt empty.txt sub/c.txt'
same "empty pattern"        'S "" a.txt'                 'G "" a.txt'
same "empty pattern -c"     'S -c "" a.txt'              'G -c "" a.txt'
same "empty pattern -v"     'S -v "" a.txt'              'G -v "" a.txt'
same "empty file"           'S Hello empty.txt'          'G Hello empty.txt'
same "empty file -c"        'S -c Hello empty.txt'       'G -c Hello empty.txt'
same "empty file, empty pat" 'S -c "" empty.txt'         'G -c "" empty.txt'
same "stdin"                'cat a.txt | S -n Hello'     'cat a.txt | G -n Hello'
same "stdin via -"          'cat a.txt | S -c Hello -'   'cat a.txt | G -c Hello -'
same "recursive"            'S -rn Hello sub | sort'     'G -rn Hello sub | sort'
same "recursive -c"         'S -rc Hello sub | sort'     'G -rc Hello sub | sort'
same "recursive -l"         'S -rl Hello sub | sort'     'G -rl Hello sub | sort'
same "recursive, one file"  'S -r Hello a.txt'           'G -r Hello a.txt'
same "recursive trailing /" 'S -rn deep sub/ | sort'     'G -rn deep sub/ | sort'

# symlinks met during recursion must be skipped (and must not loop)
ln -s .. sub/deeper/up
ln -s ../a.txt sub/link.txt
same "recursive + symlinks" 'S -rn Hello sub | sort'     'G -rn Hello sub | sort'

# bigger input exercises the incremental line counting
same "big -c"               'S -c 99999 big.txt'         'G -c 99999 big.txt'
same "big -n (rare)"        'S -n 123456 big.txt'        'G -n 123456 big.txt'
same "big -n (many)"        'S -n 1 big.txt | cksum'     'G -n 1 big.txt | cksum'
same "big -v -c"            'S -vc 1 big.txt'            'G -vc 1 big.txt'
same "big -vn"              'S -vn 1 big.txt | cksum'    'G -vn 1 big.txt | cksum'
same "big -i"               'S -ic 12 big.txt'           'G -ic 12 big.txt'

# ------------------------------------------------- behaviour without oracle
out=$("$SIFT" Hello bin.dat)
expect "binary message" "Binary file bin.dat matches" "$out"
"$SIFT" Hello bin.dat >/dev/null;  expect "binary match exit" 0 $?
"$SIFT" zzz bin.dat >/dev/null;    expect "binary no-match exit" 1 $?
out=$("$SIFT" -c Hello bin.dat);   expect "binary -c still counts" 1 "$out"

out=$("$SIFT" -rl Hello . | grep -c hidden || true)
expect "hidden dirs skipped by default" 0 "$out"
out=$("$SIFT" -rl --hidden Hello . | grep -c hidden)
expect "--hidden includes them" 1 "$out"
out=$("$SIFT" -rl Hello .hidden)
expect "hidden dir named explicitly" ".hidden/e.txt" "$out"
out=$("$SIFT" -rl Hello | grep -c '^\./' || true)
expect "no ./ prefix without a path" 0 "$out"

out=$("$SIFT" --color=always Hello a.txt | grep -c $'\033\\[1;31mHello')
expect "color highlights matches" 2 "$out"
out=$("$SIFT" Hello a.txt | grep -c $'\033' || true)
expect "no color when piped" 0 "$out"
out=$(echo "xx Hello yy Hello" | "$SIFT" --color=always Hello | grep -o $'\033\\[1;31mHello' | wc -l)
expect "several matches per line" 2 "$out"

"$SIFT" Hello nope.txt 2>/dev/null;  expect "missing file exits 2" 2 $?
out=$("$SIFT" -c Hello nope.txt a.txt 2>/dev/null); rc=$?
expect "keeps going after an error" "a.txt:2" "$out"
expect "...and still exits 2" 2 "$rc"
"$SIFT" Hello sub 2>/dev/null;       expect "directory without -r exits 2" 2 $?
"$SIFT" $'a\nb' a.txt 2>/dev/null;   expect "newline in pattern exits 2" 2 $?
"$SIFT" 2>/dev/null;                 expect "no arguments exits 2" 2 $?
"$SIFT" --bogus x 2>/dev/null;       expect "unknown option exits 2" 2 $?
"$SIFT" --help >/dev/null;           expect "--help exits 0" 0 $?
out=$("$SIFT" -V);                   expect "--version" "sift 0.1.0" "$out"

echo
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
