"""Generate and prove the reciprocals of 5^k used by udiv_pow10() in sdec.c.

    python3 gen_pow10.py            print the table
    python3 gen_pow10.py sdec.c     check that sdec.c has the same one

u / 10^k == (u >> k) / 5^k == ((u >> k) * m) >> (N + l), for every 64-bit u,
with N = 64 - k, l = ceil(log2 5^k), m = ceil(2^(N+l) / 5^k)
(Hacker's Delight, chapter 10).

Proved, not sampled. With d = 5^k, S = N + l and e = m * d - 2^S:

    n * m / 2^S = n / d + n * e / (d * 2^S)

and as n / d is at least 1/d below the next integer, the floor is that of
n / d when 0 <= n * e < 2^S, which for all n < 2^N is e >= 0 and
(2^N - 1) * e < 2^S.
"""
import re
import sys

table = []
for k in range(1, 20):
    d = 5 ** k
    n_bits = 64 - k
    s = n_bits + (d - 1).bit_length()
    m = -(-(1 << s) // d)
    e = m * d - (1 << s)
    assert e >= 0 and ((1 << n_bits) - 1) * e < 1 << s, k
    assert m < 1 << 64 and s >= 64, k
    table.append((m, s - 64))

if len(sys.argv) > 1:
    src = open(sys.argv[1]).read()
    body = re.search(r"div5k\[20\] = \{(.*?)\n\};", src, re.S).group(1)
    have = [(int(m, 16), int(s)) for m, s in re.findall(r"\{ 0x([0-9A-F]+)ULL, (\d+) \}", body)]
    if have != table:
        sys.exit("gen_pow10: the table in %s is not the one proved" % sys.argv[1])
    print("gen_pow10: %d reciprocals proved, the same in %s" % (len(table), sys.argv[1]))
else:
    for k, (m, shift) in enumerate(table, 1):
        print(f"    {{ 0x{m:016X}ULL, {shift} }},   /* 10^{k} */")
