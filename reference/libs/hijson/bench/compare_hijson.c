/* The hijson side of `make compare`. See compare.h. */

#define _POSIX_C_SOURCE 200809L

#include "compare.h"
#include "hijson.h"

#include <string.h>

void hijson_messages(cmp_messages *r)
{
    char buf[1024];
    json_writer w;
    json_val *root;
    const json_val *params, *v;
    const char *key;
    size_t i;

    json_writer_init_buf(&w, buf, sizeof(buf), 0);

    CMP_TIME(r->build, CMP_MESSAGES, {
        json_writer_reset(&w);
        json_begin_obj(&w);
        json_add_uint(&w, "id", 123456 + n);
        json_add_null(&w, "error");
        json_add_obj(&w, "result");
        json_add_uint(&w, "order_id", 9876543210u + n);
        json_add_str(&w, "market", "BTCUSDT");
        json_add_str(&w, "side", "buy");
        json_add_str(&w, "amount", "0.50000000");
        json_add_str(&w, "price", "43250.12");
        json_add_str(&w, "filled", "0.12500000");
        json_add_real(&w, "fee", 0.0005);
        json_add_str(&w, "status", "partially_filled");
        json_add_uint(&w, "created_at", 1700000000123u);
        json_add_arr(&w, "tags");
        json_put_str(&w, "api");
        json_put_str(&w, "limit");
        json_put_str(&w, "v2");
        json_end_arr(&w);
        json_end_obj(&w);
        json_end_obj(&w);
        cmp_sink += (uint64_t)json_writer_data(&w, NULL)[0];
    });

    CMP_TIME(r->read, CMP_MESSAGES, {
        root = json_parse(cmp_request, sizeof(cmp_request) - 1, 0, NULL);
        params = json_obj_get(root, "params");
        cmp_sink += json_get_uint(json_obj_get(root, "id")) +
                    json_get_len(json_obj_get(root, "method")) +
                    json_get_len(json_obj_get(params, "market")) +
                    json_get_len(json_obj_get(params, "price")) +
                    json_get_bool(json_obj_get(json_obj_get(params, "options"), "post_only")) +
                    json_arr_size(json_obj_get(params, "tags"));
        json_free(root);
    });

    CMP_TIME(r->forward, CMP_MESSAGES, {
        root = json_parse(cmp_reply, sizeof(cmp_reply) - 1, 0, NULL);
        json_writer_reset(&w);
        json_begin_obj(&w);
        json_add_val(&w, "id", json_obj_get(root, "id"));
        json_add_val(&w, "error", json_obj_get(root, "error"));
        json_add_obj(&w, "result");
        json_obj_foreach(json_obj_get(root, "result"), i, key, v) {
            if (strcmp(key, "status") == 0)
                json_add_str(&w, key, "filled");
            else
                json_add_val(&w, key, v);
        }
        json_end_obj(&w);
        json_end_obj(&w);
        cmp_sink += (uint64_t)json_writer_data(&w, NULL)[0];
        json_free(root);
    });
}

int hijson_file(const char *text, size_t len, cmp_file *r)
{
    json_val *root = json_parse(text, len, 0, NULL);
    json_writer w;

    if (root == NULL)
        return -1;
    CMP_TIME(r->parse, CMP_PASSES(len), json_free(json_parse(text, len, 0, NULL)));
    CMP_TIME(r->write, CMP_PASSES(len), {
        json_writer_init(&w, 0);    /* a new buffer every time, as the others get */
        json_put_val(&w, root);
        cmp_sink += (uint64_t)json_writer_data(&w, &r->written)[0];
        json_writer_clear(&w);
    });
    json_free(root);
    return 0;
}

const char *hijson_version(void)
{
    return HIJSON_VERSION;
}
