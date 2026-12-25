/*
 * Out-of-memory tests: hijson.c is compiled into this file with an
 * allocator that fails at a chosen call. Every operation is repeated with
 * the failure moved one allocation later, until it succeeds. Each failed
 * attempt must report JSON_ERR_NOMEM and leak nothing.
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long fail_after = -1;    /* allocations left before one fails, -1: never */
static long live;               /* blocks currently allocated */

static int should_fail(void)
{
    if (fail_after < 0)
        return 0;
    return fail_after-- == 0;
}

static void *oom_malloc(size_t n)
{
    void *p = should_fail() ? NULL : malloc(n ? n : 1);
    if (p != NULL)
        live++;
    return p;
}

static void *oom_realloc(void *old, size_t n)
{
    void *p;

    if (should_fail())
        return NULL;
    p = realloc(old, n ? n : 1);
    if (p != NULL && old == NULL)
        live++;
    return p;
}

static void oom_free(void *p)
{
    if (p != NULL)
        live--;
    free(p);
}

#define JSON_MALLOC  oom_malloc
#define JSON_REALLOC oom_realloc
#define JSON_FREE    oom_free

#include "../hijson.c"

static int failures;

#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            failures++;                                                     \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                   \
    } while (0)

/* A text that exercises every allocation the parser can make. */
static char *make_text(size_t *len)
{
    size_t cap = 1 << 16, n = 0, i;
    char *text = malloc(cap);

    n += (size_t)sprintf(text + n, "{\"long\": 0.");
    for (i = 0; i < 100; i++)       /* longer than the on-stack number buffer */
        text[n++] = (char)('1' + i % 9);
    n += (size_t)sprintf(text + n, ", \"items\": [");
    for (i = 0; i < 300; i++)       /* makes the value arrays grow */
        n += (size_t)sprintf(text + n, "%s{\"k\\n\": [%zu, \"v\", null]}", i ? "," : "", i);
    n += (size_t)sprintf(text + n, "]}");
    *len = n;
    return text;
}

typedef json_val *(*parse_fn)(const char *text, size_t len, json_err *err);

static json_val *parse_copy(const char *text, size_t len, json_err *err)
{
    return json_parse(text, len, 0, err);
}

static json_val *parse_raw(const char *text, size_t len, json_err *err)
{
    return json_parse(text, len, JSON_PARSE_NUM_RAW, err);
}

static char scratch[1 << 16];

static json_val *parse_inplace(const char *text, size_t len, json_err *err)
{
    memcpy(scratch, text, len);
    scratch[len] = '\0';
    return json_parse_inplace(scratch, len, 0, err);
}

/* a raw number that is the whole text */
static json_val *parse_inplace_raw_number(const char *text, size_t len, json_err *err)
{
    (void)text;
    (void)len;
    memcpy(scratch, "123.456", 8);
    return json_parse_inplace(scratch, 7, JSON_PARSE_NUM_RAW, err);
}

static const char *file_path = "/tmp/hijson_oom.json";

static json_val *parse_file(const char *text, size_t len, json_err *err)
{
    (void)text;
    (void)len;
    return json_parse_file(file_path, 0, err);
}

static void run_parse(const char *name, parse_fn fn, const char *text, size_t len)
{
    long n;

    for (n = 0; n < 1000; n++) {
        json_err err;
        json_val *doc;
        int failed;

        fail_after = n;
        doc = fn(text, len, &err);
        failed = fail_after < 0;        /* the failure was reached */
        fail_after = -1;
        if (doc != NULL) {
            CHECK(err.code == JSON_OK);
            json_free(doc);
            CHECK(live == 0);
            if (failed)
                continue;       /* an allocation the library can do without */
            printf("%-24s ok after %ld failed allocations\n", name, n);
            return;
        }
        CHECK(err.code == JSON_ERR_NOMEM);
        CHECK(live == 0);
    }
    CHECK(!"never succeeded");
}

static void build(json_writer *w)
{
    int i;

    json_begin_arr(w);
    for (i = 0; i < 400; i++) {
        json_begin_obj(w);
        json_put_key(w, "name");
        json_put_str(w, "a string with \"escapes\"\n and \xe4\xb8\xad");
        json_put_key(w, "n");
        json_put_real(w, i / 3.0);
        json_end_obj(w);
    }
    json_end_arr(w);
}

static void run_writer(uint32_t flags)
{
    long n;

    for (n = 0; n < 1000; n++) {
        json_writer w;
        const char *text;

        fail_after = n;
        json_writer_init(&w, flags);
        build(&w);
        text = json_writer_data(&w, NULL);
        fail_after = -1;
        if (text != NULL) {
            json_val *doc = json_parse(text, strlen(text), 0, NULL);
            CHECK(json_arr_size(doc) == 400);
            json_free(doc);
            json_writer_clear(&w);
            CHECK(live == 0);
            printf("%-24s ok after %ld failed allocations\n", "writer", n);
            return;
        }
        CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
        json_writer_clear(&w);
        CHECK(live == 0);
    }
    CHECK(!"never succeeded");
}

/* A writer set up with json_writer_init_buf() never allocates: it must work
 * even when every allocation fails. */
static void run_fixed_writer(void)
{
    static char buf[1 << 16];
    json_writer w;
    const char *text;

    fail_after = 0;
    json_writer_init_buf(&w, buf, sizeof(buf), JSON_WRITE_PRETTY);
    build(&w);
    text = json_writer_data(&w, NULL);
    CHECK(text == buf && json_writer_error(&w) == JSON_OK);
    CHECK(fail_after == 0);     /* no allocation was even tried */
    json_writer_clear(&w);
    fail_after = -1;
    CHECK(live == 0);
    printf("%-24s ok without any allocation\n", "fixed writer");
}

int main(void)
{
    size_t len;
    char *text = make_text(&len);
    FILE *fp = fopen(file_path, "wb");

    fwrite(text, 1, len, fp);
    fclose(fp);

    run_parse("json_parse", parse_copy, text, len);
    run_parse("json_parse raw", parse_raw, text, len);
    run_parse("json_parse_inplace", parse_inplace, text, len);
    run_parse("inplace raw number", parse_inplace_raw_number, text, len);
    run_parse("json_parse_file", parse_file, text, len);
    run_writer(0);
    run_writer(JSON_WRITE_PRETTY | JSON_WRITE_ESCAPE_UNICODE);
    run_fixed_writer();

    remove(file_path);
    free(text);
    printf("%s\n", failures ? "FAILED" : "all out-of-memory paths ok");
    return failures != 0;
}
