# sdec: simple decimal, fixed-point on int64.
#   make            libsdec.a (position independent: it can go into a .so too)
#   make test       all the tests, under ASan/UBSan; the random tests also
#                   with the plain C path (DEC_PLAIN_C), dec_str under TSan.
#                   Needs python3; with clang installed, also its checks of
#                   pointer arithmetic, which GCC does not have.
#   make bench      timings
#   make bench-mpdec  the same timings with mpdecimal (needs libmpdec)
#   make clean
CC      ?= cc
CFLAGS  ?= -O2
WARN    := -std=gnu11 -Wall -Wextra -Wno-unused-parameter
SAN     := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all

TESTS   := test/test_sdec test/test_ref test/test_ref_plain test/test_str test/test_str_tsan \
           test/test_sdec128 test/gen128 test/gen128_plain

# in trap mode clang needs none of its sanitizer libraries
CLANG   := $(shell command -v clang 2>/dev/null)
TRAP    := -O1 -g -fsanitize=undefined,pointer-overflow -fsanitize-trap=all
ifneq ($(CLANG),)
TESTS   += test/test_sdec_clang test/test_sdec128_clang
endif

# TSan cannot map its memory with the 32 bits of address randomization of newer
# kernels (vm.mmap_rnd_bits): run it without, where setarch may turn it off
NORAND  := $(shell setarch $$(uname -m) -R true 2>/dev/null && echo setarch $$(uname -m) -R)

.PHONY: all test pedantic bench bench-mpdec clean

all: libsdec.a

sdec.o: sdec.c sdec.h
	$(CC) $(WARN) $(CFLAGS) -fPIC -c sdec.c -o $@

libsdec.a: sdec.o
	ar rcs $@ $^

test: $(TESTS) pedantic
	./test/test_sdec
	./test/test_ref 3000000
	./test/test_ref_plain 1000000
	./test/test_str
	$(NORAND) ./test/test_str_tsan
	./test/test_sdec128
	./test/gen128 1000000 | python3 -I test/check128.py
	./test/gen128_plain 300000 | python3 -I test/check128.py
	python3 -I test/gen_pow10.py sdec.c
ifneq ($(CLANG),)
	./test/test_sdec_clang
	./test/test_sdec128_clang
endif

# the two files build in a project that is strict about warnings
pedantic:
	$(CC) -std=c11 -Wall -Wextra -Wpedantic -Werror -fsyntax-only sdec.c
	$(CC) -std=c11 -Wall -Wextra -Wpedantic -Werror -DDEC_PLAIN_C -fsyntax-only sdec.c
ifneq ($(shell command -v $(CXX) 2>/dev/null),)
	$(CXX) -x c++ -std=c++11 -Wall -Wextra -Wpedantic -Werror -fsyntax-only -include sdec.h /dev/null
endif

test/test_sdec: test/test_sdec.c sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -I. sdec.c test/test_sdec.c -o $@

test/test_ref: test/test_ref.c test/ref_dec.c test/ref_dec.h sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -I. -Itest sdec.c test/ref_dec.c test/test_ref.c -o $@

test/test_ref_plain: test/test_ref.c test/ref_dec.c test/ref_dec.h sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -DDEC_PLAIN_C -I. -Itest sdec.c test/ref_dec.c test/test_ref.c -o $@

test/test_sdec128: test/test_sdec128.c sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -I. sdec.c test/test_sdec128.c -o $@

test/test_sdec_clang: test/test_sdec.c sdec.c sdec.h
	$(CLANG) $(WARN) $(TRAP) -I. sdec.c test/test_sdec.c -o $@

test/test_sdec128_clang: test/test_sdec128.c sdec.c sdec.h
	$(CLANG) $(WARN) $(TRAP) -I. sdec.c test/test_sdec128.c -o $@

test/gen128: test/gen128.c sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -I. test/gen128.c -o $@

test/gen128_plain: test/gen128.c sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -DDEC_PLAIN_C -I. test/gen128.c -o $@

test/test_str: test/test_str.c sdec.c sdec.h
	$(CC) $(WARN) $(SAN) -I. sdec.c test/test_str.c -lpthread -o $@

test/test_str_tsan: test/test_str.c sdec.c sdec.h
	$(CC) $(WARN) -O1 -g -fsanitize=thread -I. sdec.c test/test_str.c -lpthread -o $@

bench: test/bench
	./test/bench

test/bench: test/bench.c sdec.c sdec.h
	$(CC) $(WARN) -O2 -I. sdec.c test/bench.c -o $@

bench-mpdec: test/bench_mpdec
	./test/bench_mpdec

test/bench_mpdec: test/bench_mpdec.c sdec.c sdec.h
	$(CC) $(WARN) -O2 -I. sdec.c test/bench_mpdec.c -lmpdec -lm -o $@

clean:
	rm -f sdec.o libsdec.a $(TESTS) test/bench test/bench_mpdec
