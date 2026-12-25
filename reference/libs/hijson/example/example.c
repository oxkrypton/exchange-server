/*
 * A tour of hijson: answer a request, keep numbers as text, write into a
 * buffer of our own, use files.
 *
 *     make example
 *     ./build/example
 */

#include "hijson.h"

#include <stdio.h>
#include <string.h>

static void print(json_writer *w)
{
    const char *text = json_writer_data(w, NULL);

    if (text != NULL)
        puts(text);
    else
        printf("writer error %d\n", json_writer_error(w));
}

/*
 * Reading and writing together: answer one JSON-RPC style request that
 * asks for the sum of its params. The reply is left in `w`.
 */
static void handle_request(json_writer *w, const char *text)
{
    json_err err;
    json_val *root = json_parse(text, strlen(text), 0, &err);
    const json_val *params = json_obj_get(root, "params");
    const char *method = json_get_str(json_obj_get(root, "method"));
    const char *problem = NULL;
    const json_val *v;
    double sum = 0;
    size_t i;

    /* Every query accepts NULL and answers NULL, 0 or false for a value
     * that is missing or of another type. So the lookups above were safe
     * even if parsing failed, and only what matters is checked here. */
    if (root == NULL) {
        problem = err.msg;
    } else if (method == NULL || strcmp(method, "sum") != 0) {
        problem = "unknown method";
    } else if (!json_is_arr(params)) {
        problem = "params must be an array";
    } else {
        json_arr_foreach(params, i, v) {
            if (!json_is_num(v))
                problem = "params must be numbers";
            sum += json_get_real(v);
        }
    }

    json_writer_reset(w);
    json_begin_obj(w);
    json_add_val(w, "id", json_obj_get(root, "id"));    /* copied as it is, null if there is none */
    if (problem == NULL) {
        json_add_real(w, "result", sum);
    } else {
        json_add_obj(w, "error");
        json_add_str(w, "message", problem);
        if (root == NULL) {
            json_add_uint(w, "line", err.line);
            json_add_uint(w, "col", err.col);
        }
        json_end_obj(w);
    }
    json_end_obj(w);

    /* Frees every value and string of the request. The reply holds its
     * own copy of the id. */
    json_free(root);
}

/*
 * Numbers as text: with JSON_PARSE_NUM_RAW nothing is converted, so
 * nothing is rounded on the way through.
 */
static void raw_numbers(json_writer *w)
{
    const char *text = "{\"price\": 1.10, \"volume\": 123456789012345678901234567890}";
    json_val *root = json_parse(text, strlen(text), JSON_PARSE_NUM_RAW, NULL);

    printf("price as text: %s\n", json_get_str(json_obj_get(root, "price")));

    json_writer_reset(w);
    json_put_val(w, root);
    print(w);
    json_free(root);
}

/*
 * A writer on the stack that writes into memory of ours. Nothing is
 * allocated, so there is nothing to free.
 */
static void fixed_buffer(void)
{
    char buf[64];
    json_writer w;
    int i;

    json_writer_init_buf(&w, buf, sizeof(buf), 0);
    json_begin_obj(&w);
    json_add_str(&w, "status", "ok");
    json_add_int(&w, "count", 3);
    json_end_obj(&w);
    print(&w);      /* the text is in `buf` */

    /* Text that does not fit is an error. The buffer is never overrun. */
    json_writer_reset(&w);
    json_begin_arr(&w);
    for (i = 0; i < 100; i++)
        json_put_int(&w, i);
    json_end_arr(&w);
    if (json_writer_error(&w) == JSON_ERR_NOSPACE)
        printf("100 numbers do not fit in %zu bytes\n", sizeof(buf));
}

static const char *type_name(const json_val *v)
{
    switch (json_get_type(v)) {
    case JSON_TYPE_NULL: return "null";
    case JSON_TYPE_BOOL: return "bool";
    case JSON_TYPE_NUM:  return json_is_real(v) ? "real" : "integer";
    case JSON_TYPE_STR:  return "string";
    case JSON_TYPE_ARR:  return "array";
    case JSON_TYPE_OBJ:  return "object";
    }
    return "?";
}

/* Files: save a configuration, load it again and walk through it. */
static void config_file(const char *path)
{
    json_writer own;
    json_writer *w = &own;
    json_err err;
    json_val *root;
    const json_val *v;
    const char *key;
    const char *listen = NULL;
    const char *peer = "none";
    int64_t workers = 1;        /* what is used when the file does not say */
    int64_t backlog = 128;
    size_t i;

    json_writer_init(w, JSON_WRITE_PRETTY);
    json_begin_obj(w);
    json_add_str(w, "listen", "0.0.0.0:8080");
    json_add_int(w, "workers", 4);
    json_add_real(w, "timeout", 1.5);
    json_add_bool(w, "debug", false);
    json_add_arr(w, "peers");       /* the key, and the start of the array */
    json_put_str(w, "10.0.0.1");    /* items of an array have no key */
    json_put_str(w, "10.0.0.2");
    json_end_arr(w);
    json_end_obj(w);

    /* One check covers every call above: errors stick to the writer. */
    if (json_writer_to_file(w, path) < 0) {
        printf("cannot write %s (writer error %d)\n", path, json_writer_error(w));
        json_writer_clear(w);
        return;
    }
    print(w);
    json_writer_clear(w);

    root = json_parse_file(path, 0, &err);
    if (root == NULL) {
        printf("%s:%zu:%zu: %s\n", path, err.line, err.col, err.msg);
        return;
    }

    /* A member or an item is read and checked in one call. One that is
     * missing, or of another type, leaves the variable as it was. */
    if (json_obj_get_str(root, "listen", &listen) < 0)
        printf("%s: \"listen\" is required\n", path);
    json_obj_get_int(root, "workers", &workers);
    json_obj_get_int(root, "backlog", &backlog);    /* not in the file: stays 128 */
    json_arr_get_str(json_obj_get(root, "peers"), 1, &peer);    /* an item, by position */
    printf("listen = %s, workers = %lld, backlog = %lld, second peer = %s\n",
           listen != NULL ? listen : "?", (long long)workers, (long long)backlog, peer);
    json_obj_foreach(root, i, key, v)
        printf("  %-8s %s\n", key, type_name(v));
    json_free(root);
    remove(path);
}

int main(void)
{
    json_writer w;      /* one writer serves every reply: its buffer is kept */

    json_writer_init(&w, 0);
    handle_request(&w, "{\"id\": 1, \"method\": \"sum\", \"params\": [1, 2.5, 4]}");
    print(&w);
    handle_request(&w, "{\"id\": \"abc\", \"method\": \"sum\", \"params\": [1, \"two\"]}");
    print(&w);
    handle_request(&w, "{\"id\": 3, \"method\": \"sum\", \"params\": [1, 2,}");
    print(&w);

    raw_numbers(&w);
    json_writer_clear(&w);

    fixed_buffer();

    config_file("/tmp/hijson_example.json");
    return 0;
}
