/*
 * hijson next to jansson and yyjson, on the same work.
 *
 *     make compare YYJSON=<dir with yyjson.c and yyjson.h> [FILES="a.json b.json"]
 *
 * jansson has to be installed; the Makefile asks pkg-config where. Three
 * small messages are always timed. Each file is parsed, and written back.
 *
 * jansson and yyjson build a tree to write a message; hijson writes it as
 * the fields come. To change a parsed message jansson changes its tree, and
 * yyjson first copies the document into one that can be changed.
 */

#define _POSIX_C_SOURCE 200809L

#include "compare.h"

#include <jansson.h>
#include <yyjson.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void jansson_messages(cmp_messages *r)
{
    json_t *root, *res, *tags, *params;
    char *text;

    CMP_TIME(r->build, CMP_MESSAGES, {
        root = json_object();
        res = json_object();
        tags = json_array();
        json_object_set_new(root, "id", json_integer((json_int_t)(123456 + n)));
        json_object_set_new(root, "error", json_null());
        json_object_set_new(res, "order_id", json_integer((json_int_t)(9876543210u + n)));
        json_object_set_new(res, "market", json_string("BTCUSDT"));
        json_object_set_new(res, "side", json_string("buy"));
        json_object_set_new(res, "amount", json_string("0.50000000"));
        json_object_set_new(res, "price", json_string("43250.12"));
        json_object_set_new(res, "filled", json_string("0.12500000"));
        json_object_set_new(res, "fee", json_real(0.0005));
        json_object_set_new(res, "status", json_string("partially_filled"));
        json_object_set_new(res, "created_at", json_integer((json_int_t)1700000000123));
        json_array_append_new(tags, json_string("api"));
        json_array_append_new(tags, json_string("limit"));
        json_array_append_new(tags, json_string("v2"));
        json_object_set_new(res, "tags", tags);
        json_object_set_new(root, "result", res);
        text = json_dumps(root, JSON_COMPACT);
        cmp_sink += (unsigned char)text[0];
        free(text);
        json_decref(root);
    });

    CMP_TIME(r->read, CMP_MESSAGES, {
        root = json_loadb(cmp_request, sizeof(cmp_request) - 1, 0, NULL);
        params = json_object_get(root, "params");
        cmp_sink += (uint64_t)json_integer_value(json_object_get(root, "id")) +
                    json_string_length(json_object_get(root, "method")) +
                    json_string_length(json_object_get(params, "market")) +
                    json_string_length(json_object_get(params, "price")) +
                    (uint64_t)json_is_true(json_object_get(json_object_get(params, "options"),
                                                           "post_only")) +
                    json_array_size(json_object_get(params, "tags"));
        json_decref(root);
    });

    CMP_TIME(r->forward, CMP_MESSAGES, {
        root = json_loadb(cmp_reply, sizeof(cmp_reply) - 1, 0, NULL);
        json_object_set_new(json_object_get(root, "result"), "status", json_string("filled"));
        text = json_dumps(root, JSON_COMPACT);
        cmp_sink += (unsigned char)text[0];
        free(text);
        json_decref(root);
    });
}

static int jansson_file(const char *text, size_t len, cmp_file *r)
{
    json_t *root = json_loadb(text, len, JSON_DECODE_ANY, NULL);
    char *out;

    if (root == NULL)
        return -1;
    CMP_TIME(r->parse, CMP_PASSES(len), json_decref(json_loadb(text, len, JSON_DECODE_ANY, NULL)));
    CMP_TIME(r->write, CMP_PASSES(len), {
        out = json_dumps(root, JSON_COMPACT | JSON_ENCODE_ANY);
        r->written = strlen(out);
        cmp_sink += (unsigned char)out[0];
        free(out);
    });
    json_decref(root);
    return 0;
}

static void yyjson_messages(cmp_messages *r)
{
    yyjson_mut_doc *mut;
    yyjson_mut_val *root, *res, *tags;
    yyjson_doc *doc;
    yyjson_val *top, *params;
    char *text;

    CMP_TIME(r->build, CMP_MESSAGES, {
        mut = yyjson_mut_doc_new(NULL);
        root = yyjson_mut_obj(mut);
        res = yyjson_mut_obj(mut);
        tags = yyjson_mut_arr(mut);
        yyjson_mut_doc_set_root(mut, root);
        yyjson_mut_obj_add_uint(mut, root, "id", 123456 + n);
        yyjson_mut_obj_add_null(mut, root, "error");
        yyjson_mut_obj_add_val(mut, root, "result", res);
        yyjson_mut_obj_add_uint(mut, res, "order_id", 9876543210u + n);
        yyjson_mut_obj_add_str(mut, res, "market", "BTCUSDT");
        yyjson_mut_obj_add_str(mut, res, "side", "buy");
        yyjson_mut_obj_add_str(mut, res, "amount", "0.50000000");
        yyjson_mut_obj_add_str(mut, res, "price", "43250.12");
        yyjson_mut_obj_add_str(mut, res, "filled", "0.12500000");
        yyjson_mut_obj_add_real(mut, res, "fee", 0.0005);
        yyjson_mut_obj_add_str(mut, res, "status", "partially_filled");
        yyjson_mut_obj_add_uint(mut, res, "created_at", 1700000000123u);
        yyjson_mut_obj_add_val(mut, res, "tags", tags);
        yyjson_mut_arr_add_str(mut, tags, "api");
        yyjson_mut_arr_add_str(mut, tags, "limit");
        yyjson_mut_arr_add_str(mut, tags, "v2");
        text = yyjson_mut_write(mut, 0, NULL);
        cmp_sink += (unsigned char)text[0];
        free(text);
        yyjson_mut_doc_free(mut);
    });

    CMP_TIME(r->read, CMP_MESSAGES, {
        doc = yyjson_read(cmp_request, sizeof(cmp_request) - 1, 0);
        top = yyjson_doc_get_root(doc);
        params = yyjson_obj_get(top, "params");
        cmp_sink += yyjson_get_uint(yyjson_obj_get(top, "id")) +
                    yyjson_get_len(yyjson_obj_get(top, "method")) +
                    yyjson_get_len(yyjson_obj_get(params, "market")) +
                    yyjson_get_len(yyjson_obj_get(params, "price")) +
                    (uint64_t)yyjson_get_bool(yyjson_obj_get(yyjson_obj_get(params, "options"),
                                                             "post_only")) +
                    yyjson_arr_size(yyjson_obj_get(params, "tags"));
        yyjson_doc_free(doc);
    });

    CMP_TIME(r->forward, CMP_MESSAGES, {
        doc = yyjson_read(cmp_reply, sizeof(cmp_reply) - 1, 0);
        mut = yyjson_doc_mut_copy(doc, NULL);
        res = yyjson_mut_obj_get(yyjson_mut_doc_get_root(mut), "result");
        yyjson_mut_obj_put(res, yyjson_mut_str(mut, "status"), yyjson_mut_str(mut, "filled"));
        text = yyjson_mut_write(mut, 0, NULL);
        cmp_sink += (unsigned char)text[0];
        free(text);
        yyjson_mut_doc_free(mut);
        yyjson_doc_free(doc);
    });
}

static int yyjson_file(const char *text, size_t len, cmp_file *r)
{
    yyjson_doc *doc = yyjson_read(text, len, 0);
    char *out;

    if (doc == NULL)
        return -1;
    CMP_TIME(r->parse, CMP_PASSES(len), yyjson_doc_free(yyjson_read(text, len, 0)));
    CMP_TIME(r->write, CMP_PASSES(len), {
        out = yyjson_write(doc, 0, &r->written);
        cmp_sink += (unsigned char)out[0];
        free(out);
    });
    yyjson_doc_free(doc);
    return 0;
}

static char *read_file(const char *path, size_t *len)
{
    FILE *fp = fopen(path, "rb");
    char *text;
    long size;

    if (fp == NULL)
        return NULL;
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    text = malloc((size_t)size + 1);
    *len = fread(text, 1, (size_t)size, fp);
    text[*len] = '\0';
    fclose(fp);
    return text;
}

static void row(const char *what, const char *unit, double hi, double ja, double yy)
{
    printf("%-44s %8.0f %9.0f %8.0f  %s\n", what, hi, ja, yy, unit);
}

int main(int argc, char **argv)
{
    cmp_messages hi, ja, yy;
    int i;

    printf("%-44s %8s %9s %8s\n", "", "hijson", "jansson", "yyjson");
    printf("%-44s %8s %9s %8s\n", "version", hijson_version(), JANSSON_VERSION, YYJSON_VERSION_STRING);
    hijson_messages(&hi);
    jansson_messages(&ja);
    yyjson_messages(&yy);
    row("build a reply of 250 bytes from fields", "ns", hi.build * 1e9, ja.build * 1e9, yy.build * 1e9);
    row("parse a request of 239 bytes, read 6 fields", "ns", hi.read * 1e9, ja.read * 1e9, yy.read * 1e9);
    row("parse 250 bytes, change a field, write back", "ns", hi.forward * 1e9, ja.forward * 1e9,
        yy.forward * 1e9);

    for (i = 1; i < argc; i++) {
        const char *name = strrchr(argv[i], '/');
        cmp_file fh, fj, fy;
        char label[64];
        size_t len;
        char *text = read_file(argv[i], &len);

        name = name != NULL ? name + 1 : argv[i];
        if (text == NULL || hijson_file(text, len, &fh) != 0 || jansson_file(text, len, &fj) != 0 ||
            yyjson_file(text, len, &fy) != 0) {
            printf("%s: cannot be read, or is not JSON for one of the three\n", name);
            free(text);
            continue;
        }
        snprintf(label, sizeof(label), "%.28s, parse", name);
        row(label, "MB/s", (double)len / fh.parse / 1e6, (double)len / fj.parse / 1e6,
            (double)len / fy.parse / 1e6);
        snprintf(label, sizeof(label), "%.28s, write back", name);
        row(label, "MB/s", (double)fh.written / fh.write / 1e6, (double)fj.written / fj.write / 1e6,
            (double)fy.written / fy.write / 1e6);
        free(text);
    }
    return 0;
}
