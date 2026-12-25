/*
 * The operations of bench.c with mpdecimal (libmpdec), on the same data,
 * values past int64 included, for the comparison in README.md. Needs libmpdec installed:
 *
 *     make bench-mpdec
 *
 * The mpd_t values are allocated once and reused, so the loops do not
 * allocate, except to_str (mpd_to_sci returns a malloc'd string) and the
 * last line, which makes a new result each time. Context: 38 digits, which
 * keeps add/sub/mul of these values exact; rounding to a scale is a
 * rescale after the operation, as with Python's quantize().
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <mpdecimal.h>
#include "sdec.h"

#define N 4096
#define ROUNDS 2000

static mpd_t *price[N], *amount[N], *quote[N], *rate[N], *bal[N];
static char str[N][32];
static volatile long sink;

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

#define BENCH(name, body)                                                   \
    do {                                                                    \
        long acc = 0;                                                       \
        double t0 = now();                                                  \
        for (int k = 0; k < ROUNDS; k++)                                    \
            for (int i = 0; i < N; i++) {                                   \
                int j = (i + k) & (N - 1);                                  \
                (void)j;                                                    \
                body;                                                       \
            }                                                               \
        double t = now() - t0;                                              \
        sink = acc;                                                         \
        printf("%-44s %6.2f ns\n", name, t * 1e9 / ((double)N * ROUNDS));   \
    } while (0)

static mpd_t *to_mpd(dec_t d)
{
    mpd_context_t c;
    uint32_t st = 0;
    mpd_maxcontext(&c);
    mpd_t *m = mpd_qnew();
    mpd_qset_string(m, dec_str(d, false), &c, &st);
    return m;
}

/* the mpd_t as a string in sdec's form */
static int same(const mpd_t *m, dec_t d)
{
    char *s = mpd_to_sci(m, 0);
    int eq = strcmp(s, dec_str(d, false)) == 0;
    mpd_free(s);
    return eq;
}

/*
 * Values past int64, for dec128_t: an amount with 18 decimals up to 10^6
 * (coef up to 10^24), a price with 8 decimals from 1 to 5000, their quote
 * with 8, a rate with 18 from 0.001 to 0.004. The same in bench_mpdec.c.
 */
static uint64_t wseed = 12345;
static uint64_t wrnd(void) { wseed ^= wseed << 13; wseed ^= wseed >> 7; wseed ^= wseed << 17; return wseed; }

static void wide_values(dec128_t *amount, dec128_t *price, dec128_t *quote, dec128_t *rate)
{
    __int128 whole = (__int128)(wrnd() % 1000000), frac = (__int128)(wrnd() % 1000000000000000000ULL);
    dec128_make(amount, whole * 1000000000000000000LL + frac, 18);
    dec128_make(price, (__int128)(100000000ULL + wrnd() % 500000000000ULL), 8);
    dec128_mul(quote, *amount, *price, 8, DEC_ROUND_DOWN);
    dec128_make(rate, (__int128)(1000000000000000ULL + wrnd() % 3000000000000000ULL), 18);
}

static mpd_t *to_mpd128(dec128_t d)
{
    mpd_context_t c;
    uint32_t st = 0;
    mpd_maxcontext(&c);
    mpd_t *m = mpd_qnew();
    mpd_qset_string(m, dec128_str(d, false), &c, &st);
    return m;
}

static mpd_t *wamount[N], *wprice[N], *wquote[N], *wrate[N];
static dec128_t da128[N], dq128[N], dr128[N];
static char wstr[N][48];

int main(void)
{
    dec_t dp[N], da[N], dq[N], dr[N];
    srand(42);
    for (int i = 0; i < N; i++) {           /* the data of bench.c */
        long p = 1 + rand() % 10000000;
        long a = 1 + ((long)rand() * 1000 + rand() % 1000) % 1000000000;
        dec_t db;
        dec_make(&dp[i], p, 2);
        dec_make(&da[i], a, 6);
        dec_mul(&dq[i], dp[i], da[i], 8, DEC_ROUND_DOWN);
        dec_make(&dr[i], 10 + rand() % 30, 4);
        dec_make(&db, (int64_t)rand() * 1000, 8);
        dec_to_str(str[i], sizeof(str[i]), dq[i], false);
        price[i] = to_mpd(dp[i]);
        amount[i] = to_mpd(da[i]);
        quote[i] = to_mpd(dq[i]);
        rate[i] = to_mpd(dr[i]);
        bal[i] = to_mpd(db);
        dec128_t wp;
        wide_values(&da128[i], &wp, &dq128[i], &dr128[i]);
        wamount[i] = to_mpd128(da128[i]);
        wprice[i] = to_mpd128(wp);
        wquote[i] = to_mpd128(dq128[i]);
        wrate[i] = to_mpd128(dr128[i]);
        dec128_to_str(wstr[i], sizeof(wstr[i]), da128[i], false);
    }

    mpd_context_t ctx;
    mpd_maxcontext(&ctx);
    ctx.prec = 38;
    mpd_t *r = mpd_qnew(), *t = mpd_qnew();
    uint32_t st = 0;

    BENCH("add, same scale", { mpd_qadd(r, bal[i], quote[j], &ctx, &st); acc += r->digits; });
    BENCH("cmp, same scale", { acc += mpd_qcmp(bal[i], quote[j], &st); });
    BENCH("add, scales 2 and 6", { mpd_qadd(r, price[i], amount[j], &ctx, &st); acc += r->digits; });
    BENCH("mul price(2) x amount(6) -> 8, exact", { mpd_qmul(r, price[i], amount[j], &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_UP;
    BENCH("mul quote(8) x rate(4) -> 8, UP", { mpd_qmul(t, quote[i], rate[j], &ctx, &st); mpd_qrescale(r, t, -8, &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_HALF_EVEN;
    BENCH("mul price(2) x amount(6) -> 4, HALF_EVEN", { mpd_qmul(t, price[i], amount[j], &ctx, &st); mpd_qrescale(r, t, -4, &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_DOWN;     /* DOWN to 38 digits, then DOWN to the scale: exact truncation */
    BENCH("div quote(8) / amount(6) -> 2, DOWN", { mpd_qdiv(t, quote[i], amount[j], &ctx, &st); mpd_qrescale(r, t, -2, &ctx, &st); acc += r->digits; });
    BENCH("div quote(8) / amount(6) -> 8, DOWN", { mpd_qdiv(t, quote[i], amount[j], &ctx, &st); mpd_qrescale(r, t, -8, &ctx, &st); acc += r->digits; });
    BENCH("rescale 8 -> 2, DOWN", { mpd_qrescale(r, quote[i], -2, &ctx, &st); acc += r->digits; });
    BENCH("rescale 2 -> 8", { mpd_qrescale(r, price[i], -8, &ctx, &st); acc += r->digits; });
    BENCH("to_str (8 decimals)", { char *s = mpd_to_sci(quote[i], 0); acc += s[0]; mpd_free(s); });
    BENCH("from_str (8 decimals)", { mpd_qset_string(r, str[i], &ctx, &st); acc += r->digits; });
    BENCH("mul exact, new result (qnew/del)", { mpd_t *x = mpd_qnew(); mpd_qmul(x, price[i], amount[j], &ctx, &st); acc += x->digits; mpd_del(x); });

    printf("\nvalues past int64: amount(18) up to 10^6\n");
    ctx.prec = 76;
    BENCH("add amount(18) + amount(18)", { mpd_qadd(r, wamount[i], wamount[j], &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_DOWN;
    BENCH("mul amount(18) x price(8) -> 8, DOWN", { mpd_qmul(t, wamount[i], wprice[j], &ctx, &st); mpd_qrescale(r, t, -8, &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_UP;
    BENCH("mul amount(18) x rate(18) -> 18, UP", { mpd_qmul(t, wamount[i], wrate[j], &ctx, &st); mpd_qrescale(r, t, -18, &ctx, &st); acc += r->digits; });
    ctx.round = MPD_ROUND_DOWN;
    BENCH("div quote(8) / price(8) -> 18, DOWN", { mpd_qdiv(t, wquote[i], wprice[j], &ctx, &st); mpd_qrescale(r, t, -18, &ctx, &st); acc += r->digits; });
    BENCH("div quote(8) / amount(18) -> 8, DOWN", { mpd_qdiv(t, wquote[i], wamount[j], &ctx, &st); mpd_qrescale(r, t, -8, &ctx, &st); acc += r->digits; });
    BENCH("rescale 18 -> 8, DOWN", { mpd_qrescale(r, wamount[i], -8, &ctx, &st); acc += r->digits; });
    BENCH("to_str (18 decimals)", { char *s = mpd_to_sci(wamount[i], 0); acc += s[0]; mpd_free(s); });
    BENCH("from_str (18 decimals)", { mpd_qset_string(r, wstr[i], &ctx, &st); acc += r->digits; });
    ctx.prec = 38;

    /* the two give the same answers */
    int differ = 0;
    for (int i = 0; i < N; i++) {
        int j = (i * 7 + 3) & (N - 1);
        dec_t x;
        ctx.round = MPD_ROUND_UP;
        mpd_qmul(t, quote[i], rate[j], &ctx, &st);
        mpd_qrescale(r, t, -8, &ctx, &st);
        dec_mul(&x, dq[i], dr[j], 8, DEC_ROUND_UP);
        differ += !same(r, x);
        ctx.round = MPD_ROUND_DOWN;
        mpd_qdiv(t, quote[i], amount[j], &ctx, &st);
        mpd_qrescale(r, t, -8, &ctx, &st);
        dec_div(&x, dq[i], da[j], 8, DEC_ROUND_DOWN);
        differ += !same(r, x);

        /* past int64, with dec128_t */
        dec128_t y;
        char *s;
        ctx.prec = 76;
        mpd_qdiv(t, wquote[i], wamount[j], &ctx, &st);
        mpd_qrescale(r, t, -8, &ctx, &st);
        dec128_div(&y, dq128[i], da128[j], 8, DEC_ROUND_DOWN);
        s = mpd_to_sci(r, 0);
        differ += strcmp(s, dec128_str(y, false)) != 0;
        mpd_free(s);
        ctx.round = MPD_ROUND_UP;
        mpd_qmul(t, wamount[i], wrate[j], &ctx, &st);
        mpd_qrescale(r, t, -18, &ctx, &st);
        dec128_mul(&y, da128[i], dr128[j], 18, DEC_ROUND_UP);
        s = mpd_to_sci(r, 0);
        differ += strcmp(s, dec128_str(y, false)) != 0;
        mpd_free(s);
        ctx.prec = 38;
    }
    printf("results %s sdec's\n", differ ? "DIFFER from" : "same as");
    printf("mpdecimal %s: sizeof(mpd_t) %zu, coefficient of a small value %lld bytes on the heap\n",
           mpd_version(), sizeof(mpd_t), (long long)price[0]->alloc * (long long)sizeof(mpd_uint_t));
    return differ != 0;
}
