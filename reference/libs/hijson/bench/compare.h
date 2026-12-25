/*
 * What `make compare` measures, for each library in turn. hijson and
 * jansson both define json_type and json_is_null, so they cannot be used in
 * one source file: hijson is measured in compare_hijson.c, the others in
 * compare.c, and this header is what the two files share.
 */

#ifndef HIJSON_COMPARE_H
#define HIJSON_COMPARE_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* A request as a client sends it, and a reply as a server builds it. */
static const char cmp_request[] =
    "{\"id\":123456,\"method\":\"order.put_limit\",\"params\":{\"market\":\"BTCUSDT\","
    "\"side\":\"buy\",\"amount\":\"0.50000000\",\"price\":\"43250.12\","
    "\"client_id\":\"a1b2c3d4e5f6\",\"options\":{\"post_only\":true,\"ioc\":false},"
    "\"tags\":[\"api\",\"limit\",\"v2\"]},\"ts\":1700000000123}";

static const char cmp_reply[] =
    "{\"id\":123456,\"error\":null,\"result\":{\"order_id\":9876543210,\"market\":\"BTCUSDT\","
    "\"side\":\"buy\",\"amount\":\"0.50000000\",\"price\":\"43250.12\",\"filled\":\"0.12500000\","
    "\"fee\":0.0005,\"status\":\"partially_filled\",\"created_at\":1700000000123,"
    "\"tags\":[\"api\",\"limit\",\"v2\"]}}";

/* Seconds for one message. */
typedef struct cmp_messages {
    double build;       /* the reply, from its fields */
    double read;        /* parse the request and read 6 fields */
    double forward;     /* parse the reply, change one field, write it back */
} cmp_messages;

/* Seconds for one pass over a file, and the size of what was written. */
typedef struct cmp_file {
    double parse;       /* parse and free */
    double write;       /* write back what was parsed */
    size_t written;
} cmp_file;

void hijson_messages(cmp_messages *r);
int  hijson_file(const char *text, size_t len, cmp_file *r);    /* 0, or -1 if not parsed */
const char *hijson_version(void);

/* Keeps the work from being optimized away. One for each source file. */
static volatile uint64_t cmp_sink;

static double cmp_now(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* Run the statements `count` times in each of 7 batches. `best` gets the
 * time of one run in the fastest batch. The run number is `n`. */
#define CMP_TIME(best, count, ...)                                          \
    do {                                                                    \
        int batch_;                                                         \
        (best) = 1e30;                                                      \
        for (batch_ = 0; batch_ < 7; batch_++) {                            \
            double start_ = cmp_now();                                      \
            uint64_t n;                                                     \
            for (n = 0; n < (uint64_t)(count); n++) {                       \
                __VA_ARGS__;                                                \
            }                                                               \
            start_ = (cmp_now() - start_) / (double)(count);                \
            if (start_ < (best))                                            \
                (best) = start_;                                            \
        }                                                                   \
    } while (0)

#define CMP_MESSAGES 200000                         /* messages in a batch */
#define CMP_PASSES(len) (1 + (16u << 20) / ((len) + 1))     /* about 16 MB in a batch */

#endif /* HIJSON_COMPARE_H */
