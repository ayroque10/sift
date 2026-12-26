CC      ?= cc
CFLAGS  ?= -O2
PREFIX  ?= /usr/local

override CFLAGS += -std=gnu11 -Wall -Wextra -Wpedantic

# make SAN=1 builds with AddressSanitizer + UBSan (run `make clean` when switching)
ifdef SAN
override CFLAGS  += -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
override LDFLAGS += -fsanitize=address,undefined
endif

SRC := $(wildcard src/*.c)
OBJ := $(SRC:src/%.c=build/%.o)
BIN := build/sift

.PHONY: all test clean install

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(OBJ) $(LDFLAGS) -o $@

build/%.o: src/%.c src/sift.h | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

test: $(BIN)
	SIFT=$(abspath $(BIN)) bash tests/run_tests.sh

install: $(BIN)
	install -D -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/sift

clean:
	rm -rf build
