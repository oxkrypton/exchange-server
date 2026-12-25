# sdec

sdec is a **s**imple **dec**imal: fixed-point on int64, in C. Two files (`sdec.h`, `sdec.c`), libc only. Made for exchanges and ledgers: exact amounts and prices, controlled rounding, a few nanoseconds per operation. For the values that do not fit in int64, such as on-chain amounts with 18 decimals, `dec128_t` does the same on int128.

```c
dec_t price, amount, quote;
if (dec_from_str(&price, "50000.12", 2, DEC_ROUND_DOWN) < 0 ||
    dec_from_str(&amount, "1.234567", 6, DEC_ROUND_DOWN) < 0 ||
    dec_mul(&quote, price, amount, 8, DEC_ROUND_DOWN) < 0)
    return -1;                                         /* a bad string, or too large */
printf("quote %s\n", dec_str(quote, false));           /* 61728.49814804 */
```

## Design

- **Value = `coef / 10^scale`**, `scale` in 0..18.
- **Plain value type.** `dec_t` is two int64, 16 bytes, no pointers, no malloc. Copy it, embed it, store or send it as is (host byte order).
- **Why `scale` is int64: alignment.** `coef` makes the struct 8-byte aligned, so a 32-bit `scale` would still take 16 bytes, 4 of them padding with undefined content. With int64 every byte is defined, so raw bytes can be stored, sent and hashed. Equal values can still have different bytes: 1.5 is `{15, 1}` and 1.50 is `{150, 2}`. Compare with `dec_cmp`, and `dec_normalize` first where the bytes matter, as in a hash key.
- **add/sub are exact**; the result scale is the larger of the two, and the result has to fit at that scale. So 100 + 0.000000000000000000 (scale 18) is `DEC_EOVERFLOW`, even though it adds 0: 100 does not fit in int64 with 18 decimals. Keep the amounts of one asset at one scale.
- **mul/div/rescale** take the result scale and a rounding mode from the caller. Intermediates are 128-bit, so they never overflow.
- **Errors:** functions return 0 (or a length) on success and a negative `DEC_E*` code on failure; `dec_from_str` returns 1 when it had to round. The output is left untouched on failure, so an ignored error is silent: a deposit that overflows leaves the balance as it was. Check the result.
- **Strings keep the scale:** `{150, 2}` writes as `"1.50"`, and `dec_from_str_auto` reads that back as `{150, 2}`; `dec_from_str` reads to the scale the caller gives.
- **Thread safe:** no global state.

Requires GCC or Clang, and a target with `__int128`: the 64-bit ones (x86_64, aarch64, ...) and wasm32, but not i386, armv7 or riscv32. `dec_t` needs it too, for the products and quotients of `dec_mul` and `dec_div`; elsewhere `sdec.h` stops the build with one clear error. Usable from C++. On x86_64 the 128/64 division is one `divq`; elsewhere, or with `-DDEC_PLAIN_C`, plain C with the same results.

## Range

| scale | max ≈ | typical use |
|---|---|---|
| 0 | 9.22 × 10^18 | counts |
| 2 | 9.22 × 10^16 | fiat |
| 8 | 9.22 × 10^10 | crypto amounts, prices |
| 18 | 9.22 | rates |

Results out of range return `DEC_EOVERFLOW`. Check the limit when you choose each asset's scale. Past it, use `dec128_t`.

## dec128_t: past int64

The same on `__int128`, scale 0..38, for the few places that need it; the rest stays on `dec_t`.

| scale | max ≈ | typical use |
|---|---|---|
| 0 | 1.70 × 10^38 | |
| 8 | 1.70 × 10^30 | |
| 18 | 1.70 × 10^20 | on-chain amounts (ETH and most ERC-20 tokens have 18 decimals) |
| 38 | 1.70 | |

- **24 bytes**: `{__int128 coef; int64_t scale;}`, 8-byte aligned, not the 16 of a plain `__int128`. So there is no padding and every byte is defined, as with `dec_t`, and it can live in memory from any allocator that aligns to 8.
- **The same functions**, `dec128_` in place of `dec_`, with the same error codes, rounding modes and rules: `dec128_add`, `dec128_mul`, `dec128_from_str`, `dec128_str` and so on. `DEC128_INIT(coef, scale)`, `DEC128_STR_SIZE` (48).
- **Conversions:** `dec128_from_dec(a)` is exact; `dec128_to_dec(&r, a)` fails with `DEC_EINVAL` for a scale past 18 and `DEC_EOVERFLOW` for a coef past int64 (rescale first).
- **Speed:** with values that fit in int64, `mul`, `div` and `rescale` take the 64-bit paths of `dec_t`, and functions take up to 2.3 times as long as those of `dec_t` (mostly about 1.5); larger values take 128- and 256-bit arithmetic, still 2 to 13 times faster than mpdecimal (see Performance). On hot paths, keep `dec_t`.

```c
dec128_t amount, price, quote;
if (dec128_from_str(&amount, "1234567.123456789012345678", 18, DEC_ROUND_DOWN) < 0 ||   /* past int64 */
    dec128_from_str(&price, "3456.78901234", 8, DEC_ROUND_DOWN) < 0 ||
    dec128_mul(&quote, amount, price, 8, DEC_ROUND_DOWN) < 0)                           /* 4267638067.36162853 */
    return -1;
```

## API

```c
dec_t fee = DEC_INIT(2, 3);                         /* 0.002, static init */
int dec_make(dec_t *r, int64_t coef, int scale);
int dec_valid(dec_t a);                             /* scale in 0..18? */

int dec_add(dec_t *r, dec_t a, dec_t b);            /* exact */
int dec_sub(dec_t *r, dec_t a, dec_t b);            /* exact */
int dec_mul(dec_t *r, dec_t a, dec_t b, int scale, int round);
int dec_div(dec_t *r, dec_t a, dec_t b, int scale, int round);
int dec_rescale(dec_t *r, dec_t a, int scale, int round);

int dec_cmp(dec_t a, dec_t b);                      /* by value: 1.5 == 1.50 */
int dec_sign(dec_t a);
int dec_is_zero(dec_t a);
dec_t dec_normalize(dec_t a);                       /* 1.500 -> 1.5 */

int dec_from_str(dec_t *r, const char *s, int scale, int round);
int dec_from_strn(dec_t *r, const char *s, size_t len, int scale, int round);
int dec_from_str_auto(dec_t *r, const char *s);    /* scale as written, exact */
int dec_from_strn_auto(dec_t *r, const char *s, size_t len);
int dec_to_str(char *buf, size_t size, dec_t a, bool trim); /* DEC_STR_SIZE (24) fits any value */
const char *dec_str(dec_t a, bool trim);            /* for logs, see below */
const char *dec_strerror(int err);
```

`dec_add`, `dec_sub` and `dec_cmp` are inline when both scales are equal.

**Validation.** Check a `dec_t` read from a file, the network or shared memory with `dec_valid()`. `dec_mul`, `dec_div`, `dec_rescale` and `dec_to_str` return `DEC_EINVAL` on a bad scale; the same-scale inline `dec_add`/`dec_sub`/`dec_cmp` and `dec_normalize` do not check it (their result is then meaningless, but memory safe).

**Strings.** Format `[+-]digits[.digits][e[+-]digits]`, no spaces; `.5`, `5.` and `1E+05` are accepted. The exponent is there for input from other systems, such as `"1e-7"` from JavaScript or `"1E-7"` from Python's `Decimal`: the value is still kept in fixed point, and written without it. Too large for int64: `DEC_EOVERFLOW`. A string without an exponent is read in one pass, so a number too large is `DEC_EOVERFLOW` even if a bad character follows it; one with an exponent is checked whole first, so there a bad string is `DEC_EINVAL`. Strings of any length are read right, exponents of any size included.
The result has the scale given: missing decimals are zeros, extra ones are rounded off with `round`, usually `DEC_ROUND_DOWN`. With scale 2, `"1.5"` → `1.50`, and `"1.239"` → `1.23` (DOWN) or `1.24` (HALF_UP). It returns 1 when a nonzero decimal was rounded off (`"1.239"`, not `"1.2300"`), so input with more decimals than allowed can be rejected with `rc == 1`.
`dec_from_str_auto` is for strings whose scale is not known in advance (config, generic logs): the scale is the number of decimals written (`"1.50"` → `{150, 2}`), less the exponent if there is one (`"1.50e1"` → `{150, 1}`, `"1e-7"` → `{1, 7}`), and it never rounds. Trailing zeros are dropped only as far as needed to fit. A nonzero decimal past the 18th is `DEC_EPRECISION`.
`dec_to_str` and `dec_str` write exactly `scale` decimals when `trim` is false (`"1.5000"`), so `dec_from_str` with that scale, or `dec_from_str_auto`, reads it back unchanged; with `trim` true they drop trailing zeros and a bare dot (`"1.5000"` → `"1.5"`, `"2.00"` → `"2"`).

**`dec_str`** returns a thread-local buffer from a ring of `DEC_STR_RING` (8), so up to 8 calls can be arguments of one `printf`. Copy the string if it must last longer. A bad scale gives `"(invalid)"`.

## Rounding

| mode | meaning | 0.125 → 2 | -0.125 → 2 | 0.135 → 2 |
|---|---|---|---|---|
| `DEC_ROUND_DOWN` | toward zero | 0.12 | -0.12 | 0.13 |
| `DEC_ROUND_UP` | away from zero | 0.13 | -0.13 | 0.14 |
| `DEC_ROUND_HALF_UP` | nearest, ties away from zero | 0.13 | -0.13 | 0.14 |
| `DEC_ROUND_HALF_EVEN` | nearest, ties to even | 0.12 | -0.12 | 0.14 |

Typical exchange use: freeze funds for an order rounding `UP`, so the frozen amount always covers it; compute trade value and fees rounding `DOWN`, and settle both sides on the same truncated value.

## Errors

| code | value | meaning |
|---|---|---|
| `DEC_OK` | 0 | success |
| `DEC_EOVERFLOW` | -1 | result does not fit in int64 (int128 for `dec128_t`) |
| `DEC_EDIVZERO` | -2 | division by zero |
| `DEC_EINVAL` | -3 | bad scale, rounding mode or string |
| `DEC_EPRECISION` | -4 | `from_str_auto`: nonzero decimals past the 18th (38th for `dec128_t`) |
| `DEC_ESIZE` | -5 | buffer too small |

## Build and test

```
make            # libsdec.a; or copy sdec.h and sdec.c into your project
make test       # everything under ASan/UBSan, dec_str also under TSan; needs python3, uses clang too if installed
make bench
```

- `test/test_sdec.c`: every function, rounding mode and error, with hand-computed results; edge cases such as `NULL` with length 0, rounding up past 2^64 - 1, and strings of millions of digits with huge exponents.
- `test/test_ref.c`: random inputs checked against `test/ref_dec.c`, the plain implementation before optimization: results, error codes, untouched outputs, mutated strings, with and without exponents. 3M rounds, plus 1M on the `DEC_PLAIN_C` path.
- `test/test_str.c`: the `dec_str` ring, and 8 threads at once.
- `test/test_sdec128.c`: every `dec128_t` function, with results worked out by hand or with Python's `decimal`; and on 300K random values that fit in int64, the same answers as `dec_t`.
- `test/gen128.c` with `test/check128.py`: random `dec128_t` cases over the whole range of int128 and scales 0..38, checked with Python's integers and fractions: results, error codes, untouched outputs, mutated strings; and the 256/128-bit division itself on digits that reach its rare branches. 1M rounds, plus 300K on the `DEC_PLAIN_C` path.
- `test/gen_pow10.py`: generates the reciprocal table used to divide by 10^k, proves it for every 64-bit value, and checks that `sdec.c` has the same one.
- `make pedantic`, part of `make test`: the two files compile without a warning under `-std=c11 -Wall -Wextra -Wpedantic`, and the header in C++11.

## Performance

`make bench` and `make bench-mpdec` (needs libmpdec) run the same operations on the same data. Intel Xeon 2.10GHz cloud VM, GCC 13 -O2, mpdecimal 4.0.1; ns per operation, the fastest of 46 short runs of each, taken in turn.

Values that fit in int64:

| operation | dec_t | dec128_t | mpdecimal |
|---|---|---|---|
| add, same scale | 1.0 | 1.2 | 13.5 |
| cmp, same scale | 1.1 | 1.5 | 3.8 |
| add, scales 2 and 6 | 3.1 | 7.0 | 21.6 |
| mul price(2) × amount(6) → 8, exact | 3.3 | 6.2 | 12.6 |
| mul quote(8) × rate(4) → 8, UP | 5.1 | 7.2 | 38.3 |
| mul price(2) × amount(6) → 4, HALF_EVEN | 5.1 | 7.0 | 37.8 |
| div quote(8) / amount(6) → 2, DOWN | 4.8 | 6.6 | 97.5 |
| div quote(8) / amount(6) → 8, DOWN | 8.3 | 12.8 | 97.9 |
| rescale 8 → 2, DOWN | 3.2 | 5.1 | 16.1 |
| rescale 2 → 8 | 1.6 | 3.6 | 10.5 |
| to_str (8 decimals) | 15.7 | 16.3 | 39.9 |
| from_str (8 decimals) | 26.3 | 22.8 | 69.5 |

Values past int64, an amount with 18 decimals up to 10^6:

| operation | dec128_t | mpdecimal |
|---|---|---|
| add amount(18) + amount(18) | 1.2 | 13.4 |
| mul amount(18) × price(8) → 8, DOWN | 13.9 | 49.6 |
| mul amount(18) × rate(18) → 18, UP | 17.0 | 47.6 |
| div quote(8) / price(8) → 18, DOWN | 13.0 | 121.0 |
| div quote(8) / amount(18) → 8, DOWN | 24.2 | 307.0 |
| rescale 18 → 8, DOWN | 9.0 | 18.1 |
| to_str (18 decimals) | 23.0 | 47.3 |
| from_str (18 decimals) | 25.1 | 90.1 |

The mpdecimal values are allocated once and reused, so most of its loops do not allocate; a new `mpd_t` for each result (`mpd_qnew`/`mpd_del`) adds about 18 ns. Its rounding to a scale is a `mpd_qrescale` after the operation, as `quantize()` in Python. All three give the same results.

## sdec or mpdecimal

[mpdecimal](https://www.bytereef.org/mpdecimal/) (libmpdec) is the C library behind Python's `decimal`: arbitrary precision, the full General Decimal Arithmetic specification.

| | sdec (`dec_t`, `dec128_t`) | mpdecimal |
|---|---|---|
| value | 16 or 24 bytes, inline, no pointer | 48-byte `mpd_t` + coefficient on the heap (16 bytes up to 38 digits) |
| copy, store, send | `memcpy`, as is | through its API or a string |
| allocation | never | on create and when a result grows (static storage possible) |
| digits | up to 18–19 (`dec_t`), 38–39 (`dec128_t`) | up to 999,999,999,999,999,999 (set by the context) |
| decimals / exponent | scale 0..18, 0..38 | exponent ±999,999,999,999,999,999 |
| special values | none | NaN, ±Infinity, -0 |
| operations | add, sub, mul, div, rescale, cmp | also sqrt, exp, ln, log10, pow, fma, ... |
| rounding modes | 4 | 8 |
| errors | return codes | status flags, signals, traps |
| code | ~1,700 lines | ~20,000 lines |
| license | MIT | BSD-2-Clause |

**sdec fits** where every amount has a precision fixed in advance and the values stay within int64 (`dec_t`) or int128 (`dec128_t`): exchange matching and settlement, balances and ledgers, order books, risk checks, on-chain amounts; hot paths where nanoseconds matter; values kept in structs, shared memory or messages as is.

**mpdecimal fits** where sdec does not:

- values that do not fit: more than about 38 significant digits, or a large value with many decimals (at scale 38 the limit is 1.70);
- intermediate results with a wide range, such as compound interest, or exp, ln, pow, sqrt;
- numbers of any size and precision, not known in advance;
- the semantics of IEEE 754 decimal or of Python's `decimal`, including NaN and infinities.

**double** fits neither: it cannot hold 0.1 exactly, and the errors pile up in sums and reconciliation.

## License

MIT, see [LICENSE](LICENSE).
