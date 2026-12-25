/*
 * Timings for the three kinds of work a server does with JSON: building a
 * message from fields, parsing a message, and passing a parsed message on.
 *
 *     make bench                        the three messages
 *     make bench FILES="a.json b.json"  also parse and write back these files
 */

#define _POSIX_C_SOURCE 200809L

#include "hijson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char request[] =
    "{\"id\":123456,\"method\":\"order.put_limit\",\"params\":{\"market\":\"BTCUSDT\","
    "\"side\":\"buy\",\"amount\":\"0.50000000\",\"price\":\"43250.12\","
    "\"client_id\":\"a1b2c3d4e5f6\",\"options\":{\"post_only\":true,\"ioc\":false},"
    "\"tags\":[\"api\",\"limit\",\"v2\"]},\"ts\":1700000000123}";

static volatile uint64_t sink;      /* keeps the work from being optimized away */

static double now(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* A reply as a matching engine would build it: from fields, not from JSON. */
static void build_reply(json_writer *w, uint64_t n)
{
    json_begin_obj(w);
    json_add_uint(w, "id", 123456 + n);
    json_add_null(w, "error");
    json_add_obj(w, "result");
    json_add_uint(w, "order_id", 9876543210u + n);
    json_add_str(w, "market", "BTCUSDT");
    json_add_str(w, "side", "buy");
    json_add_str(w, "amount", "0.50000000");
    json_add_str(w, "price", "43250.12");
    json_add_str(w, "filled", "0.12500000");
    json_add_real(w, "fee", 0.0005);
    json_add_str(w, "status", "partially_filled");
    json_add_uint(w, "created_at", 1700000000123u);
    json_add_arr(w, "tags");
    json_put_str(w, "api");
    json_put_str(w, "limit");
    json_put_str(w, "v2");
    json_end_arr(w);
    json_end_obj(w);
    json_end_obj(w);
}

/* What a handler reads from a request before it acts on it. */
static uint64_t read_request(const json_val *root)
{
    const json_val *params = json_obj_get(root, "params");

    return json_get_uint(json_obj_get(root, "id")) +
           json_get_len(json_obj_get(root, "method")) +
           json_get_len(json_obj_get(params, "market")) +
           json_get_len(json_obj_get(params, "price")) +
           json_get_bool(json_obj_get(json_obj_get(params, "options"), "post_only")) +
           json_arr_size(json_obj_get(params, "tags"));
}

/* Pass a reply on with one field changed, as a gateway would. */
static void forward(json_writer *w, const json_val *reply)
{
    const json_val *v;
    const char *key;
    size_t i;

    json_begin_obj(w);
    json_add_val(w, "id", json_obj_get(reply, "id"));
    json_add_val(w, "error", json_obj_get(reply, "error"));
    json_add_obj(w, "result");
    json_obj_foreach(json_obj_get(reply, "result"), i, key, v) {
        if (strcmp(key, "status") == 0)
            json_add_str(w, key, "filled");
        else
            json_add_val(w, key, v);
    }
    json_end_obj(w);
    json_end_obj(w);
}

/* Run the statements in batches of `count`, keep the fastest batch in `best`. */
#define TIME(best, count, ...)                                              \
    do {                                                                    \
        int batch_;                                                         \
        (best) = 1e30;                                                      \
        for (batch_ = 0; batch_ < 7; batch_++) {                            \
            double start_ = now();                                          \
            uint64_t n;                                                     \
            for (n = 0; n < (count); n++) {                                 \
                __VA_ARGS__;                                                \
            }                                                               \
            start_ = now() - start_;                                        \
            if (start_ < (best))                                            \
                (best) = start_;                                            \
        }                                                                   \
    } while (0)

static void bench_messages(void)
{
    enum { COUNT = 200000 };
    char buf[1024], reply[1024];
    json_writer w;
    json_val *root;
    size_t reply_len = 0;
    double best;

    json_writer_init_buf(&w, buf, sizeof(buf), 0);
    build_reply(&w, 0);
    memcpy(reply, json_writer_data(&w, &reply_len), sizeof(buf));

    TIME(best, COUNT, {
        json_writer_reset(&w);
        build_reply(&w, n);
        sink += (uint64_t)json_writer_data(&w, NULL)[0];
    });
    printf("build a reply of %zu bytes from fields            %5.0f ns\n", reply_len,
           best / COUNT * 1e9);

    TIME(best, COUNT, {
        root = json_parse(request, sizeof(request) - 1, 0, NULL);
        sink += read_request(root);
        json_free(root);
    });
    printf("parse a request of %zu bytes and read 6 fields    %5.0f ns\n", sizeof(request) - 1,
           best / COUNT * 1e9);

    TIME(best, COUNT, {
        root = json_parse(reply, reply_len, 0, NULL);
        json_writer_reset(&w);
        forward(&w, root);
        sink += (uint64_t)json_writer_data(&w, NULL)[0];
        json_free(root);
    });
    printf("parse %zu bytes, change a field, write them back  %5.0f ns\n", reply_len,
           best / COUNT * 1e9);
}

static void bench_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    const char *name = strrchr(path, '/');
    json_writer own;
    json_writer *w = &own;
    json_val *root;
    char *text;
    size_t len, out_len = 0;
    double parse, write;
    uint64_t count;
    long size;

    if (fp == NULL) {
        printf("%s: cannot open\n", path);
        return;
    }
    json_writer_init(w, 0);
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    text = malloc((size_t)size + 1);
    len = fread(text, 1, (size_t)size, fp);
    fclose(fp);

    root = json_parse(text, len, 0, NULL);
    if (root == NULL) {
        printf("%s: not valid JSON\n", path);
    } else {
        count = 1 + (16u << 20) / (len + 1);    /* about 16 MB in a batch */
        TIME(parse, count, json_free(json_parse(text, len, 0, NULL)));
        TIME(write, count, {
            json_writer_reset(w);
            json_put_val(w, root);
            sink += (uint64_t)json_writer_data(w, &out_len)[0];
        });
        printf("%-24s parse %6.0f MB/s    write back %6.0f MB/s\n", name ? name + 1 : path,
               (double)len * (double)count / parse / 1e6,
               (double)out_len * (double)count / write / 1e6);
    }
    json_free(root);
    json_writer_clear(w);
    free(text);
}

int main(int argc, char **argv)
{
    int i;

    bench_messages();
    for (i = 1; i < argc; i++)
        bench_file(argv[i]);
    return 0;
}
