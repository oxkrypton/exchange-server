/*
 * Fuzz harness for hijson.
 *
 * With libFuzzer:
 *     clang -g -O1 -fsanitize=fuzzer,address,undefined -I. hijson.c tests/fuzz.c -o fuzz
 *     ./fuzz corpus/
 *
 * Without it, a built-in mutator drives the same harness:
 *     cc -g -O1 -fsanitize=address,undefined -DFUZZ_STANDALONE -I. hijson.c tests/fuzz.c -o fuzz
 *     ./fuzz <iterations> <seed> <corpus files...>
 *
 * The harness aborts on any broken invariant:
 *   - the three ways to parse a text agree on accepting it
 *   - every string and raw number is NUL-terminated at its length
 *   - every key of an object can be looked up, and a lookup returns the
 *     first member with that key, with or without an index on the object
 *   - whatever was parsed can be written, and the written text parses
 *     back to the same text again, in every output mode
 *   - writing a parsed value in one call gives the same text as writing
 *     it one call at a time
 *   - when the writer reports success, its output is valid JSON
 */

#include "hijson.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENSURE(cond)                                                        \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "invariant failed: %s (%s:%d)\n", #cond, __FILE__, __LINE__); \
            abort();                                                        \
        }                                                                   \
    } while (0)

/* json_obj_key() returns a C string, so a key containing \u0000 cannot be
 * looked up by what it returns. Set when the input may hold such a key. */
static bool nul_in_keys;

/* What a lookup has to return: the value of the first member of `obj` with
 * this key, found here without the library's help. */
static const json_val *first_with_key(const json_val *obj, const char *key, size_t len)
{
    size_t i;

    for (i = 0; i < json_obj_size(obj); i++) {
        const json_val *k = json_obj_val(obj, i) - 1;   /* the key is the value before */

        if (json_get_len(k) == len && memcmp(json_get_str(k), key, len) == 0)
            return k + 1;
    }
    return NULL;
}

/* Touch everything reachable from `v`. */
static void walk(const json_val *v)
{
    size_t i, n, klen;
    const char *k;
    const json_val *child;

    switch (json_get_type(v)) {
    case JSON_TYPE_NULL:
        ENSURE(json_is_null(v));
        break;
    case JSON_TYPE_BOOL:
        ENSURE(json_is_bool(v));
        (void)json_get_bool(v);
        break;
    case JSON_TYPE_NUM:
        ENSURE(json_is_num(v));
        if (json_get_str(v) != NULL) {      /* raw */
            ENSURE(!json_is_int(v) && !json_is_uint(v) && !json_is_real(v));
            ENSURE(strlen(json_get_str(v)) == json_get_len(v) && json_get_len(v) > 0);
        } else {
            ENSURE(json_is_int(v) || json_is_uint(v) || json_is_real(v));
            ENSURE(json_get_real(v) == json_get_real(v));   /* never NaN */
            (void)json_get_int(v);
            (void)json_get_uint(v);
        }
        break;
    case JSON_TYPE_STR:
        ENSURE(json_is_str(v));
        ENSURE(json_get_str(v)[json_get_len(v)] == '\0');
        ENSURE(memchr(json_get_str(v), 0, json_get_len(v)) != NULL ||
               strlen(json_get_str(v)) == json_get_len(v));
        break;
    case JSON_TYPE_ARR:
        n = json_arr_size(v);
        ENSURE(json_arr_get(v, n) == NULL);
        json_arr_foreach(v, i, child)
            walk(child);
        ENSURE(i == n);
        break;
    case JSON_TYPE_OBJ:
        n = json_obj_size(v);
        ENSURE(json_obj_key(v, n) == NULL && json_obj_val(v, n) == NULL);
        json_obj_foreach(v, i, k, child) {
            ENSURE(k != NULL && json_obj_val(v, i) == child);
            ENSURE(nul_in_keys || json_obj_get(v, k) != NULL);
            /* the first member with the key, and the same for a key cut
             * short, which is there or not */
            klen = json_get_len(child - 1);
            ENSURE(json_obj_getn(v, k, klen) == first_with_key(v, k, klen));
            if (klen > 0)
                ENSURE(json_obj_getn(v, k, klen - 1) == first_with_key(v, k, klen - 1));
            walk(child);
        }
        ENSURE(i == n);
        break;
    }
}

/* Write `v` one call at a time, the way a program would: see below. */
static void write_by_calls(json_writer *w, const json_val *v, bool members);

/* The member `key`: `v` of an object, in one call where there is a function
 * for it. A key with a NUL in it cannot be given to one. */
static void write_member(json_writer *w, const char *key, size_t key_len, const json_val *v)
{
    const json_val *child;
    const char *k;
    size_t i;

    if (strlen(key) != key_len) {
        json_put_keyn(w, key, key_len);
        write_by_calls(w, v, true);
        return;
    }
    switch (json_get_type(v)) {
    case JSON_TYPE_NULL:
        json_add_null(w, key);
        break;
    case JSON_TYPE_BOOL:
        json_add_bool(w, key, json_get_bool(v));
        break;
    case JSON_TYPE_NUM:
        if (json_get_str(v) != NULL)
            json_add_raw(w, key, json_get_str(v), json_get_len(v));
        else if (json_is_int(v))
            json_add_int(w, key, json_get_int(v));
        else if (json_is_uint(v))
            json_add_uint(w, key, json_get_uint(v));
        else
            json_add_real(w, key, json_get_real(v));
        break;
    case JSON_TYPE_STR:
        if (strlen(json_get_str(v)) == json_get_len(v))
            json_add_str(w, key, json_get_str(v));
        else
            json_add_strn(w, key, json_get_str(v), json_get_len(v));
        break;
    case JSON_TYPE_ARR:
        json_add_arr(w, key);
        json_arr_foreach(v, i, child)
            write_by_calls(w, child, true);
        json_end_arr(w);
        break;
    case JSON_TYPE_OBJ:
        json_add_obj(w, key);
        json_obj_foreach(v, i, k, child)
            write_member(w, k, json_get_len(child - 1), child);
        json_end_obj(w);
        break;
    }
}

/* Write `v` with one call for each value and each key, or, with `members`,
 * with one call for each member of an object. */
static void write_by_calls(json_writer *w, const json_val *v, bool members)
{
    const json_val *child;
    const char *k;
    size_t i;

    switch (json_get_type(v)) {
    case JSON_TYPE_NULL:
        json_put_null(w);
        break;
    case JSON_TYPE_BOOL:
        json_put_bool(w, json_get_bool(v));
        break;
    case JSON_TYPE_NUM:
        if (json_get_str(v) != NULL)
            json_put_raw(w, json_get_str(v), json_get_len(v));
        else if (json_is_int(v))
            json_put_int(w, json_get_int(v));
        else if (json_is_uint(v))
            json_put_uint(w, json_get_uint(v));
        else
            json_put_real(w, json_get_real(v));
        break;
    case JSON_TYPE_STR:
        if (members && strlen(json_get_str(v)) == json_get_len(v))
            json_put_str(w, json_get_str(v));
        else
            json_put_strn(w, json_get_str(v), json_get_len(v));
        break;
    case JSON_TYPE_ARR:
        json_begin_arr(w);
        json_arr_foreach(v, i, child)
            write_by_calls(w, child, members);
        json_end_arr(w);
        break;
    case JSON_TYPE_OBJ:
        json_begin_obj(w);
        json_obj_foreach(v, i, k, child) {
            if (members) {
                write_member(w, k, json_get_len(child - 1), child);
            } else {
                json_put_keyn(w, k, json_get_len(child - 1));   /* the key is the value before */
                write_by_calls(w, child, false);
            }
        }
        json_end_obj(w);
        break;
    }
}

/* Write `v`; the result must be valid. Returns a malloc'ed copy. */
static char *write_val(const json_val *v, uint32_t wflags, size_t *len)
{
    json_writer own;
    json_writer *w = &own;
    const char *text;
    char *copy;
    size_t n;

    json_writer_init(w, wflags);
    json_put_val(w, v);
    text = json_writer_data(w, len);
    ENSURE(text != NULL && json_writer_error(w) == JSON_OK);
    ENSURE(strlen(text) == *len);
    copy = malloc(*len + 1);
    memcpy(copy, text, *len + 1);

    /* the same text comes out of single calls, and of a call for each member */
    json_writer_reset(w);
    write_by_calls(w, v, false);
    text = json_writer_data(w, &n);
    ENSURE(text != NULL && n == *len && memcmp(text, copy, n) == 0);
    json_writer_reset(w);
    write_by_calls(w, v, true);
    text = json_writer_data(w, &n);
    ENSURE(text != NULL && n == *len && memcmp(text, copy, n) == 0);
    json_writer_clear(w);
    return copy;
}

/* The text written from `doc` must parse back to exactly the same text. */
static void check_stable(const json_val *doc, uint32_t pflags)
{
    static const uint32_t modes[] = {0, JSON_WRITE_PRETTY, JSON_WRITE_ESCAPE_UNICODE,
                                     JSON_WRITE_PRETTY | JSON_WRITE_ESCAPE_UNICODE};
    size_t len, len2, i;
    char *compact = write_val(doc, 0, &len);

    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        size_t n;
        char *text = write_val(doc, modes[i], &n);
        json_val *again = json_parse(text, n, pflags, NULL);
        char *back;

        ENSURE(again != NULL);
        walk(again);
        back = write_val(again, 0, &len2);
        ENSURE(len == len2 && memcmp(compact, back, len) == 0);
        free(back);
        free(text);
        json_free(again);
    }
    free(compact);
}

static void fuzz_parser(const uint8_t *data, size_t size)
{
    /* copies that stop right after the terminating NUL, so that reading
     * past it is caught */
    char *a = malloc(size + 1);
    char *b = malloc(size + 1);
    json_err err, err_raw, err_copy;
    json_val *doc, *raw, *copy;
    size_t i;

    nul_in_keys = false;
    for (i = 0; i + 6 <= size; i++) {
        if (memcmp(data + i, "\\u0000", 6) == 0)
            nul_in_keys = true;
    }
    a[size] = b[size] = '\0';
    memcpy(a, data, size);
    memcpy(b, data, size);
    doc = json_parse_inplace(a, size, 0, &err);
    raw = json_parse_inplace(b, size, JSON_PARSE_NUM_RAW, &err_raw);
    copy = json_parse((const char *)data, size, 0, &err_copy);

    ENSURE((doc == NULL) == (copy == NULL));
    ENSURE(err.code == err_copy.code && err.pos == err_copy.pos && err.line == err_copy.line);
    ENSURE((doc != NULL) == (err.code == JSON_OK));
    ENSURE(err.msg != NULL && err_raw.msg != NULL);
    if (doc == NULL)
        ENSURE(err.pos <= size && err.line >= 1 && err.col >= 1);
    /* raw mode accepts the same texts, plus numbers too large for a double */
    if (doc != NULL)
        ENSURE(raw != NULL);
    else if (raw != NULL)
        ENSURE(err.code == JSON_ERR_NUMBER);

    if (doc != NULL) {
        walk(doc);
        walk(copy);
        check_stable(doc, 0);
        check_stable(copy, 0);
    }
    if (raw != NULL) {
        walk(raw);
        check_stable(raw, JSON_PARSE_NUM_RAW);
    }
    json_free(doc);
    json_free(raw);
    json_free(copy);
    free(a);
    free(b);
}

/* Drive the writer with a sequence of calls decoded from the input. If it
 * reports success, the output must be valid JSON. */
static void fuzz_writer(const uint8_t *data, size_t size)
{
    /* half of the time into a buffer of exactly `room` bytes, so that
     * writing past it is caught */
    size_t room = size > 1 && (data[0] & 4) ? data[1] * 3u : 0;
    char *fixed = room ? malloc(room) : NULL;
    json_writer own;
    json_writer *w = &own;
    size_t i = 1;
    size_t len = 0;
    const char *text;

    if (fixed != NULL)
        json_writer_init_buf(w, fixed, room, data[0] & 3);
    else
        json_writer_init(w, size > 0 ? data[0] & 3 : 0);

    while (i < size) {
        uint8_t op = data[i++];
        size_t n = i < size ? data[i] % 9 : 0;
        const char *arg = (const char *)data + i;

        if (n > size - i)
            n = size - i;
        switch (op % 16) {
        case 0:  json_begin_obj(w); break;
        case 1:  json_end_obj(w); break;
        case 2:  json_begin_arr(w); break;
        case 3:  json_end_arr(w); break;
        case 4:  json_put_keyn(w, arg, n); i += n; break;
        case 5:  json_put_strn(w, arg, n); i += n; break;
        case 6:  json_put_null(w); break;
        case 7:  json_put_bool(w, n & 1); break;
        case 8:  json_put_int(w, (int64_t)(((uint64_t)n << 60) - op)); break;
        case 9:  json_put_uint(w, (uint64_t)op << (n * 7)); break;
        case 10: json_put_real(w, (double)(int8_t)op / (double)(n * n * n + 1)); break;
        case 11: json_put_raw(w, "-1.50", 5); break;
        case 12: json_add_int(w, "n", (int64_t)op - 128); break;
        case 13: json_add_strn(w, "s", arg, n); i += n; break;
        case 14: json_add_obj(w, "o"); break;
        case 15: json_add_arr(w, "a"); break;
        }
    }
    text = json_writer_data(w, &len);
    if (text != NULL) {
        json_val *doc = json_parse(text, len, 0, NULL);
        ENSURE(doc != NULL);
        ENSURE(fixed == NULL || (text == fixed && len < room));
        nul_in_keys = true;     /* keys are arbitrary bytes here */
        walk(doc);
        json_free(doc);
    } else {
        ENSURE(json_writer_error(w) != JSON_OK);
        ENSURE(fixed != NULL || json_writer_error(w) != JSON_ERR_NOSPACE);
    }
    json_writer_clear(w);
    free(fixed);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    fuzz_parser(data, size);
    fuzz_writer(data, size);
    return 0;
}

#ifdef FUZZ_STANDALONE

#define MAX_INPUT 4096

static uint64_t rng_state;

static uint64_t rng(void)
{
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return rng_state * 0x2545f4914f6cdd1dull;
}

static size_t below(size_t n)
{
    return n ? (size_t)(rng() % n) : 0;
}

typedef struct {
    uint8_t *data;
    size_t   len;
} input;

/* Fragments that steer mutations towards interesting JSON. */
static const char *const tokens[] = {
    "{", "}", "[", "]", ",", ":", "\"", "\\", "\\u", "\\ud83d", "\\ude00", "\\u0000", "\\n",
    "null", "true", "false", "0", "-", "-0", "1e", "e+", ".", "1.5", "1e400", "1e-400",
    "18446744073709551615", "18446744073709551616", "-9223372036854775808", "9007199254740993",
    "0.1", "123456789012345678901234567890", " ", "\n", "\t", "\r\n", "\"k\":", "[]", "{}",
    "\"\"", "\xc3\xa9", "\xe4\xb8\xad", "\xf0\x9f\x98\x80", "\xc0", "\xed\xa0\x80", "\xff",
    "\x00", "\x1f", "\x7f", "[[[[", "]]]]", "{\"a\":{\"a\":", "/*", "//"
};

static size_t mutate(uint8_t *buf, size_t len, const input *corpus, size_t ncorpus)
{
    size_t pos, n, i;
    const input *other;
    const char *tok;
    int rounds = 1 + (int)below(4);

    while (rounds-- > 0) {
        switch (below(9)) {
        case 0:     /* flip a bit */
            if (len > 0)
                buf[below(len)] ^= (uint8_t)(1u << below(8));
            break;
        case 1:     /* set a byte */
            if (len > 0)
                buf[below(len)] = (uint8_t)rng();
            break;
        case 2:     /* delete a range */
            if (len > 0) {
                pos = below(len);
                n = 1 + below(len - pos < 16 ? len - pos : 16);
                memmove(buf + pos, buf + pos + n, len - pos - n);
                len -= n;
            }
            break;
        case 3:     /* insert a token */
        case 4:
            tok = tokens[below(sizeof(tokens) / sizeof(tokens[0]))];
            n = tok[0] ? strlen(tok) : 1;
            if (len + n <= MAX_INPUT) {
                pos = below(len + 1);
                memmove(buf + pos + n, buf + pos, len - pos);
                memcpy(buf + pos, tok, n);
                len += n;
            }
            break;
        case 5:     /* duplicate a range */
            if (len > 0) {
                pos = below(len);
                n = 1 + below(len - pos < 32 ? len - pos : 32);
                if (len + n <= MAX_INPUT) {
                    memmove(buf + pos + n, buf + pos, len - pos);
                    len += n;
                }
            }
            break;
        case 6:     /* splice in a piece of another input */
            other = &corpus[below(ncorpus)];
            if (other->len > 0) {
                size_t from = below(other->len);
                n = 1 + below(other->len - from < 64 ? other->len - from : 64);
                if (len + n <= MAX_INPUT) {
                    pos = below(len + 1);
                    memmove(buf + pos + n, buf + pos, len - pos);
                    memcpy(buf + pos, other->data + from, n);
                    len += n;
                }
            }
            break;
        case 7:     /* truncate */
            len = below(len + 1);
            break;
        case 8:     /* overwrite a digit run with other digits */
            for (i = below(len + 1); i < len && buf[i] >= '0' && buf[i] <= '9'; i++)
                buf[i] = (uint8_t)('0' + below(10));
            break;
        }
    }
    return len;
}

int main(int argc, char **argv)
{
    static uint8_t buf[MAX_INPUT * 2];
    long iterations, it;
    input *corpus;
    size_t ncorpus = 0;
    int i;

    if (argc < 4) {
        fprintf(stderr, "usage: %s <iterations> <seed> <corpus files...>\n", argv[0]);
        return 2;
    }
    iterations = atol(argv[1]);
    rng_state = strtoull(argv[2], NULL, 10) * 0x9e3779b97f4a7c15ull + 1;

    corpus = calloc((size_t)argc, sizeof(*corpus));
    for (i = 3; i < argc; i++) {
        FILE *fp = fopen(argv[i], "rb");
        if (fp == NULL)
            continue;
        corpus[ncorpus].data = malloc(MAX_INPUT);
        corpus[ncorpus].len = fread(corpus[ncorpus].data, 1, MAX_INPUT, fp);
        fclose(fp);
        /* the corpus itself goes through the harness first */
        LLVMFuzzerTestOneInput(corpus[ncorpus].data, corpus[ncorpus].len);
        ncorpus++;
    }
    if (ncorpus == 0) {
        fprintf(stderr, "no corpus\n");
        return 2;
    }

    for (it = 0; it < iterations; it++) {
        const input *seed = &corpus[below(ncorpus)];
        size_t len = seed->len;

        memcpy(buf, seed->data, len);
        len = mutate(buf, len, corpus, ncorpus);
        LLVMFuzzerTestOneInput(buf, len);
    }
    printf("%ld iterations over %zu corpus files: ok\n", iterations, ncorpus);
    for (i = 0; i < (int)ncorpus; i++)
        free(corpus[i].data);
    free(corpus);
    return 0;
}

#endif /* FUZZ_STANDALONE */
