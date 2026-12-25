#!/usr/bin/env python3
"""Print the table of powers of ten that ends hijson.c.

Entry e holds the first 128 bits of 10^e, which are also those of 5^e: the
integer t with 2^127 <= t < 2^128 and t * 2^s <= 5^e < (t + 1) * 2^s for
some s. Nothing is rounded. tests/test_index.c checks every entry of the
table in hijson.c against this definition with arithmetic of its own, so
this script is only needed to print the table again.
"""

FIRST, LAST = -342, 324


def entry(e):
    if e >= 0:
        n = 5 ** e
        s = n.bit_length() - 128
        return n >> s if s > 0 else n << -s
    d = 5 ** -e
    return (1 << (d.bit_length() + 127)) // d


def main():
    for e in range(FIRST, LAST + 1, 2):
        cells = ["{0x%016x, 0x%016x}," % (entry(x) >> 64, entry(x) & (2 ** 64 - 1))
                 for x in range(e, min(e + 2, LAST + 1))]
        print("    %-87s /* %d */" % (" ".join(cells), e))


if __name__ == "__main__":
    main()
