# hijson needs no build system: copy hijson.h and hijson.c into your project.
# This Makefile only builds and runs the tests.

CC     ?= cc
# The tests use sprintf() on buffers they size themselves, which Apple's
# headers call deprecated: that one warning is turned off.
CFLAGS ?= -std=c99 -O1 -g -Wall -Wextra -pedantic -Wno-deprecated-declarations
SAN    ?= -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: test example bench compare conformance fuzz clean

# Unit tests; the same with an index on every object, and with nothing but
# plain C in the library (see hijson.c for both); the index and the scans
# of strings from the inside, with SIMD and without; and out-of-memory tests.
test: build/test build/test_indexed build/test_plain build/test_index build/test_index_plain build/test_oom build/locale
	LOCPATH=$(CURDIR)/build/locale ./build/test
	LOCPATH=$(CURDIR)/build/locale ./build/test_indexed
	LOCPATH=$(CURDIR)/build/locale ./build/test_plain
	./build/test_index
	./build/test_index_plain
	./build/test_oom

# A tour of the API, see example/example.c.
example: build/example

# Timings, see bench/bench.c. Built without the sanitizers.
#     make bench [FILES="a.json b.json"]
bench: build/bench
	./build/bench $(FILES)

# The same timings for hijson, jansson and yyjson side by side, see
# bench/compare.c. jansson has to be installed, and YYJSON is a directory
# that holds yyjson.c and yyjson.h:
#     make compare YYJSON=../yyjson/src [FILES="a.json b.json"]
YYJSON  ?= ../yyjson/src
JANSSON ?= $(shell pkg-config --cflags --libs jansson 2>/dev/null || echo -ljansson)
compare: build/compare
	./build/compare $(FILES)

# Standard conformance. Needs https://github.com/nst/JSONTestSuite:
#     make conformance SUITE=/path/to/JSONTestSuite/test_parsing
conformance: build/jcheck
	@test -n "$(SUITE)" || { echo "usage: make conformance SUITE=<dir>"; exit 2; }
	@./build/jcheck $(SUITE)/*.json > build/conformance.txt
	@if grep -E '^(n .*/y_|y .*/n_|[!?] )' build/conformance.txt; then exit 1; fi
	@echo "every y_ file accepted, every n_ file rejected, all output stable"

# Mutation fuzzing with the built-in driver. Objects get their index from
# 3 keys on, so that lookups with and without one are both fuzzed:
#     make fuzz CORPUS=/path/to/json/files [ITER=1000000] [SEED=1]
ITER ?= 1000000
SEED ?= 1
fuzz: build/fuzz
	@test -n "$(CORPUS)" || { echo "usage: make fuzz CORPUS=<dir>"; exit 2; }
	./build/fuzz $(ITER) $(SEED) $(CORPUS)/*

build/example: hijson.c hijson.h example/example.c
	@mkdir -p build
	$(CC) $(CFLAGS) -I. hijson.c example/example.c -o $@

build/bench: hijson.c hijson.h bench/bench.c
	@mkdir -p build
	$(CC) -std=c99 -O2 -DNDEBUG -Wall -Wextra -pedantic -I. hijson.c bench/bench.c -o $@

# Two locales for the tests of reals: one with a decimal comma, one whose
# decimal point is two bytes. Where localedef or its sources are missing,
# the tests that need them say so and are skipped.
build/locale:
	@mkdir -p build/locale
	-@localedef -i de_DE -f UTF-8 build/locale/de_DE.UTF-8 2>/dev/null
	-@localedef -i ps_AF -f UTF-8 build/locale/ps_AF.UTF-8 2>/dev/null

build/compare: hijson.c hijson.h bench/compare.h bench/compare.c bench/compare_hijson.c
	@mkdir -p build
	$(CC) -std=c99 -O2 -DNDEBUG -I. -I$(YYJSON) hijson.c bench/compare_hijson.c bench/compare.c \
	    $(YYJSON)/yyjson.c $(JANSSON) -lm -o $@

build/test: hijson.c hijson.h tests/test.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -I. hijson.c tests/test.c -o $@

build/test_indexed: hijson.c hijson.h tests/test.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -DJSON_INDEX_MIN=0 -I. hijson.c tests/test.c -o $@

build/test_plain: hijson.c hijson.h tests/test.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -DJSON_PLAIN_C -I. hijson.c tests/test.c -o $@

build/test_index: hijson.c hijson.h tests/test_index.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -I. tests/test_index.c -o $@

build/test_index_plain: hijson.c hijson.h tests/test_index.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -DJSON_PLAIN_C -I. tests/test_index.c -o $@

build/test_oom: hijson.c hijson.h tests/test_oom.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -I. tests/test_oom.c -o $@

build/jcheck: hijson.c hijson.h tests/jcheck.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -I. hijson.c tests/jcheck.c -o $@

build/fuzz: hijson.c hijson.h tests/fuzz.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -DFUZZ_STANDALONE -DJSON_INDEX_MIN=2 -I. hijson.c tests/fuzz.c -o $@

clean:
	rm -rf build
