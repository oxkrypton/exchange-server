/*
 * hijson unit tests. Build and run with `make test`.
 */

#include "hijson.h"

#include <errno.h>
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int failures;

#define CHECK(cond)                                                         \
    do {                                                                    \
        checks++;                                                           \
        if (!(cond)) {                                                      \
            failures++;                                                     \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                   \
    } while (0)

#define CHECK_STR(got, want)                                                \
    do {                                                                    \
        const char *got_ = (got);                                           \
        checks++;                                                           \
        if (got_ == NULL || strcmp(got_, (want)) != 0) {                    \
            failures++;                                                     \
            printf("FAIL %s:%d: got [%s] want [%s]\n", __FILE__, __LINE__,  \
                   got_ ? got_ : "(null)", (want));                         \
        }                                                                   \
    } while (0)

/* Many tests hold their writer by pointer. These two put one on the heap
 * with the functions a program has: json_writer_init() and _clear(). */
static json_writer *new_writer(uint32_t flags)
{
    json_writer *w = malloc(sizeof(*w));

    json_writer_init(w, flags);
    return w;
}

static void free_writer(json_writer *w)
{
    json_writer_clear(w);
    free(w);
}

static json_val *parse(const char *text)
{
    return json_parse(text, strlen(text), 0, NULL);
}

/* Parse must fail with `code`. */
static void expect_fail_n(const char *text, size_t len, int code, int line)
{
    json_err err;
    json_val *doc = json_parse(text, len, 0, &err);

    checks++;
    if (doc != NULL || err.code != code || err.msg == NULL) {
        failures++;
        printf("FAIL %s:%d: [%s] expected error %d, got %d\n", __FILE__, line, text, code,
               doc ? 0 : err.code);
    }
    json_free(doc);
}

#define EXPECT_FAIL(text, code) expect_fail_n((text), strlen(text), (code), __LINE__)

/* The text of a finished writer, or "<error N>". */
static const char *text_of(json_writer *w)
{
    static char msg[32];
    const char *s = json_writer_data(w, NULL);

    if (s != NULL)
        return s;
    snprintf(msg, sizeof(msg), "<error %d>", json_writer_error(w));
    return msg;
}

/* Parse `in` and write it back. */
static void check_roundtrip(const char *in, uint32_t pflags, uint32_t wflags, const char *want,
                            int line)
{
    json_err err;
    json_val *doc = json_parse(in, strlen(in), pflags, &err);
    json_writer *w = new_writer(wflags);
    const char *got;

    json_put_val(w, doc);
    got = doc ? text_of(w) : err.msg;
    checks++;
    if (strcmp(got, want) != 0) {
        failures++;
        printf("FAIL %s:%d: [%s] -> [%s], want [%s]\n", __FILE__, line, in, got, want);
    }
    free_writer(w);
    json_free(doc);
}

#define ROUNDTRIP(in, want) check_roundtrip((in), 0, 0, (want), __LINE__)

/* ---------------------------------------------------------------------- */

static void test_scalars(void)
{
    json_val *doc;
    const json_val *v;
    json_err err;

    doc = parse("null");
    v = doc;
    CHECK(json_is_null(v) && json_get_type(v) == JSON_TYPE_NULL);
    CHECK(!json_is_bool(v) && !json_is_num(v) && !json_is_str(v));
    json_free(doc);

    doc = parse(" true ");
    v = doc;
    CHECK(json_is_bool(v) && json_get_bool(v) && json_get_type(v) == JSON_TYPE_BOOL);
    json_free(doc);

    doc = parse("\t\r\nfalse\n");
    v = doc;
    CHECK(json_is_bool(v) && !json_get_bool(v));
    json_free(doc);

    EXPECT_FAIL("", JSON_ERR_SYNTAX);
    EXPECT_FAIL("   ", JSON_ERR_SYNTAX);
    EXPECT_FAIL("nul", JSON_ERR_SYNTAX);
    EXPECT_FAIL("nulll", JSON_ERR_SYNTAX);
    EXPECT_FAIL("True", JSON_ERR_SYNTAX);
    EXPECT_FAIL("true false", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\xef\xbb\xbf{}", JSON_ERR_SYNTAX);    /* BOM */
    expect_fail_n("null\0", 5, JSON_ERR_SYNTAX, __LINE__);
    CHECK(json_parse(NULL, 0, 0, NULL) == NULL);
    /* No text at all is an empty text. No text of some length is a mistake
     * of the caller, such as the result of a writer that failed. */
    CHECK(json_parse(NULL, 0, 0, &err) == NULL && err.code == JSON_ERR_SYNTAX);
    CHECK(json_parse(NULL, 5, 0, &err) == NULL && err.code == JSON_ERR_USAGE && err.msg != NULL);
    CHECK(json_parse(NULL, 5, 0, NULL) == NULL);
}

static void check_int(const char *text, int64_t want, int line)
{
    json_val *doc = parse(text);
    const json_val *v = doc;

    checks++;
    if (!json_is_num(v) || !json_is_int(v) || json_is_real(v) || json_get_int(v) != want ||
        json_get_real(v) != (double)want || json_is_uint(v) != (want >= 0)) {
        failures++;
        printf("FAIL %s:%d: integer [%s]\n", __FILE__, line, text);
    }
    json_free(doc);
}

static void check_real(const char *text, double want, int line)
{
    json_val *doc = parse(text);
    const json_val *v = doc;
    double got = json_get_real(v);

    checks++;
    if (!json_is_num(v) || !json_is_real(v) || json_is_int(v) || json_is_uint(v) ||
        memcmp(&got, &want, sizeof(got)) != 0 || json_get_int(v) != 0) {
        failures++;
        printf("FAIL %s:%d: real [%s] got %.17g want %.17g\n", __FILE__, line, text, got, want);
    }
    json_free(doc);
}

#define CHECK_INT(text, want)  check_int((text), (want), __LINE__)
#define CHECK_REAL(text, want) check_real((text), (want), __LINE__)

static void test_numbers(void)
{
    json_val *doc;
    const json_val *v;

    CHECK_INT("0", 0);
    CHECK_INT("-0", 0);
    CHECK_INT("7", 7);
    CHECK_INT("-7", -7);
    CHECK_INT("1234567890", 1234567890);
    CHECK_INT("9223372036854775807", INT64_MAX);
    CHECK_INT("-9223372036854775807", -INT64_MAX);
    CHECK_INT("-9223372036854775808", INT64_MIN);

    /* above INT64_MAX: unsigned only */
    doc = parse("9223372036854775808");
    v = doc;
    CHECK(json_is_uint(v) && !json_is_int(v) && !json_is_real(v));
    CHECK(json_get_uint(v) == (uint64_t)INT64_MAX + 1 && json_get_int(v) == 0);
    CHECK(json_get_real(v) == 9223372036854775808.0);
    json_free(doc);

    doc = parse("18446744073709551615");
    v = doc;
    CHECK(json_is_uint(v) && json_get_uint(v) == UINT64_MAX);
    json_free(doc);

    /* too large for 64 bits: becomes a real */
    CHECK_REAL("18446744073709551616", 18446744073709551616.0);
    CHECK_REAL("-9223372036854775809", -9223372036854775809.0);
    CHECK_REAL("123456789012345678901234567890", 123456789012345678901234567890.0);

    CHECK_REAL("0.0", 0.0);
    CHECK_REAL("-0.0", -0.0);
    CHECK_REAL("1.0", 1.0);
    CHECK_REAL("1.5", 1.5);
    CHECK_REAL("-1.5", -1.5);
    CHECK_REAL("0.1", 0.1);
    CHECK_REAL("3.14159", 3.14159);
    CHECK_REAL("1e2", 100.0);
    CHECK_REAL("1E2", 100.0);
    CHECK_REAL("1e+2", 100.0);
    CHECK_REAL("1e-2", 0.01);
    CHECK_REAL("0e0", 0.0);
    CHECK_REAL("1.25e3", 1250.0);
    CHECK_REAL("1e22", 1e22);
    CHECK_REAL("1e23", 1e23);
    CHECK_REAL("9007199254740992.0", 9007199254740992.0);
    CHECK_REAL("9007199254740993.0", 9007199254740993.0);
    CHECK_REAL("0.30000000000000004", 0.30000000000000004);
    CHECK_REAL("0.1234567890123456789", 0.1234567890123456789);
    CHECK_REAL("-65.613616999999977", -65.613616999999977);
    CHECK_REAL("2.2250738585072014e-308", 2.2250738585072014e-308);
    CHECK_REAL("2.2250738585072011e-308", 2.2250738585072011e-308);
    CHECK_REAL("4.9e-324", 4.9e-324);
    CHECK_REAL("5e-324", 5e-324);
    CHECK_REAL("1.7976931348623157e308", DBL_MAX);
    CHECK_REAL("1e-400", 0.0);
    CHECK_REAL("-1e-400", -0.0);
    CHECK_REAL("0.000000000000000000000000000000000000000000000000000000000000000000000001",
               1e-72);
    CHECK_REAL("100000000000000000000000000000000000000000000000000000000000000000000000.0",
               1e71);
    CHECK_REAL("1e0000000000000000000000000000000000000000000000000000000000000000000002", 100.0);

    EXPECT_FAIL("1e400", JSON_ERR_NUMBER);
    EXPECT_FAIL("-1e400", JSON_ERR_NUMBER);
    EXPECT_FAIL("1e99999999999999999999", JSON_ERR_NUMBER);
    EXPECT_FAIL("-", JSON_ERR_SYNTAX);
    EXPECT_FAIL("+1", JSON_ERR_SYNTAX);
    EXPECT_FAIL("01", JSON_ERR_SYNTAX);
    EXPECT_FAIL("-01", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1.", JSON_ERR_SYNTAX);
    EXPECT_FAIL(".5", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1.e2", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1e", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1e+", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1e1.5", JSON_ERR_SYNTAX);
    EXPECT_FAIL("0x10", JSON_ERR_SYNTAX);
    EXPECT_FAIL("1a", JSON_ERR_SYNTAX);
    EXPECT_FAIL("NaN", JSON_ERR_SYNTAX);
    EXPECT_FAIL("Infinity", JSON_ERR_SYNTAX);
    EXPECT_FAIL("-Infinity", JSON_ERR_SYNTAX);
}

static void check_string(const char *text, const char *want, size_t want_len, int line)
{
    json_val *doc = parse(text);
    const json_val *v = doc;

    checks++;
    if (!json_is_str(v) || json_get_len(v) != want_len ||
        memcmp(json_get_str(v), want, want_len + 1) != 0) {
        failures++;
        printf("FAIL %s:%d: string [%s]\n", __FILE__, line, text);
    }
    json_free(doc);
}

#define CHECK_STRING(text, want) check_string((text), (want), sizeof(want) - 1, __LINE__)

static void test_strings(void)
{
    CHECK_STRING("\"\"", "");
    CHECK_STRING("\"hello\"", "hello");
    CHECK_STRING("\"a b\"", "a b");
    CHECK_STRING("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "\"\\/\b\f\n\r\t");
    CHECK_STRING("\"\\u0041\\u00e9\\u4E2d\"", "A\xc3\xa9\xe4\xb8\xad");
    CHECK_STRING("\"\\ud83d\\ude00\"", "\xf0\x9f\x98\x80");
    CHECK_STRING("\"\\uD83D\\uDE00!\"", "\xf0\x9f\x98\x80!");
    CHECK_STRING("\"a\\u0000b\"", "a\0b");
    CHECK_STRING("\"\\u0000\"", "\0");
    CHECK_STRING("\"\xe4\xb8\xad\xe6\x96\x87\"", "\xe4\xb8\xad\xe6\x96\x87");
    CHECK_STRING("\"\xf0\x9f\x98\x80\"", "\xf0\x9f\x98\x80");
    CHECK_STRING("\"x\\ny\xc3\xa9\\tz\"", "x\ny\xc3\xa9\tz");
    CHECK_STRING("\"\x7f\"", "\x7f");
    CHECK_STRING("\"\\u007f\\u0080\\u07ff\\u0800\\uffff\"",
                 "\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80\xef\xbf\xbf");
    CHECK_STRING("\"\xf4\x8f\xbf\xbf\"", "\xf4\x8f\xbf\xbf");          /* U+10FFFF */

    EXPECT_FAIL("\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"abc", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"abc\\", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"abc\\\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"\\x41\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"\\u12\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"\\u12g4\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"\\ud83d\"", JSON_ERR_SYNTAX);            /* lone high surrogate */
    EXPECT_FAIL("\"\\ude00\"", JSON_ERR_SYNTAX);            /* lone low surrogate */
    EXPECT_FAIL("\"\\ud83d\\u0041\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"\\ud83dx\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("\"a\nb\"", JSON_ERR_SYNTAX);               /* raw control character */
    EXPECT_FAIL("\"a\tb\"", JSON_ERR_SYNTAX);
    expect_fail_n("\"a\0b\"", 5, JSON_ERR_SYNTAX, __LINE__);
    EXPECT_FAIL("'a'", JSON_ERR_SYNTAX);

    EXPECT_FAIL("\"\x80\"", JSON_ERR_UTF8);                 /* stray continuation */
    EXPECT_FAIL("\"\xc3\"", JSON_ERR_UTF8);                 /* truncated */
    EXPECT_FAIL("\"\xc3(\"", JSON_ERR_UTF8);
    EXPECT_FAIL("\"\xc0\xaf\"", JSON_ERR_UTF8);             /* overlong */
    EXPECT_FAIL("\"\xe0\x80\xaf\"", JSON_ERR_UTF8);         /* overlong */
    EXPECT_FAIL("\"\xf0\x80\x80\xaf\"", JSON_ERR_UTF8);     /* overlong */
    EXPECT_FAIL("\"\xed\xa0\x80\"", JSON_ERR_UTF8);         /* surrogate */
    EXPECT_FAIL("\"\xf4\x90\x80\x80\"", JSON_ERR_UTF8);     /* above U+10FFFF */
    EXPECT_FAIL("\"\xf8\x88\x80\x80\x80\"", JSON_ERR_UTF8);
    EXPECT_FAIL("\"\xff\"", JSON_ERR_UTF8);
    EXPECT_FAIL("\"\xe4\xb8", JSON_ERR_UTF8);
}

static void test_containers(void)
{
    json_val *doc;
    const json_val *root, *v, *arr;
    const char *k;
    size_t i, n;
    int64_t sum;

    doc = parse("[]");
    root = doc;
    CHECK(json_is_arr(root) && json_arr_size(root) == 0 && json_arr_get(root, 0) == NULL);
    CHECK(json_get_type(root) == JSON_TYPE_ARR && json_obj_size(root) == 0);
    json_free(doc);

    doc = parse("{}");
    root = doc;
    CHECK(json_is_obj(root) && json_obj_size(root) == 0 && json_obj_get(root, "a") == NULL);
    CHECK(json_obj_key(root, 0) == NULL && json_obj_val(root, 0) == NULL);
    CHECK(json_get_type(root) == JSON_TYPE_OBJ && json_arr_size(root) == 0);
    json_free(doc);

    doc = parse(" [ 1 , \"two\" , [ 3 , 4 ] , { \"five\" : 5 } , null , true ] ");
    root = doc;
    CHECK(json_arr_size(root) == 6);
    CHECK(json_get_int(json_arr_get(root, 0)) == 1);
    CHECK_STR(json_get_str(json_arr_get(root, 1)), "two");
    CHECK(json_arr_size(json_arr_get(root, 2)) == 2);
    CHECK(json_get_int(json_arr_get(json_arr_get(root, 2), 1)) == 4);
    CHECK(json_get_int(json_obj_get(json_arr_get(root, 3), "five")) == 5);
    CHECK(json_is_null(json_arr_get(root, 4)));
    CHECK(json_get_bool(json_arr_get(root, 5)));
    CHECK(json_arr_get(root, 6) == NULL);
    CHECK(json_arr_get(root, (size_t)-1) == NULL);
    json_free(doc);

    doc = parse("{\"id\": 42, \"name\": \"hijson\", \"tags\": [\"a\", \"b\"], "
                "\"nested\": {\"deep\": {\"x\": -1}}, \"\": 0, \"id\": 99}");
    root = doc;
    CHECK(json_obj_size(root) == 6);
    CHECK(json_get_int(json_obj_get(root, "id")) == 42);    /* first duplicate wins */
    CHECK_STR(json_get_str(json_obj_get(root, "name")), "hijson");
    CHECK(json_get_len(json_obj_get(root, "name")) == 6);
    CHECK(json_get_int(json_obj_get(json_obj_get(json_obj_get(root, "nested"), "deep"), "x")) ==
          -1);
    CHECK(json_get_int(json_obj_get(json_obj_get(json_obj_get(root, "no"), "deep"), "x")) == 0);
    CHECK(json_is_uint(json_obj_get(root, "")));
    CHECK(json_obj_get(root, "missing") == NULL);
    CHECK(json_obj_get(root, "i") == NULL);
    CHECK(json_obj_get(root, "idx") == NULL);
    CHECK(json_obj_get(root, NULL) == NULL);
    CHECK(json_obj_getn(root, "name!", 4) == json_obj_get(root, "name"));
    CHECK(json_obj_getn(root, "name", 3) == NULL);
    CHECK(json_obj_getn(root, NULL, 0) == NULL && json_obj_getn(root, NULL, 4) == NULL);
    CHECK_STR(json_obj_key(root, 0), "id");
    CHECK_STR(json_obj_key(root, 4), "");
    CHECK_STR(json_obj_key(root, 5), "id");
    CHECK(json_get_int(json_obj_val(root, 5)) == 99);
    CHECK(json_obj_key(root, 6) == NULL && json_obj_val(root, 6) == NULL);

    n = 0;
    json_obj_foreach(root, i, k, v) {
        CHECK(k == json_obj_key(root, i) && v == json_obj_val(root, i));
        n++;
    }
    CHECK(n == 6);

    arr = json_obj_get(root, "tags");
    n = 0;
    json_arr_foreach(arr, i, v) {
        CHECK(json_is_str(v) && i == n);
        n++;
    }
    CHECK(n == 2);
    json_free(doc);

    doc = parse("[1,2,3,4,5,6,7,8,9,10]");
    sum = 0;
    json_arr_foreach(doc, i, v)
        sum += json_get_int(v);
    CHECK(sum == 55);
    json_free(doc);

    /* a key with an embedded NUL */
    doc = parse("{\"a\\u0000b\": 1, \"a\": 2}");
    root = doc;
    CHECK(json_get_int(json_obj_getn(root, "a\0b", 3)) == 1);
    CHECK(json_get_int(json_obj_get(root, "a")) == 2);
    json_free(doc);

    EXPECT_FAIL("[", JSON_ERR_SYNTAX);
    EXPECT_FAIL("]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1,", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1,]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[,1]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1 2]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1]]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{", JSON_ERR_SYNTAX);
    EXPECT_FAIL("}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\"", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":1", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":1,", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":1,}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\" 1}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{a:1}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{1:1}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":1 \"b\":2}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\":1]", JSON_ERR_SYNTAX);
    EXPECT_FAIL("{\"a\"}", JSON_ERR_SYNTAX);
    EXPECT_FAIL("[1] // comment", JSON_ERR_SYNTAX);
    EXPECT_FAIL("/* c */ [1]", JSON_ERR_SYNTAX);
}

/* json_obj_get_xxx() looks a member up, checks its type and stores it. */
static void test_obj_getters(void)
{
    json_val *doc = parse("{\"t\":true,\"f\":false,\"i\":-5,\"u\":18446744073709551615,\"r\":1.5,"
                          "\"s\":\"text\",\"z\":0,\"e\":\"\",\"n\":null,\"a\":[1],\"o\":{\"i\":7},"
                          "\"i\":99}");
    const json_val *root = doc;
    bool b = false;
    int64_t i = 0;
    uint64_t u = 0;
    double d = 0;
    const char *s = NULL;

    /* there, and of the type asked for */
    CHECK(json_obj_get_bool(root, "t", &b) == 0 && b);
    CHECK(json_obj_get_bool(root, "f", &b) == 0 && !b);
    CHECK(json_obj_get_int(root, "i", &i) == 0 && i == -5);      /* the first of the two */
    CHECK(json_obj_get_uint(root, "u", &u) == 0 && u == UINT64_MAX);
    CHECK(json_obj_get_real(root, "r", &d) == 0 && d == 1.5);
    CHECK(json_obj_get_real(root, "i", &d) == 0 && d == -5.0);   /* any number is a real */
    CHECK(json_obj_get_real(root, "u", &d) == 0 && d == 18446744073709551615.0);
    CHECK(json_obj_get_str(root, "s", &s) == 0 && strcmp(s, "text") == 0);
    CHECK(json_obj_get_int(json_obj_get(root, "o"), "i", &i) == 0 && i == 7);

    /* a zero and an empty string are values like any other */
    i = 1, u = 1, d = 1;
    CHECK(json_obj_get_int(root, "z", &i) == 0 && i == 0);
    CHECK(json_obj_get_uint(root, "z", &u) == 0 && u == 0);
    CHECK(json_obj_get_real(root, "z", &d) == 0 && d == 0);
    CHECK(json_obj_get_str(root, "e", &s) == 0 && s[0] == '\0');

    /* another type, or out of range for the type: -1, and nothing stored */
    b = true, i = 42, u = 42, d = 42, s = "kept";
    CHECK(json_obj_get_bool(root, "i", &b) == -1 && json_obj_get_bool(root, "s", &b) == -1 && b);
    CHECK(json_obj_get_bool(root, "n", &b) == -1 && b);
    CHECK(json_obj_get_int(root, "s", &i) == -1 && json_obj_get_int(root, "r", &i) == -1 && i == 42);
    CHECK(json_obj_get_int(root, "u", &i) == -1 && json_obj_get_int(root, "t", &i) == -1 && i == 42);
    CHECK(json_obj_get_uint(root, "i", &u) == -1 && json_obj_get_uint(root, "r", &u) == -1 && u == 42);
    CHECK(json_obj_get_real(root, "s", &d) == -1 && json_obj_get_real(root, "t", &d) == -1 && d == 42);
    CHECK(json_obj_get_str(root, "i", &s) == -1 && json_obj_get_str(root, "n", &s) == -1);
    CHECK(json_obj_get_str(root, "a", &s) == -1 && json_obj_get_str(root, "o", &s) == -1);
    CHECK(strcmp(s, "kept") == 0);

    /* no such key, no key, not an object, nothing at all */
    CHECK(json_obj_get_bool(root, "none", &b) == -1 && json_obj_get_int(root, "none", &i) == -1);
    CHECK(json_obj_get_uint(root, "none", &u) == -1 && json_obj_get_real(root, "none", &d) == -1);
    CHECK(json_obj_get_str(root, "none", &s) == -1);
    CHECK(json_obj_get_int(root, NULL, &i) == -1 && json_obj_get_str(root, NULL, &s) == -1);
    CHECK(json_obj_get_int(json_obj_get(root, "a"), "i", &i) == -1);
    CHECK(json_obj_get_str(json_obj_get(root, "s"), "s", &s) == -1);
    CHECK(json_obj_get_bool(NULL, "t", &b) == -1 && json_obj_get_int(NULL, "i", &i) == -1);
    CHECK(json_obj_get_uint(NULL, "u", &u) == -1 && json_obj_get_real(NULL, "r", &d) == -1);
    CHECK(json_obj_get_str(NULL, "s", &s) == -1);
    CHECK(b && i == 42 && u == 42 && d == 42 && strcmp(s, "kept") == 0);

    /* without a place to store the value, only the check is made */
    CHECK(json_obj_get_bool(root, "t", NULL) == 0 && json_obj_get_bool(root, "i", NULL) == -1);
    CHECK(json_obj_get_int(root, "i", NULL) == 0 && json_obj_get_int(root, "s", NULL) == -1);
    CHECK(json_obj_get_uint(root, "u", NULL) == 0 && json_obj_get_uint(root, "i", NULL) == -1);
    CHECK(json_obj_get_real(root, "r", NULL) == 0 && json_obj_get_real(root, "s", NULL) == -1);
    CHECK(json_obj_get_str(root, "s", NULL) == 0 && json_obj_get_str(root, "i", NULL) == -1);
    json_free(doc);

    /* a number kept as text is text, and not a number */
    doc = json_parse("{\"p\":1.10,\"q\":7}", 16, JSON_PARSE_NUM_RAW, NULL);
    CHECK(json_obj_get_str(doc, "p", &s) == 0 && strcmp(s, "1.10") == 0);
    CHECK(json_obj_get_real(doc, "p", &d) == -1 && json_obj_get_int(doc, "q", &i) == -1);
    CHECK(json_obj_get_uint(doc, "q", &u) == -1 && i == 42 && u == 42 && d == 42);
    json_free(doc);
}

/* json_arr_get_xxx() does the same for an item of an array. */
static void test_arr_getters(void)
{
    json_val *doc = parse("[true,false,-5,18446744073709551615,1.5,\"text\",0,\"\",null,[7],{\"i\":7}]");
    const json_val *root = doc;
    bool b = false;
    int64_t i = 0;
    uint64_t u = 0;
    double d = 0;
    const char *s = NULL;
    size_t idx;

    /* there, and of the type asked for */
    CHECK(json_arr_get_bool(root, 0, &b) == 0 && b);
    CHECK(json_arr_get_bool(root, 1, &b) == 0 && !b);
    CHECK(json_arr_get_int(root, 2, &i) == 0 && i == -5);
    CHECK(json_arr_get_uint(root, 3, &u) == 0 && u == UINT64_MAX);
    CHECK(json_arr_get_real(root, 4, &d) == 0 && d == 1.5);
    CHECK(json_arr_get_real(root, 2, &d) == 0 && d == -5.0);    /* any number is a real */
    CHECK(json_arr_get_real(root, 3, &d) == 0 && d == 18446744073709551615.0);
    CHECK(json_arr_get_str(root, 5, &s) == 0 && strcmp(s, "text") == 0);
    CHECK(json_arr_get_int(json_arr_get(root, 9), 0, &i) == 0 && i == 7);

    /* a zero and an empty string are values like any other */
    i = 1, u = 1, d = 1;
    CHECK(json_arr_get_int(root, 6, &i) == 0 && i == 0);
    CHECK(json_arr_get_uint(root, 6, &u) == 0 && u == 0);
    CHECK(json_arr_get_real(root, 6, &d) == 0 && d == 0);
    CHECK(json_arr_get_str(root, 7, &s) == 0 && s[0] == '\0');

    /* another type, or out of range for the type: -1, and nothing stored */
    b = true, i = 42, u = 42, d = 42, s = "kept";
    CHECK(json_arr_get_bool(root, 2, &b) == -1 && json_arr_get_bool(root, 5, &b) == -1);
    CHECK(json_arr_get_bool(root, 8, &b) == -1 && b);
    CHECK(json_arr_get_int(root, 5, &i) == -1 && json_arr_get_int(root, 4, &i) == -1);
    CHECK(json_arr_get_int(root, 3, &i) == -1 && json_arr_get_int(root, 0, &i) == -1 && i == 42);
    CHECK(json_arr_get_uint(root, 2, &u) == -1 && json_arr_get_uint(root, 4, &u) == -1 && u == 42);
    CHECK(json_arr_get_real(root, 5, &d) == -1 && json_arr_get_real(root, 0, &d) == -1 && d == 42);
    CHECK(json_arr_get_str(root, 2, &s) == -1 && json_arr_get_str(root, 8, &s) == -1);
    CHECK(json_arr_get_str(root, 9, &s) == -1 && json_arr_get_str(root, 10, &s) == -1);
    CHECK(strcmp(s, "kept") == 0);

    /* past the end, not an array, nothing at all */
    for (idx = 11; idx != 0; idx = idx < 1000 ? idx * 10 : idx == SIZE_MAX ? 0 : SIZE_MAX) {
        CHECK(json_arr_get_bool(root, idx, &b) == -1 && json_arr_get_int(root, idx, &i) == -1);
        CHECK(json_arr_get_uint(root, idx, &u) == -1 && json_arr_get_real(root, idx, &d) == -1);
        CHECK(json_arr_get_str(root, idx, &s) == -1);
    }
    CHECK(json_arr_get_int(json_arr_get(root, 10), 0, &i) == -1);       /* an object */
    CHECK(json_arr_get_str(json_arr_get(root, 5), 0, &s) == -1);        /* a string */
    CHECK(json_arr_get_bool(NULL, 0, &b) == -1 && json_arr_get_int(NULL, 0, &i) == -1);
    CHECK(json_arr_get_uint(NULL, 0, &u) == -1 && json_arr_get_real(NULL, 0, &d) == -1);
    CHECK(json_arr_get_str(NULL, 0, &s) == -1);
    CHECK(b && i == 42 && u == 42 && d == 42 && strcmp(s, "kept") == 0);

    /* without a place to store the value, only the check is made */
    CHECK(json_arr_get_bool(root, 0, NULL) == 0 && json_arr_get_bool(root, 2, NULL) == -1);
    CHECK(json_arr_get_int(root, 2, NULL) == 0 && json_arr_get_int(root, 5, NULL) == -1);
    CHECK(json_arr_get_uint(root, 3, NULL) == 0 && json_arr_get_uint(root, 2, NULL) == -1);
    CHECK(json_arr_get_real(root, 4, NULL) == 0 && json_arr_get_real(root, 5, NULL) == -1);
    CHECK(json_arr_get_str(root, 5, NULL) == 0 && json_arr_get_str(root, 2, NULL) == -1);
    json_free(doc);

    /* a number kept as text is text, and not a number */
    doc = json_parse("[1.10,7]", 8, JSON_PARSE_NUM_RAW, NULL);
    CHECK(json_arr_get_str(doc, 0, &s) == 0 && strcmp(s, "1.10") == 0);
    CHECK(json_arr_get_real(doc, 0, &d) == -1 && json_arr_get_int(doc, 1, &i) == -1);
    CHECK(json_arr_get_uint(doc, 1, &u) == -1 && i == 42 && u == 42 && d == 42);
    json_free(doc);
}

/* The loops evaluate their container once, and nest. */
static int lookups;

static const json_val *counted(const json_val *v)
{
    lookups++;
    return v;
}

static void test_foreach(void)
{
    json_val *doc = parse("{\"rows\": [[1, 2, 3], [], [4, 5]], \"sums\": {\"a\": 6, \"b\": 9}}");
    const json_val *row, *v;
    const char *k;
    size_t i, j;
    int64_t sum = 0;
    int n = 0;

    lookups = 0;
    json_arr_foreach(counted(json_obj_get(doc, "rows")), i, row) {
        json_arr_foreach(counted(row), j, v) {
            sum += json_get_int(v);
            n++;
        }
    }
    CHECK(lookups == 4 && n == 5 && sum == 15 && i == 3);

    lookups = 0;
    json_obj_foreach(counted(json_obj_get(doc, "sums")), i, k, v) {
        sum += json_get_int(v) + k[0];
        if (i == 0)
            continue;       /* still moves on */
        break;
    }
    CHECK(lookups == 1 && sum == 30 + 'a' + 'b' && i == 1);

    /* nothing to walk: no pass through the body, the index is still set */
    i = 7;
    json_arr_foreach(counted(json_obj_get(doc, "none")), i, v)
        n++;
    CHECK(n == 5 && i == 0);
    i = 7;
    json_obj_foreach(json_obj_get(doc, "rows"), i, k, v)    /* an array is not an object */
        n++;
    CHECK(n == 5 && i == 0);
    json_free(doc);
}

static void test_null_safety(void)
{
    size_t i;
    const char *k;
    const json_val *v;
    int n = 0;

    json_free(NULL);
    CHECK(json_get_type(NULL) == JSON_TYPE_NULL);
    CHECK(!json_is_null(NULL) && !json_is_bool(NULL) && !json_is_num(NULL));
    CHECK(!json_is_int(NULL) && !json_is_uint(NULL) && !json_is_real(NULL));
    CHECK(!json_is_str(NULL) && !json_is_arr(NULL) && !json_is_obj(NULL));
    CHECK(!json_get_bool(NULL) && json_get_int(NULL) == 0 && json_get_uint(NULL) == 0);
    CHECK(json_get_real(NULL) == 0 && json_get_str(NULL) == NULL && json_get_len(NULL) == 0);
    CHECK(json_arr_size(NULL) == 0 && json_arr_get(NULL, 0) == NULL);
    CHECK(json_obj_size(NULL) == 0 && json_obj_get(NULL, "a") == NULL);
    CHECK(json_obj_getn(NULL, "a", 1) == NULL);
    CHECK(json_obj_key(NULL, 0) == NULL && json_obj_val(NULL, 0) == NULL);
    json_arr_foreach(NULL, i, v)
        n++;
    json_obj_foreach(NULL, i, k, v)
        n++;
    (void)k;
    (void)v;
    CHECK(n == 0);
}

/* Getters return zero values on a type mismatch. */
static void test_type_mismatch(void)
{
    json_val *doc = parse("[\"str\", 1.5, -2, true, null, {\"k\": 1}]");
    const json_val *root = doc;
    const json_val *str = json_arr_get(root, 0);
    const json_val *real = json_arr_get(root, 1);
    const json_val *neg = json_arr_get(root, 2);
    const json_val *obj = json_arr_get(root, 5);

    CHECK(json_get_int(str) == 0 && json_get_real(str) == 0 && !json_get_bool(str));
    CHECK(json_arr_size(str) == 0 && json_obj_size(str) == 0 && json_obj_get(str, "k") == NULL);
    CHECK(json_get_int(real) == 0 && json_get_uint(real) == 0 && json_get_str(real) == NULL);
    CHECK(json_get_int(neg) == -2 && json_get_uint(neg) == 0 && json_get_real(neg) == -2.0);
    CHECK(json_get_str(obj) == NULL && json_get_len(obj) == 0 && json_arr_get(obj, 0) == NULL);
    CHECK(json_obj_get(root, "k") == NULL && json_obj_key(root, 0) == NULL);
    CHECK(json_get_type(real) == JSON_TYPE_NUM && json_get_type(str) == JSON_TYPE_STR);
    json_free(doc);
}

/* Runs of spaces of every length, in buffers that stop right after the
 * terminating NUL, so that reading past it would be caught. */
static void test_whitespace(void)
{
    char *buf = malloc(256);
    json_err err;
    json_val *root;
    size_t n, len;

    for (n = 0; n <= 40; n++) {
        /* <n spaces>[<n spaces>1<n spaces>,<n spaces>2<n spaces>]<n spaces> */
        char *p = buf;
        const char *tokens = "[1,2]";
        size_t i;

        memset(p, ' ', n);
        p += n;
        for (i = 0; tokens[i] != '\0'; i++) {
            *p++ = tokens[i];
            memset(p, ' ', n);
            p += n;
        }
        len = (size_t)(p - buf);

        p = malloc(len + 1);
        memcpy(p, buf, len);
        p[len] = '\0';
        root = json_parse_inplace(p, len, 0, &err);
        CHECK(root != NULL && json_arr_size(root) == 2);
        CHECK(json_get_int(json_arr_get(root, 0)) == 1 && json_get_int(json_arr_get(root, 1)) == 2);
        json_free(root);
        free(p);

        /* the same with nothing but spaces: must fail at the very end */
        p = malloc(n + 1);
        memset(p, ' ', n);
        p[n] = '\0';
        root = json_parse_inplace(p, n, 0, &err);
        CHECK(root == NULL && err.pos == n && err.line == 1 && err.col == n + 1);
        free(p);
    }

    /* every kind of whitespace, and the position after long indentation */
    root = parse("\r\n\t [\n\t\t1 ,\r\n                  2\t]\n\n");
    CHECK(json_arr_size(root) == 2);
    json_free(root);

    strcpy(buf, "{\n                \"a\": 1,\n                         ?\n}");
    root = json_parse(buf, strlen(buf), 0, &err);
    CHECK(root == NULL && err.line == 3 && err.col == 26 && buf[err.pos] == '?');

    /* a single space is taken on the way, and what follows it is looked at
     * like anything else */
    root = parse("{ \"a\" : [ 1 , 2 ] , \"b\" : { } }");
    CHECK(json_obj_size(root) == 2 && json_arr_size(json_obj_get(root, "a")) == 2);
    json_free(root);
    strcpy(buf, "[1, \n 2, \t\n  x]");
    root = json_parse(buf, strlen(buf), 0, &err);
    CHECK(root == NULL && err.line == 3 && err.col == 3 && buf[err.pos] == 'x');
    strcpy(buf, "[1, x]");
    root = json_parse(buf, strlen(buf), 0, &err);
    CHECK(root == NULL && err.line == 1 && err.col == 5 && err.pos == 4);

    EXPECT_FAIL("[1,\x0b" "2]", JSON_ERR_SYNTAX);      /* vertical tab is not whitespace */
    EXPECT_FAIL("[1,\x0c" "2]", JSON_ERR_SYNTAX);      /* nor is form feed */
    EXPECT_FAIL("[1,\xc2\xa0" "2]", JSON_ERR_SYNTAX);  /* nor a no-break space */
    free(buf);
}

/* Every way to put three pieces of text next to each other in a string:
 * plain ASCII, runs outside ASCII, and escapes. */
static void test_string_pieces(void)
{
    static const struct { const char *json, *text; } piece[] = {
        {"ab", "ab"},
        {"\xe4\xb8\xad\xe6\x96\x87\xe5\xad\x97", "\xe4\xb8\xad\xe6\x96\x87\xe5\xad\x97"},
        {"\xf0\x9f\x98\x80\xc3\xa9", "\xf0\x9f\x98\x80\xc3\xa9"},
        {"\\n", "\n"},
        {"\\\"", "\""},
        {"\\u4e2d\\ud83d\\ude00", "\xe4\xb8\xad\xf0\x9f\x98\x80"},
        {"", ""},
    };
    const size_t n = sizeof(piece) / sizeof(piece[0]);
    char json[128], want[128];
    size_t i, j, k, len;
    json_err err;
    json_val *root;
    int bad = 0;

    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            for (k = 0; k < n; k++) {
                sprintf(json, "[\"%s%s%s\"]", piece[i].json, piece[j].json, piece[k].json);
                sprintf(want, "%s%s%s", piece[i].text, piece[j].text, piece[k].text);
                len = strlen(want);
                root = json_parse(json, strlen(json), 0, NULL);
                if (root == NULL || json_get_len(json_arr_get(root, 0)) != len ||
                    memcmp(json_get_str(json_arr_get(root, 0)), want, len + 1) != 0)
                    bad++;
                json_free(root);

                /* a bad byte right after the three pieces is found where it is */
                sprintf(json, "[\"%s%s%s\xff\"]", piece[i].json, piece[j].json, piece[k].json);
                root = json_parse(json, strlen(json), 0, &err);
                if (root != NULL || err.code != JSON_ERR_UTF8 ||
                    (unsigned char)json[err.pos] != 0xff)
                    bad++;
                json_free(root);
            }
        }
    }
    CHECK(bad == 0);
}

/* Strings that were parsed are written back the same, whichever way they
 * were parsed and whether or not they are marked as needing no escape. */
static void test_write_back(void)
{
    const char *text = "{\"plain\":\"abc\",\"\xe4\xb8\xad\":\"\xe6\x96\x87 \xf0\x9f\x98\x80\","
                       "\"esc\\n\":\"a\\\"b\\\\c\\u0001\",\"u\":\"\\u4e2d\",\"\":\"\"}";
    /* the same, as it is written: an escape that was not needed is gone */
    const char *want = "{\"plain\":\"abc\",\"\xe4\xb8\xad\":\"\xe6\x96\x87 \xf0\x9f\x98\x80\","
                       "\"esc\\n\":\"a\\\"b\\\\c\\u0001\",\"u\":\"\xe4\xb8\xad\",\"\":\"\"}";
    const char *escaped = "{\"plain\":\"abc\",\"\\u4e2d\":\"\\u6587 \\ud83d\\ude00\","
                          "\"esc\\n\":\"a\\\"b\\\\c\\u0001\",\"u\":\"\\u4e2d\",\"\":\"\"}";
    size_t len = strlen(text);
    char *buf = malloc(len + 1);
    char out[256];
    json_val *copy = json_parse(text, len, 0, NULL);
    json_val *inplace;
    json_writer w;
    size_t size;

    memcpy(buf, text, len + 1);
    inplace = json_parse_inplace(buf, len, 0, NULL);
    CHECK(copy != NULL && inplace != NULL);
    CHECK(json_is_str(json_obj_get(copy, "plain")) && json_get_type(json_obj_val(copy, 1)) == JSON_TYPE_STR);
    CHECK(json_get_len(json_obj_get(copy, "plain")) == 3 && json_get_len(json_obj_val(copy, 1)) == 8);

    /* A string with nothing to unescape is marked, and written back without
     * a second look, whichever way the text was parsed. Keys too. */
    CHECK((json_obj_get(copy, "plain")->tag & JSON_TAG_PLAIN) != 0);
    CHECK((json_obj_get(inplace, "plain")->tag & JSON_TAG_PLAIN) != 0);
    CHECK((json_obj_val(copy, 1)->tag & JSON_TAG_PLAIN) != 0);         /* outside ASCII */
    CHECK((json_obj_val(inplace, 1)->tag & JSON_TAG_PLAIN) != 0);
    CHECK(((json_obj_val(inplace, 0) - 1)->tag & JSON_TAG_PLAIN) != 0);
    CHECK((json_obj_get(copy, "u")->tag & JSON_TAG_PLAIN) == 0);        /* had an escape */
    CHECK((json_obj_get(inplace, "u")->tag & JSON_TAG_PLAIN) == 0);
    CHECK(((json_obj_val(inplace, 2) - 1)->tag & JSON_TAG_PLAIN) == 0);

    json_writer_init(&w, 0);
    json_put_val(&w, copy);
    CHECK_STR(text_of(&w), want);
    json_writer_reset(&w);
    json_put_val(&w, inplace);
    CHECK_STR(text_of(&w), want);
    json_writer_clear(&w);

    json_writer_init(&w, JSON_WRITE_ESCAPE_UNICODE);
    json_put_val(&w, copy);
    CHECK_STR(text_of(&w), escaped);
    json_writer_reset(&w);
    json_put_val(&w, inplace);
    CHECK_STR(text_of(&w), escaped);
    json_writer_clear(&w);

    /* into a fixed buffer: one byte short fails, the exact size works */
    len = strlen(want);
    for (size = len - 8; size <= len + 1; size++) {
        json_writer_init_buf(&w, out, size, 0);
        json_put_val(&w, copy);
        if (size == len + 1)
            CHECK_STR(text_of(&w), want);
        else
            CHECK(json_writer_data(&w, NULL) == NULL && json_writer_error(&w) == JSON_ERR_NOSPACE);
    }

    json_free(copy);
    json_free(inplace);
    free(buf);
}

/* The entry points that take a C string, for every length around the limit
 * of their short path, and with every amount of room left in the buffer. */
static void test_cstrings(void)
{
    static const char *const odd[] = {"", "\"", "\n", "\xc3\xa9"};
    char in[96], want[128], out[160];
    json_writer w;
    size_t n, k, size, len;
    int bad = 0;

    for (n = 0; n <= 70; n++) {
        for (k = 0; k < sizeof(odd) / sizeof(odd[0]); k++) {
            json_val *root;

            /* n letters with odd[k] in the middle */
            memset(in, 'k', n);
            strcpy(in + n / 2, odd[k]);
            memset(in + n / 2 + strlen(odd[k]), 'k', n - n / 2);
            in[n + strlen(odd[k])] = '\0';
            len = strlen(in);

            json_writer_init(&w, 0);
            json_begin_obj(&w);
            json_put_key(&w, in);
            json_put_str(&w, in);
            json_add_str(&w, in, in);
            json_end_obj(&w);
            root = json_parse(text_of(&w), strlen(text_of(&w)), 0, NULL);
            if (root == NULL || json_obj_size(root) != 2 || strcmp(json_obj_key(root, 0), in) != 0 ||
                strcmp(json_get_str(json_obj_val(root, 0)), in) != 0 ||
                strcmp(json_obj_key(root, 1), in) != 0 ||
                json_get_len(json_obj_val(root, 1)) != len)
                bad++;
            json_free(root);
            json_writer_clear(&w);

            /* alone in a fixed buffer of every size: it fits exactly or not at all */
            json_writer_init(&w, 0);
            json_put_strn(&w, in, len);
            strcpy(want, text_of(&w));
            json_writer_clear(&w);
            for (size = 0; size <= strlen(want) + 40; size++) {
                memset(out, '#', sizeof(out));
                json_writer_init_buf(&w, out, size, 0);
                json_put_str(&w, in);
                if (size >= strlen(want) + 1 ? strcmp(text_of(&w), want) != 0
                                             : json_writer_error(&w) != JSON_ERR_NOSPACE)
                    bad++;
                for (len = size; len < sizeof(out) && out[len] == '#'; len++)
                    ;
                if (len != sizeof(out))
                    bad++;      /* wrote past the buffer */
                len = strlen(in);
            }
        }
    }
    CHECK(bad == 0);
}

/* Strings of every length around the point where the writer changes the
 * way it copies, plain and with one byte to escape at every position. */
static void test_string_lengths(void)
{
    static const char *const odd[] = {"\"", "\\", "\n", "\x01", "\xc3\xa9", "\xe4\xb8\xad"};
    json_writer *w = new_writer(0);
    char in[128];
    size_t n, pos, k, len;
    int bad = 0;

    for (n = 0; n <= 70; n++) {
        for (pos = 0; pos <= n; pos++) {
            for (k = 0; k <= sizeof(odd) / sizeof(odd[0]); k++) {
                const char *text;
                json_val *root;

                /* n letters, with odd[k] inserted at `pos`, or nothing for the last k */
                memset(in, 'a', n);
                len = n;
                if (k < sizeof(odd) / sizeof(odd[0])) {
                    size_t m = strlen(odd[k]);
                    memmove(in + pos + m, in + pos, n - pos);
                    memcpy(in + pos, odd[k], m);
                    len = n + m;
                } else if (pos > 0) {
                    continue;
                }

                json_writer_reset(w);
                json_begin_obj(w);
                json_put_keyn(w, in, len);
                json_put_strn(w, in, len);
                json_end_obj(w);
                text = json_writer_data(w, NULL);
                root = text ? json_parse(text, strlen(text), 0, NULL) : NULL;
                if (root == NULL || json_get_len(json_obj_val(root, 0)) != len ||
                    memcmp(json_get_str(json_obj_val(root, 0)), in, len) != 0 ||
                    strlen(json_obj_key(root, 0)) != len ||
                    memcmp(json_obj_key(root, 0), in, len) != 0)
                    bad++;
                json_free(root);
            }
        }
    }
    CHECK(bad == 0);
    free_writer(w);
}

/*
 * The parser reads several bytes at once where the text is long enough: 16
 * of a string or of indentation, 8 digits. Here the text ends right after a
 * string, a number or spaces of every length, in a buffer that ends with
 * it, so that a byte read too far is a byte outside the buffer.
 */
static void test_text_ends(void)
{
    int bad = 0;
    size_t n, k;

    for (n = 0; n <= 80; n++) {
        for (k = 0; k < 6; k++) {
            /* k: a string; a string in an array; digits; digits in an
             * array; a number and spaces; an array, spaces inside */
            size_t len = n + (k == 0 ? 2 : k == 1 ? 4 : k == 2 ? 0 : k == 3 ? 2 : k == 4 ? 1 : 3);
            char *buf, *p;
            json_val *root;
            const json_val *v;
            json_err err;
            bool ok;

            if ((k == 2 || k == 3) && (n == 0 || n > 40))
                continue;
            p = buf = malloc(len + 1);
            if (k == 1 || k == 3 || k == 5)
                *p++ = '[';
            if (k == 0 || k == 1)
                *p++ = '"';
            if (k == 4 || k == 5)
                *p++ = '7';
            memset(p, k <= 1 ? 'x' : k <= 3 ? '1' : ' ', n);
            p += n;
            if (k == 0 || k == 1)
                *p++ = '"';
            if (k == 1 || k == 3 || k == 5)
                *p++ = ']';
            *p = '\0';
            ok = (size_t)(p - buf) == len;

            root = json_parse_inplace(buf, len, 0, &err);
            v = k == 1 || k == 3 || k == 5 ? json_arr_get(root, 0) : root;
            if (k <= 1) {
                ok = ok && json_get_len(v) == n && strlen(json_get_str(v)) == n &&
                     (n == 0 || (json_get_str(v)[0] == 'x' && json_get_str(v)[n - 1] == 'x'));
            } else if (k <= 3) {
                /* n ones: an integer while they fit in 64 bits, which 20
                 * of them still do, and a real beyond */
                double want = 0;
                size_t i;

                for (i = 0; i < n; i++)
                    want = want * 10 + 1;
                ok = ok && json_is_num(v) && (n <= 20) == json_is_uint(v) &&
                     (n > 15 || json_get_real(v) == want) &&
                     (n > 20 || json_get_uint(v) % 10 == 1);
            } else {
                ok = ok && json_get_int(v) == 7;
            }
            bad += !ok;
            json_free(root);
            free(buf);
        }
    }
    CHECK(bad == 0);
}

/* Integers of every number of digits inside an array, where they are read
 * eight digits at a time and without a call, against strtoull(). */
static void test_integer_digits(void)
{
    char text[128];
    uint64_t state = 88172645463325252u;
    int bad = 0;
    int digits, i, neg;

    for (digits = 1; digits <= 19; digits++) {
        for (i = 0; i < 400; i++) {
            for (neg = 0; neg < 2; neg++) {
                char *p = text;
                json_val *root;
                const json_val *v;
                uint64_t want;
                int d;

                *p++ = '[';
                if (neg)
                    *p++ = '-';
                for (d = 0; d < digits; d++) {
                    state ^= state << 13, state ^= state >> 7, state ^= state << 17;
                    *p++ = (char)('0' + (d == 0 ? 1 + state % 9 : i % 7 == 0 ? 9 : state % 10));
                }
                strcpy(p, i % 3 == 0 ? "]" : i % 3 == 1 ? " , 5]" : ",12345678]");
                want = strtoull(text + 1 + neg, NULL, 10);
                root = json_parse(text, strlen(text), 0, NULL);
                v = json_arr_get(root, 0);
                if (!neg)
                    bad += !json_is_uint(v) || json_get_uint(v) != want;
                else if (want <= (uint64_t)INT64_MAX)
                    bad += !json_is_int(v) || json_get_int(v) != -(int64_t)want;
                else
                    bad += !json_is_real(v) || json_get_real(v) != -(double)want;
                bad += json_arr_size(root) != (i % 3 == 0 ? 1u : 2u);
                json_free(root);
            }
        }
    }
    CHECK(bad == 0);

    /* Eight bytes that begin with a digit and end with one, and are not all
     * digits: an exponent or a point is among them. */
    bad = 0;
    for (digits = 1; digits <= 6; digits++) {
        for (i = 0; i < 3; i++) {
            char *p = text;
            json_val *root;
            int d;

            *p++ = '[';
            for (d = 0; d < digits; d++)
                *p++ = (char)('1' + d);
            *p++ = "eE."[i];
            for (d = digits + 1; d < 7; d++)
                *p++ = '0';
            strcpy(p, "3,77777777]");
            root = json_parse(text, strlen(text), 0, NULL);
            bad += !json_is_real(json_arr_get(root, 0)) ||
                   json_get_real(json_arr_get(root, 0)) != strtod(text + 1, NULL) ||
                   json_get_uint(json_arr_get(root, 1)) != 77777777;
            json_free(root);
        }
    }
    CHECK(bad == 0);
}

/* Containers of every size around the sizes of the blocks that hold them,
 * and one that is far larger than any block before it. */
static void test_container_sizes(void)
{
    json_writer *w = new_writer(0);
    json_val *root;
    const json_val *v, *item;
    size_t i, j, total = 0, sum = 0, want = 0;
    const char *text;
    size_t len;

    json_begin_arr(w);
    for (i = 0; i <= 300; i++) {
        size_t n = i == 150 ? 200000 : i;     /* one huge array in the middle */

        json_begin_arr(w);
        for (j = 0; j < n; j++) {
            json_put_uint(w, j);
            want += j;
        }
        json_end_arr(w);
        json_begin_obj(w);
        json_add_uint(w, "n", n);
        json_add_str(w, "s", "x");
        json_end_obj(w);
    }
    json_end_arr(w);
    text = json_writer_data(w, &len);
    root = json_parse(text, len, 0, NULL);
    CHECK(root != NULL && json_arr_size(root) == 602);
    json_arr_foreach(root, i, v) {
        if (json_is_arr(v)) {
            total += json_arr_size(v);
            json_arr_foreach(v, j, item)
                sum += json_get_uint(item);
        } else {
            CHECK(json_get_uint(json_obj_get(v, "n")) == json_arr_size(json_arr_get(root, i - 1)));
        }
    }
    CHECK(total == 200000 + 300 * 301 / 2 - 150 && sum == want);
    json_free(root);
    free_writer(w);
}

/* Only the root frees anything. */
static void test_free(void)
{
    json_val *root = parse("{\"a\": [1, {\"b\": \"text\"}], \"n\": 5}");
    const json_val *arr = json_obj_get(root, "a");
    const json_val *obj = json_arr_get(arr, 1);

    /* handing json_free() a value from inside the tree needs a cast, and
     * does nothing */
    json_free((json_val *)arr);
    json_free((json_val *)obj);
    json_free((json_val *)json_obj_get(root, "n"));
    CHECK(json_arr_size(arr) == 2);
    CHECK_STR(json_get_str(json_obj_get(obj, "b")), "text");
    CHECK(json_get_int(json_obj_get(root, "n")) == 5);
    json_free(root);

    /* a root can be of any type */
    root = parse("5");
    CHECK(json_is_int(root) && json_is_uint(root) && json_get_int(root) == 5);
    CHECK(json_get_type(root) == JSON_TYPE_NUM);
    json_free(root);
    root = parse("\"s\"");
    CHECK(json_is_str(root) && json_get_len(root) == 1);
    json_free(root);
    root = parse("null");
    CHECK(json_is_null(root) && json_get_type(root) == JSON_TYPE_NULL);
    json_free(root);
    root = json_parse("1.50", 4, JSON_PARSE_NUM_RAW, NULL);
    CHECK(json_is_num(root) && !json_is_real(root));
    CHECK_STR(json_get_str(root), "1.50");
    json_free(root);
}

static void test_errors(void)
{
    json_err err;
    json_val *doc;
    const char *text = "{\n  \"a\": 1,\n  \"b\": ?\n}";

    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX);
    CHECK(err.pos == 19 && err.line == 3 && err.col == 8);
    CHECK(text[err.pos] == '?');

    /* an unescaped "\n" must not confuse the line count */
    text = "[\"x\\ny\",\r\n \"\\n\", oops]";
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc == NULL && err.line == 2 && err.col == 8 && text[err.pos] == 'o');

    text = "[1, 2";
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc == NULL && err.pos == 5 && err.line == 1 && err.col == 6);
    CHECK_STR(err.msg, "unexpected end of input");

    text = "[\"\xe4\xb8\xadx\xff\"]";
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_UTF8 && err.pos == 6);

    text = "[1e999]";
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_NUMBER && err.pos == 1);

    text = "{}";
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(doc != NULL && err.code == JSON_OK && err.msg != NULL);
    json_free(doc);
}

/* Write `v` one call at a time, the way a program would. */
static void write_by_calls(json_writer *w, const json_val *v)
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
        json_put_strn(w, json_get_str(v), json_get_len(v));
        break;
    case JSON_TYPE_ARR:
        json_begin_arr(w);
        json_arr_foreach(v, i, child)
            write_by_calls(w, child);
        json_end_arr(w);
        break;
    case JSON_TYPE_OBJ:
        json_begin_obj(w);
        json_obj_foreach(v, i, k, child) {
            json_put_keyn(w, k, json_get_len(child - 1));   /* the key is the value before */
            write_by_calls(w, child);
        }
        json_end_obj(w);
        break;
    }
}

/* json_put_val() writes a tree without the checks that guard single calls.
 * The text must be the same as when the calls are made one by one. */
static void test_put_val_tree(void)
{
    static const char mixed[] =
        "{\"id\":7,\"s\":\"plain\",\"esc\":\"a\\\"b\\\\c\\n\\u0001\",\"cjk\":\"\xe4\xb8\xad\xe6\x96\x87\","
        "\"k\\u0000z\":[1,[2,[3,{\"deep\":[null,true,false]}]]],\"\":\"\",\"\xc3\xa9\":{\"x\":{\"y\":{}}}}";
    static const char *const texts[] = {
        "null", "true", "false", "0", "-0.0", "\"\"", "[]", "{}", "[[]]", "[{}]", "{\"a\":{}}",
        "[{},[],{\"k\":[]},[[],[]]]",
        "[1,-1,9223372036854775807,-9223372036854775808,18446744073709551615,1.5,-2.25e-7,1e300]",
        mixed,
    };
    static const uint32_t modes[] = {0, JSON_WRITE_PRETTY, JSON_WRITE_ESCAPE_UNICODE,
                                     JSON_WRITE_PRETTY | JSON_WRITE_ESCAPE_UNICODE};
    json_writer a, b;
    json_val *doc;
    char *buf;
    size_t t, m, raw, len, size, depth;
    int wrong;

    for (t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
        for (raw = 0; raw < 2; raw++) {
            doc = json_parse(texts[t], strlen(texts[t]), raw ? JSON_PARSE_NUM_RAW : 0, NULL);
            for (m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
                /* at the top level */
                json_writer_init(&a, modes[m]);
                json_writer_init(&b, modes[m]);
                json_put_val(&a, doc);
                write_by_calls(&b, doc);
                CHECK_STR(text_of(&a), text_of(&b));

                /* as an item after another, and as a member */
                json_writer_reset(&a);
                json_writer_reset(&b);
                json_begin_arr(&a);
                json_begin_arr(&b);
                json_put_int(&a, 1);
                json_put_int(&b, 1);
                json_put_val(&a, doc);
                write_by_calls(&b, doc);
                json_begin_obj(&a);
                json_begin_obj(&b);
                json_add_val(&a, "k", doc);
                json_put_key(&b, "k");
                write_by_calls(&b, doc);
                json_add_val(&a, "again", doc);
                json_put_key(&b, "again");
                write_by_calls(&b, doc);
                json_end_obj(&a);
                json_end_obj(&b);
                json_end_arr(&a);
                json_end_arr(&b);
                CHECK_STR(text_of(&a), text_of(&b));
                json_writer_clear(&a);

                /* into every size of buffer: all of it or an error, never past the end */
                json_writer_reset(&b);
                write_by_calls(&b, doc);
                (void)json_writer_data(&b, &len);
                for (size = 0, wrong = 0; size <= len + 1; size++) {
                    buf = size ? malloc(size) : NULL;
                    json_writer_init_buf(&a, buf, size, modes[m]);
                    json_put_val(&a, doc);
                    if (size == len + 1)
                        wrong += strcmp(text_of(&a), text_of(&b)) != 0;
                    else
                        wrong += json_writer_error(&a) != JSON_ERR_NOSPACE;
                    free(buf);
                }
                CHECK(wrong == 0);
                json_writer_clear(&b);
            }
            json_free(doc);
        }
    }

    /* the nesting limit counts the levels that are already open */
    doc = parse("[[1]]");
    json_writer_init(&a, 0);
    for (depth = 0; depth < JSON_MAX_DEPTH - 1; depth++)
        json_begin_arr(&a);
    json_put_val(&a, json_arr_get(doc, 0));     /* [1] is the last level */
    CHECK(json_writer_error(&a) == JSON_OK);
    json_put_val(&a, doc);                      /* [[1]] is one too many */
    CHECK(json_writer_error(&a) == JSON_ERR_DEPTH);
    json_writer_clear(&a);

    /* a wrong place is refused before anything is written */
    json_writer_init(&a, 0);
    json_begin_obj(&a);
    json_put_val(&a, doc);                      /* no key */
    CHECK(json_writer_error(&a) == JSON_ERR_USAGE);
    json_writer_reset(&a);
    json_put_val(&a, doc);
    json_put_val(&a, doc);                      /* a second top-level value */
    CHECK(json_writer_error(&a) == JSON_ERR_USAGE);
    json_writer_reset(&a);
    json_put_val(&a, NULL);
    CHECK_STR(text_of(&a), "null");
    json_writer_clear(&a);
    json_free(doc);
}

static void test_depth(void)
{
    size_t n = JSON_MAX_DEPTH + 1;
    char *text = malloc(n * 2 + 16);
    json_err err;
    json_val *doc;
    const json_val *v;
    size_t depth = 0;
    json_writer *w;

    /* exactly JSON_MAX_DEPTH levels are fine */
    memset(text, '[', JSON_MAX_DEPTH);
    memset(text + JSON_MAX_DEPTH, ']', JSON_MAX_DEPTH);
    doc = json_parse(text, JSON_MAX_DEPTH * 2, 0, &err);
    CHECK(doc != NULL);
    for (v = doc; json_is_arr(v); v = json_arr_get(v, 0))
        depth++;
    CHECK(depth == JSON_MAX_DEPTH);

    /* ... and can be written back */
    w = new_writer(0);
    json_put_val(w, doc);
    CHECK(json_writer_data(w, NULL) != NULL);
    CHECK(strlen(text_of(w)) == JSON_MAX_DEPTH * 2);
    free_writer(w);
    json_free(doc);

    /* one more is not */
    memset(text, '[', n);
    memset(text + n, ']', n);
    doc = json_parse(text, n * 2, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_DEPTH && err.pos == JSON_MAX_DEPTH);

    memset(text, '[', n);
    doc = json_parse(text, n, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_DEPTH);

    free(text);
    text = malloc(n * 6 + 16);
    for (depth = 0; depth < n; depth++)
        memcpy(text + depth * 5, "{\"a\":", 5);
    doc = json_parse(text, n * 5, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_DEPTH);

    /* Objects all the way down, each with its key waiting on the stack of
     * the parser when the next one opens, and a value at the bottom. */
    memcpy(text + JSON_MAX_DEPTH * 5, "7", 1);
    memset(text + JSON_MAX_DEPTH * 5 + 1, '}', JSON_MAX_DEPTH);
    doc = json_parse(text, JSON_MAX_DEPTH * 6 + 1, 0, &err);
    for (v = doc, depth = 0; json_is_obj(v); v = json_obj_get(v, "a"))
        depth++;
    CHECK(doc != NULL && depth == JSON_MAX_DEPTH && json_get_int(v) == 7);
    json_free(doc);

    /* The same with more before each: a key and a value, then a key and an
     * array in which the next object is the third item. */
    free(text);
    text = malloc((size_t)JSON_MAX_DEPTH * 40 + 16);
    {
        char *p = text;
        size_t levels = JSON_MAX_DEPTH / 2, i;

        for (i = 0; i < levels; i++)
            p += sprintf(p, "{\"x\":1,\"a\":[2,3,");
        p += sprintf(p, "\"end\"");
        for (i = 0; i < levels; i++)
            p += sprintf(p, ",4]}");
        doc = json_parse(text, (size_t)(p - text), 0, &err);
        for (v = doc, depth = 0; json_is_obj(v); v = json_arr_get(json_obj_get(v, "a"), 2))
            depth++;
        CHECK(doc != NULL && depth == levels && json_get_len(v) == 3);
        json_free(doc);
    }
    free(text);

    w = new_writer(0);
    for (depth = 0; depth < JSON_MAX_DEPTH; depth++)
        json_begin_arr(w);
    CHECK(json_writer_error(w) == JSON_OK);
    json_begin_arr(w);
    CHECK(json_writer_error(w) == JSON_ERR_DEPTH);
    free_writer(w);
}

static void test_raw_numbers(void)
{
    const char *text = "{\"a\": 1.10, \"b\": [123456789012345678901234567890, -0.0 , 1e5],"
                       " \"c\": \"s\", \"d\": 7}";
    json_val *doc = json_parse(text, strlen(text), JSON_PARSE_NUM_RAW, NULL);
    const json_val *root = doc;
    const json_val *v = json_obj_get(root, "a");
    const json_val *arr = json_obj_get(root, "b");
    char buf[8];

    CHECK(json_is_num(v) && !json_is_int(v) && !json_is_uint(v) && !json_is_real(v));
    CHECK(!json_is_str(v) && json_get_type(v) == JSON_TYPE_NUM);
    CHECK(json_get_int(v) == 0 && json_get_real(v) == 0);
    CHECK_STR(json_get_str(v), "1.10");
    CHECK(json_get_len(v) == 4);
    CHECK_STR(json_get_str(json_arr_get(arr, 0)), "123456789012345678901234567890");
    CHECK_STR(json_get_str(json_arr_get(arr, 1)), "-0.0");
    CHECK_STR(json_get_str(json_arr_get(arr, 2)), "1e5");
    CHECK_STR(json_get_str(json_obj_get(root, "c")), "s");
    CHECK_STR(json_get_str(json_obj_get(root, "d")), "7");
    json_free(doc);

    check_roundtrip(text, JSON_PARSE_NUM_RAW, 0,
                    "{\"a\":1.10,\"b\":[123456789012345678901234567890,-0.0,1e5],\"c\":\"s\","
                    "\"d\":7}", __LINE__);
    check_roundtrip("[1.10]", 0, 0, "[1.1]", __LINE__);

    /* a number at the top level, in every position relative to the end */
    doc = json_parse("12.50", 5, JSON_PARSE_NUM_RAW, NULL);
    CHECK_STR(json_get_str(doc), "12.50");
    json_free(doc);

    doc = json_parse(" 12.50 \n", 8, JSON_PARSE_NUM_RAW, NULL);
    CHECK_STR(json_get_str(doc), "12.50");
    json_free(doc);

    memcpy(buf, "12.50 \0x", 8);
    doc = json_parse_inplace(buf, 6, JSON_PARSE_NUM_RAW, NULL);
    CHECK_STR(json_get_str(doc), "12.50");
    CHECK(json_get_str(doc) == buf);
    json_free(doc);

    /* the number ends the text: its NUL is the one of the buffer */
    memcpy(buf, "12.50\0xx", 8);
    doc = json_parse_inplace(buf, 5, JSON_PARSE_NUM_RAW, NULL);
    CHECK_STR(json_get_str(doc), "12.50");
    CHECK(json_get_len(doc) == 5 && json_get_str(doc) == buf);
    CHECK(memcmp(buf, "12.50\0xx", 8) == 0);
    json_free(doc);

    doc = json_parse("[1.5, 01]", 9, JSON_PARSE_NUM_RAW, NULL);
    CHECK(doc == NULL);
    doc = json_parse("1.5x", 4, JSON_PARSE_NUM_RAW, NULL);
    CHECK(doc == NULL);
}

static void test_inplace(void)
{
    const char *text = "{\"k\\n\": [\"v\\u4e2d\", 1.5, {\"n\": null}], \"s\": \"plain\"}";
    size_t len = strlen(text);
    char *buf = malloc(len + 1);    /* nothing after the terminating NUL */
    json_err err;
    json_val *doc;
    const json_val *root, *s;

    memcpy(buf, text, len + 1);
    doc = json_parse_inplace(buf, len, 0, &err);
    root = doc;
    CHECK(doc != NULL);
    CHECK_STR(json_obj_key(root, 0), "k\n");
    CHECK_STR(json_get_str(json_arr_get(json_obj_val(root, 0), 0)), "v\xe4\xb8\xad");
    CHECK(json_get_real(json_arr_get(json_obj_val(root, 0), 1)) == 1.5);
    s = json_obj_get(root, "s");
    CHECK_STR(json_get_str(s), "plain");
    CHECK(json_get_str(s) >= buf && json_get_str(s) < buf + len);   /* points into buf */
    json_free(doc);

    memcpy(buf, text, len + 1);
    buf[len - 1] = '\0';
    doc = json_parse_inplace(buf, len - 1, 0, &err);     /* truncated */
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX && err.pos == len - 1);

    /* the buffer has to end with a NUL at data[len] */
    memcpy(buf, text, len + 1);
    doc = json_parse_inplace(buf, len - 1, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_USAGE && err.msg != NULL);
    CHECK(memcmp(buf, text, len + 1) == 0);     /* and was not touched */
    doc = json_parse_inplace(NULL, 0, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_USAGE);
    free(buf);

    /* empty, and a NUL inside the text */
    buf = calloc(8, 1);
    doc = json_parse_inplace(buf, 0, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX && err.pos == 0);
    memcpy(buf, "[1,\0 2]", 8);
    doc = json_parse_inplace(buf, 7, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX && err.pos == 3);
    free(buf);
}

static void test_writer_basic(void)
{
    json_writer *w = new_writer(0);
    size_t len = 0;

    json_begin_obj(w);
    json_put_key(w, "null");    json_put_null(w);
    json_put_key(w, "t");       json_put_bool(w, true);
    json_put_key(w, "f");       json_put_bool(w, false);
    json_put_key(w, "int");     json_put_int(w, -42);
    json_put_key(w, "uint");    json_put_uint(w, 42);
    json_put_key(w, "real");    json_put_real(w, 1.5);
    json_put_key(w, "str");     json_put_str(w, "hi");
    json_put_key(w, "strn");    json_put_strn(w, "hello", 4);
    json_put_keyn(w, "keyn!", 4); json_put_raw(w, "1.2300", 6);
    json_put_key(w, "arr");
    json_begin_arr(w);
    json_put_int(w, 1);
    json_begin_arr(w);
    json_end_arr(w);
    json_begin_obj(w);
    json_end_obj(w);
    json_end_arr(w);
    json_put_key(w, "obj");
    json_begin_obj(w);
    json_put_key(w, "");
    json_put_str(w, "");
    json_end_obj(w);
    json_end_obj(w);

    CHECK(json_writer_error(w) == JSON_OK);
    CHECK_STR(json_writer_data(w, &len),
              "{\"null\":null,\"t\":true,\"f\":false,\"int\":-42,\"uint\":42,\"real\":1.5,"
              "\"str\":\"hi\",\"strn\":\"hell\",\"keyn\":1.2300,\"arr\":[1,[],{}],"
              "\"obj\":{\"\":\"\"}}");
    CHECK(len == strlen(json_writer_data(w, NULL)));

    /* top-level scalars, and reuse */
    json_writer_reset(w);
    json_put_int(w, 7);
    CHECK_STR(text_of(w), "7");
    json_writer_reset(w);
    json_put_str(w, "x");
    CHECK_STR(text_of(w), "\"x\"");
    json_writer_reset(w);
    json_begin_arr(w);
    json_end_arr(w);
    CHECK_STR(text_of(w), "[]");
    free_writer(w);
    json_writer_clear(NULL);
}

/* json_add_xxx() is json_put_key() followed by the value. */
static void test_writer_add(void)
{
    json_val *root = parse("{\"x\": [1, {\"y\": null}]}");
    json_writer *w = new_writer(0);
    json_writer *p = new_writer(JSON_WRITE_PRETTY);

    json_begin_obj(w);
    json_add_null(w, "null");
    json_add_bool(w, "t", true);
    json_add_bool(w, "f", false);
    json_add_int(w, "int", -42);
    json_add_uint(w, "uint", UINT64_MAX);
    json_add_real(w, "real", 1.5);
    json_add_str(w, "str", "hi \"there\"");
    json_add_strn(w, "strn", "hello", 4);
    json_add_raw(w, "raw", "1.2300", 6);
    json_add_val(w, "val", json_obj_get(root, "x"));
    json_add_val(w, "missing", json_obj_get(root, "nope"));
    json_add_obj(w, "obj");
    json_add_int(w, "a", 1);
    json_add_arr(w, "empty");
    json_end_arr(w);
    json_end_obj(w);
    json_add_arr(w, "arr");
    json_put_int(w, 1);
    json_begin_obj(w);
    json_add_str(w, "k", "v");
    json_end_obj(w);
    json_end_arr(w);
    json_add_str(w, "", "empty key");
    json_end_obj(w);
    CHECK(json_writer_error(w) == JSON_OK);
    CHECK_STR(text_of(w),
              "{\"null\":null,\"t\":true,\"f\":false,\"int\":-42,"
              "\"uint\":18446744073709551615,\"real\":1.5,\"str\":\"hi \\\"there\\\"\","
              "\"strn\":\"hell\",\"raw\":1.2300,\"val\":[1,{\"y\":null}],\"missing\":null,"
              "\"obj\":{\"a\":1,\"empty\":[]},\"arr\":[1,{\"k\":\"v\"}],\"\":\"empty key\"}");

    json_begin_obj(p);
    json_add_int(p, "a", 1);
    json_add_arr(p, "b");
    json_put_bool(p, true);
    json_end_arr(p);
    json_add_obj(p, "c");
    json_end_obj(p);
    json_end_obj(p);
    CHECK_STR(text_of(p), "{\n    \"a\": 1,\n    \"b\": [\n        true\n    ],\n    \"c\": {}\n}");

#define ADD_ERROR(code, calls)                                              \
    do {                                                                    \
        json_writer_reset(w);                                               \
        calls;                                                              \
        CHECK(json_writer_data(w, NULL) == NULL);                           \
        CHECK(json_writer_error(w) == (code));                              \
    } while (0)

    /* a member needs an object around it */
    ADD_ERROR(JSON_ERR_USAGE, json_add_int(w, "a", 1));
    ADD_ERROR(JSON_ERR_USAGE, json_add_obj(w, "a"));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_arr(w), json_add_int(w, "a", 1)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_arr(w), json_add_arr(w, "a")));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_put_key(w, "a"), json_add_int(w, "b", 1)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_add_int(w, NULL, 1)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_add_str(w, "a", NULL)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_add_obj(w, "a"), json_end_arr(w)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_add_arr(w, "a"), json_end_obj(w)));
    ADD_ERROR(JSON_ERR_USAGE, (json_begin_obj(w), json_add_arr(w, "a")));
    ADD_ERROR(JSON_ERR_NUMBER, (json_begin_obj(w), json_add_real(w, "a", NAN), json_end_obj(w)));
    ADD_ERROR(JSON_ERR_UTF8, (json_begin_obj(w), json_add_str(w, "a", "\xff"), json_end_obj(w)));
    ADD_ERROR(JSON_ERR_UTF8, (json_begin_obj(w), json_add_int(w, "\xff", 1), json_end_obj(w)));
#undef ADD_ERROR

    /* a NULL writer is a no-op */
    json_add_null(NULL, "k");
    json_add_bool(NULL, "k", true);
    json_add_int(NULL, "k", 1);
    json_add_uint(NULL, "k", 1);
    json_add_real(NULL, "k", 1);
    json_add_str(NULL, "k", "s");
    json_add_strn(NULL, "k", "s", 1);
    json_add_raw(NULL, "k", "1", 1);
    json_add_val(NULL, "k", NULL);
    json_add_obj(NULL, "k");
    json_add_arr(NULL, "k");

    free_writer(p);
    free_writer(w);
    json_free(root);
}

static void build_sample(json_writer *w)
{
    json_begin_obj(w);
    json_add_int(w, "id", 42);
    json_add_str(w, "name", "hi\n");
    json_add_arr(w, "list");
    json_put_real(w, 1.5);
    json_put_null(w);
    json_end_arr(w);
    json_end_obj(w);
}

/* Writers that are not on the heap, and text in memory of the caller. */
/* A parsed value written where the first buffer of the writer ends: members
 * whose text is as long as it can be, at every distance from that end. */
static void test_writer_val_room(void)
{
    static const char *const tails[] = {
        ",\"m\":18446744073709551615}",
        ",\"m\":-9223372036854775808}",
        ",\"m\":\"0123456789abcdefghij\"}",
        ",\"m\":false,\"n\":null}",
        ",\"m\":[18446744073709551615,-9223372036854775808,true,\"s\",1.5]}",
        ",\"e\\n\":18446744073709551615,\"m\":\"e\\n\"}",
    };
    char text[1200];
    size_t t, n, len, raw, wrong = 0;
    json_writer w;
    json_val *doc;

    for (t = 0; t < sizeof(tails) / sizeof(tails[0]); t++) {
        for (n = 940; n < 1040; n++) {
            memcpy(text, "{\"k\":\"", 6);
            memset(text + 6, 'a', n);
            text[6 + n] = '"';
            strcpy(text + 7 + n, tails[t]);
            len = strlen(text);
            for (raw = 0; raw < 2; raw++) {     /* and with the numbers kept as their text */
                doc = json_parse(text, len, raw ? JSON_PARSE_NUM_RAW : 0, NULL);
                json_writer_init(&w, 0);
                json_put_val(&w, doc);
                wrong += doc == NULL || strcmp(text_of(&w), text) != 0;
                json_writer_clear(&w);
                json_free(doc);
            }
        }
    }
    CHECK(wrong == 0);
}

/*
 * A member written in one call takes a shorter way through the writer than
 * a key and a value written in two. Both must give the same text, and fail
 * alike, for keys of every length, with and without something to escape, in
 * buffers that have room for all of it, for some of it and for none.
 */
static void test_writer_add_like_put(void)
{
    static const char *const odd[] = {"", "\"", "\n", "\xc3\xa9"};
    char key[64], one[256], two[256];
    json_writer a, b;
    size_t n, k, room;
    int pretty;
    int bad = 0;

    for (n = 0; n <= 40; n++) {
        for (k = 0; k < sizeof(odd) / sizeof(odd[0]); k++) {
            memset(key, 'k', n);
            strcpy(key + n, odd[k]);
            if (n > 2 && k > 0) {   /* and something to escape in the middle */
                size_t odd_len = strlen(odd[k]);

                memmove(key + n / 2 + odd_len, key + n / 2, n - n / 2 + odd_len + 1);
                memcpy(key + n / 2, odd[k], odd_len);
            }
            for (pretty = 0; pretty < 2; pretty++) {
                for (room = 0; room <= 200; room += room < 100 ? 1 : 50) {
                    const char *ta, *tb;
                    size_t la = 0, lb = 0;

                    json_writer_init_buf(&a, one, room, pretty ? JSON_WRITE_PRETTY : 0);
                    json_writer_init_buf(&b, two, room, pretty ? JSON_WRITE_PRETTY : 0);
                    json_begin_obj(&a);
                    json_begin_obj(&b);
                    json_add_int(&a, key, -12);
                    json_put_key(&b, key), json_put_int(&b, -12);
                    json_add_str(&a, key, key);
                    json_put_key(&b, key), json_put_str(&b, key);
                    json_add_arr(&a, key);
                    json_put_key(&b, key), json_begin_arr(&b);
                    json_end_arr(&a);
                    json_end_arr(&b);
                    json_add_null(&a, key);
                    json_put_key(&b, key), json_put_null(&b);
                    json_end_obj(&a);
                    json_end_obj(&b);
                    ta = json_writer_data(&a, &la);
                    tb = json_writer_data(&b, &lb);
                    bad += json_writer_error(&a) != json_writer_error(&b) || (ta == NULL) != (tb == NULL) ||
                           la != lb || (ta != NULL && memcmp(ta, tb, la) != 0);
                }
            }
        }
    }
    CHECK(bad == 0);
}

static void test_writer_own(void)
{
    static const char want[] = "{\"id\":42,\"name\":\"hi\\n\",\"list\":[1.5,null]}";
    const size_t len = sizeof(want) - 1;
    const char *path = "/tmp/hijson_test_fixed.json";
    json_writer w;
    char buf[128];
    size_t size, n;
    json_val *root;

    /* on the stack, with a buffer that grows */
    json_writer_init(&w, 0);
    build_sample(&w);
    CHECK_STR(json_writer_data(&w, &n), want);
    CHECK(n == len);
    json_writer_reset(&w);
    json_begin_arr(&w);
    for (n = 0; n < 2000; n++)
        json_put_uint(&w, n);
    json_end_arr(&w);
    CHECK(json_writer_data(&w, &n) != NULL && n == 2 + 2000 + 10 + 180 + 2700 + 4000 - 1);
    json_writer_clear(&w);
    json_writer_clear(&w);      /* harmless */
    json_put_int(&w, 7);        /* cleared means empty, and usable again */
    CHECK_STR(text_of(&w), "7");
    json_writer_clear(&w);

    /* in memory of the caller: every size from too small to enough */
    for (size = 0; size <= len + 8; size++) {
        const char *text;

        memset(buf, '#', sizeof(buf));
        json_writer_init_buf(&w, buf, size, 0);
        build_sample(&w);
        text = json_writer_data(&w, &n);
        if (size >= len + 1) {
            CHECK(text == buf && n == len && memcmp(buf, want, len + 1) == 0);
            CHECK(json_writer_error(&w) == JSON_OK);
        } else {
            CHECK(text == NULL && json_writer_error(&w) == JSON_ERR_NOSPACE);
        }
        /* nothing beyond `size` was touched */
        for (n = size; n < sizeof(buf) && buf[n] == '#'; n++)
            ;
        CHECK(n == sizeof(buf));
        json_writer_clear(&w);      /* nothing to free, allowed anyway */
    }

    /* the error sticks until reset, then the same buffer is used again */
    json_writer_init_buf(&w, buf, 16, 0);
    json_begin_arr(&w);
    for (n = 0; n < 100; n++)
        json_put_uint(&w, n);
    json_end_arr(&w);
    CHECK(json_writer_data(&w, NULL) == NULL && json_writer_error(&w) == JSON_ERR_NOSPACE);
    CHECK(json_writer_to_file(&w, path) == -1);
    json_writer_reset(&w);
    json_begin_arr(&w);
    json_put_str(&w, "fits");
    json_end_arr(&w);
    CHECK_STR(json_writer_data(&w, NULL), "[\"fits\"]");
    CHECK(json_writer_data(&w, NULL) == buf);
    CHECK(json_writer_to_file(&w, path) == 0);
    root = json_parse_file(path, 0, NULL);
    CHECK_STR(json_get_str(json_arr_get(root, 0)), "fits");
    json_free(root);
    remove(path);

    /* pretty printing and escaping into a fixed buffer */
    json_writer_init_buf(&w, buf, sizeof(buf), JSON_WRITE_PRETTY | JSON_WRITE_ESCAPE_UNICODE);
    json_begin_arr(&w);
    json_put_str(&w, "\xe4\xb8\xad");
    json_end_arr(&w);
    CHECK_STR(text_of(&w), "[\n    \"\\u4e2d\"\n]");

    /* clearing it frees nothing and leaves it on the same buffer */
    json_writer_init_buf(&w, buf, 8, 0);
    json_put_str(&w, "too long for it");
    CHECK(json_writer_error(&w) == JSON_ERR_NOSPACE);
    json_writer_clear(&w);
    json_put_int(&w, 1234567);
    CHECK(json_writer_data(&w, NULL) == buf && strcmp(buf, "1234567") == 0);
    json_writer_clear(&w);
    json_put_int(&w, 12345678);         /* still 8 bytes and no more */
    CHECK(json_writer_error(&w) == JSON_ERR_NOSPACE);

    /* no buffer at all */
    json_writer_init_buf(&w, NULL, 100, 0);
    json_put_null(&w);
    CHECK(json_writer_data(&w, NULL) == NULL && json_writer_error(&w) == JSON_ERR_NOSPACE);
    json_writer_init_buf(&w, buf, 0, 0);
    json_put_null(&w);
    CHECK(json_writer_error(&w) == JSON_ERR_NOSPACE);
    json_writer_init_buf(&w, buf, 4, 0);
    json_put_null(&w);          /* "null" needs 5 bytes with its NUL */
    CHECK(json_writer_error(&w) == JSON_ERR_NOSPACE);
    json_writer_init_buf(&w, buf, 5, 0);
    json_put_null(&w);
    CHECK_STR(text_of(&w), "null");

    json_writer_init(NULL, 0);
    json_writer_init_buf(NULL, buf, sizeof(buf), 0);
    json_writer_clear(NULL);
}

static void test_writer_pretty(void)
{
    json_writer *w = new_writer(JSON_WRITE_PRETTY);

    json_begin_obj(w);
    json_put_key(w, "a");
    json_put_int(w, 1);
    json_put_key(w, "b");
    json_begin_arr(w);
    json_put_int(w, 1);
    json_put_str(w, "x");
    json_begin_obj(w);
    json_put_key(w, "k");
    json_put_null(w);
    json_end_obj(w);
    json_end_arr(w);
    json_put_key(w, "c");
    json_begin_obj(w);
    json_end_obj(w);
    json_put_key(w, "d");
    json_begin_arr(w);
    json_end_arr(w);
    json_end_obj(w);

    CHECK_STR(text_of(w),
              "{\n"
              "    \"a\": 1,\n"
              "    \"b\": [\n"
              "        1,\n"
              "        \"x\",\n"
              "        {\n"
              "            \"k\": null\n"
              "        }\n"
              "    ],\n"
              "    \"c\": {},\n"
              "    \"d\": []\n"
              "}");
    free_writer(w);

    check_roundtrip("[[1,2],{\"a\":[]}]", 0, JSON_WRITE_PRETTY,
                    "[\n    [\n        1,\n        2\n    ],\n    {\n        \"a\": []\n    }\n]",
                    __LINE__);
    check_roundtrip("3", 0, JSON_WRITE_PRETTY, "3", __LINE__);
}

static void check_put_str(const char *s, size_t n, uint32_t flags, const char *want, int line)
{
    json_writer *w = new_writer(flags);

    json_put_strn(w, s, n);
    checks++;
    if (strcmp(text_of(w), want) != 0) {
        failures++;
        printf("FAIL %s:%d: got [%s] want [%s]\n", __FILE__, line, text_of(w), want);
    }
    free_writer(w);
}

#define CHECK_PUT_STR(s, flags, want) check_put_str((s), sizeof(s) - 1, (flags), (want), __LINE__)

static void test_writer_strings(void)
{
    uint32_t esc = JSON_WRITE_ESCAPE_UNICODE;

    CHECK_PUT_STR("", 0, "\"\"");
    CHECK_PUT_STR("plain text", 0, "\"plain text\"");
    CHECK_PUT_STR("\"\\/\b\f\n\r\t", 0, "\"\\\"\\\\/\\b\\f\\n\\r\\t\"");
    CHECK_PUT_STR("\x01\x1f\x7f", 0, "\"\\u0001\\u001f\x7f\"");
    CHECK_PUT_STR("a\0b", 0, "\"a\\u0000b\"");
    CHECK_PUT_STR("\xe4\xb8\xad\xe6\x96\x87 ok", 0, "\"\xe4\xb8\xad\xe6\x96\x87 ok\"");
    CHECK_PUT_STR("\xf0\x9f\x98\x80", 0, "\"\xf0\x9f\x98\x80\"");
    CHECK_PUT_STR("a\xc3\xa9\"b", 0, "\"a\xc3\xa9\\\"b\"");

    CHECK_PUT_STR("\xc3\xa9\xe4\xb8\xad", esc, "\"\\u00e9\\u4e2d\"");
    CHECK_PUT_STR("x\xf0\x9f\x98\x80y", esc, "\"x\\ud83d\\ude00y\"");
    CHECK_PUT_STR("\xf4\x8f\xbf\xbf", esc, "\"\\udbff\\udfff\"");
    CHECK_PUT_STR("ascii\n", esc, "\"ascii\\n\"");

    /* an empty string may come without an address, as an empty
     * std::string_view does; a length without one is an error */
    {
        char buf[32];
        json_writer w;

        json_writer_init_buf(&w, buf, sizeof(buf), 0);
        json_begin_obj(&w);
        json_add_strn(&w, "a", NULL, 0);
        json_put_key(&w, "b");
        json_put_strn(&w, NULL, 0);
        json_end_obj(&w);
        CHECK_STR(text_of(&w), "{\"a\":\"\",\"b\":\"\"}");
        json_writer_init(&w, esc);          /* the first thing to go in the buffer */
        json_put_strn(&w, NULL, 0);
        CHECK_STR(text_of(&w), "\"\"");
        json_writer_reset(&w);
        json_begin_obj(&w);
        json_add_strn(&w, "a", NULL, 1);
        CHECK(json_writer_error(&w) == JSON_ERR_USAGE);
        json_writer_clear(&w);
    }

    CHECK_PUT_STR("\xff", 0, "<error 4>");
    CHECK_PUT_STR("ab\xc3", 0, "<error 4>");
    CHECK_PUT_STR("\xed\xa0\x80", 0, "<error 4>");
    CHECK_PUT_STR("\xc0\xaf", esc, "<error 4>");
    CHECK(JSON_ERR_UTF8 == 4);

    /* escaped text reads back the same */
    ROUNDTRIP("\"\\u0001\\\"\\\\\\n\\ud83d\\ude00\\u00e9\"", "\"\\u0001\\\"\\\\\\n\xf0\x9f\x98\x80\xc3\xa9\"");
    check_roundtrip("[\"\xf0\x9f\x98\x80\xc3\xa9\"]", 0, esc, "[\"\\ud83d\\ude00\\u00e9\"]",
                    __LINE__);
}

static void check_put_real(double d, const char *want, int line)
{
    json_writer *w = new_writer(0);

    json_put_real(w, d);
    checks++;
    if (strcmp(text_of(w), want) != 0) {
        failures++;
        printf("FAIL %s:%d: got [%s] want [%s]\n", __FILE__, line, text_of(w), want);
    }
    free_writer(w);
}

#define CHECK_PUT_REAL(d, want) check_put_real((d), (want), __LINE__)

/* The text json_put_strn() must give for `n` bytes at `s`, one byte at a
 * time. Only for what the test below puts in a string. */
static size_t escaped_by_hand(char *out, const char *s, size_t n)
{
    char *o = out;
    size_t i;

    *o++ = '"';
    for (i = 0; i < n; i++) {
        if (s[i] == '"' || s[i] == '\\') {
            *o++ = '\\';
            *o++ = s[i];
        } else if (s[i] == '\n') {
            *o++ = '\\';
            *o++ = 'n';
        } else if ((unsigned char)s[i] < 0x20) {
            o += sprintf(o, "\\u%04x", (unsigned)s[i]);
        } else {
            *o++ = s[i];
        }
    }
    *o++ = '"';
    return (size_t)(o - out);
}

/* Strings of every length up to a few words of eight bytes, with one thing
 * to escape at every place in turn, and with none. */
static void test_writer_string_places(void)
{
    static const char *const things[] = {"", "\"", "\\", "\n", "\x01", "\x1f", "\xc3\xa9", "\xe4\xb8\xad"};
    char s[96], want[600], buf[600];
    json_writer w;
    size_t n, at, t, len, want_len;
    int bad = 0;

    for (n = 0; n <= 80; n++) {
        for (at = 0; at <= n; at++) {
            for (t = 0; t < sizeof(things) / sizeof(things[0]); t++) {
                size_t tl = strlen(things[t]);
                size_t i;

                if (at + tl > n)
                    continue;
                for (i = 0; i < n; i++)
                    s[i] = (char)(' ' + (i * 7 + n) % 95);
                for (i = 0; i < n; i++)     /* nothing to escape but what is put there */
                    s[i] = s[i] == '"' || s[i] == '\\' ? '~' : s[i];
                memcpy(s + at, things[t], tl);
                want_len = escaped_by_hand(want, s, n);
                json_writer_init_buf(&w, buf, sizeof(buf), 0);
                json_put_strn(&w, s, n);
                bad += json_writer_data(&w, &len) == NULL || len != want_len || memcmp(buf, want, len) != 0;
                /* and a byte that is no UTF-8 at that place is refused */
                if (n > 0 && at < n) {
                    s[at] = (char)0xff;
                    json_writer_reset(&w);
                    json_put_strn(&w, s, n);
                    bad += json_writer_error(&w) != JSON_ERR_UTF8;
                }
            }
        }
    }
    CHECK(bad == 0);
}

/* Integers at every number of digits, against printf(). */
/* Doubles of every kind, written and read back: by this library and by
 * strtod(), the same bits come back, and no text of fewer digits would do
 * as far as printf() can tell. */
static void test_real_round_trip(void)
{
    uint64_t x = 0x243f6a8885a308d3ull, bits;
    size_t i, wrong = 0;
    char buf[64], tmp[64];
    double d, back;
    json_writer w;
    json_val *v;
    int p, digits;
    char *s;

    for (i = 0; i < 200000; i++) {
        x ^= x << 13, x ^= x >> 7, x ^= x << 17;
        bits = i % 4 == 0 ? x >> (12 + x % 50) : x;     /* a quarter of them below the normal ones */
        if ((bits >> 52 & 0x7ff) == 0x7ff)
            bits &= ~((uint64_t)1 << 62);               /* neither infinite nor not a number */
        memcpy(&d, &bits, sizeof(d));
        json_writer_init_buf(&w, buf, sizeof(buf), 0);
        json_put_real(&w, d);
        s = (char *)json_writer_data(&w, NULL);
        v = s != NULL ? json_parse(s, strlen(s), 0, NULL) : NULL;
        back = json_get_real(v);
        wrong += v == NULL || !json_is_real(v) || memcmp(&back, &d, sizeof(d)) != 0;
        json_free(v);
        if (s == NULL || i % 16 != 0)
            continue;
        back = strtod(s, NULL);
        wrong += memcmp(&back, &d, sizeof(d)) != 0;
        for (digits = 0; *s != '\0' && *s != 'e'; s++)
            digits += (*s >= '1' && *s <= '9') || (*s == '0' && digits > 0);
        for (p = 1; p < digits; p++) {      /* fewer digits, rounded the best way, do not read back */
            snprintf(tmp, sizeof(tmp), "%.*e", p - 1, d);
            wrong += strtod(tmp, NULL) == d && d != 0;
        }
    }
    CHECK(wrong == 0);
}

static void test_writer_integer_digits(void)
{
    char want[32], buf[64];
    json_writer w;
    uint64_t power = 1, state = 88172645463325252u, u;
    int bad = 0;
    int i, k;

    for (i = 0; i < 20000; i++) {
        if (i < 1200) {
            u = (uint64_t)i;                    /* one to four digits, all of them */
        } else if (i < 1260) {
            k = (i - 1200) / 3;                 /* around each power of ten */
            if ((i - 1200) % 3 == 0)
                power = k == 0 ? 1 : power * 10;
            u = power - 1 + (uint64_t)((i - 1200) % 3);
        } else {
            state ^= state << 13, state ^= state >> 7, state ^= state << 17;
            u = state >> (state % 64);          /* any number of digits */
        }
        json_writer_init_buf(&w, buf, sizeof(buf), 0);
        json_put_uint(&w, u);
        sprintf(want, "%llu", (unsigned long long)u);
        bad += strcmp(text_of(&w), want) != 0;
        json_writer_reset(&w);
        json_put_int(&w, (int64_t)u);
        sprintf(want, "%lld", (long long)(int64_t)u);
        bad += strcmp(text_of(&w), want) != 0;
    }
    json_writer_init_buf(&w, buf, sizeof(buf), 0);
    json_put_uint(&w, UINT64_MAX);
    bad += strcmp(text_of(&w), "18446744073709551615") != 0;
    CHECK(bad == 0);
}

static void test_writer_numbers(void)
{
    json_writer *w = new_writer(0);

    json_begin_arr(w);
    json_put_int(w, 0);
    json_put_int(w, INT64_MAX);
    json_put_int(w, INT64_MIN);
    json_put_uint(w, 0);
    json_put_uint(w, UINT64_MAX);
    json_end_arr(w);
    CHECK_STR(text_of(w), "[0,9223372036854775807,-9223372036854775808,0,18446744073709551615]");
    free_writer(w);

    CHECK_PUT_REAL(0.0, "0.0");
    CHECK_PUT_REAL(-0.0, "-0.0");
    CHECK_PUT_REAL(1.0, "1.0");
    CHECK_PUT_REAL(-1.0, "-1.0");
    CHECK_PUT_REAL(1.5, "1.5");
    CHECK_PUT_REAL(0.1, "0.1");
    CHECK_PUT_REAL(0.2, "0.2");
    CHECK_PUT_REAL(0.1 + 0.2, "0.30000000000000004");
    CHECK_PUT_REAL(3.14159, "3.14159");
    CHECK_PUT_REAL(100.0, "100.0");
    CHECK_PUT_REAL(123456789012345.0, "123456789012345.0");
    CHECK_PUT_REAL(1e20, "1e+20");
    CHECK_PUT_REAL(1e-7, "1e-07");
    CHECK_PUT_REAL(5e-324, "5e-324");       /* the fewest digits, also where bits are few */
    CHECK_PUT_REAL(2.2250738585072014e-308, "2.2250738585072014e-308");
    /* a point from 1e-5 to below 1e16, an exponent outside */
    CHECK_PUT_REAL(1e-5, "0.00001");
    CHECK_PUT_REAL(9.999e-6, "9.999e-06");
    CHECK_PUT_REAL(1.2345678901234568e-5, "0.000012345678901234568");
    CHECK_PUT_REAL(9007199254740992.0, "9007199254740992.0");
    CHECK_PUT_REAL(9999999999999998.0, "9999999999999998.0");
    CHECK_PUT_REAL(1e16, "1e+16");
    CHECK_PUT_REAL(12345678901234568.0, "1.2345678901234568e+16");
    CHECK_PUT_REAL(1796227560.123456, "1796227560.123456");
    CHECK_PUT_REAL(1796227560.1234567, "1796227560.1234567");
    CHECK_PUT_REAL(DBL_MAX, "1.7976931348623157e+308");
    CHECK_PUT_REAL(-65.613616999999977, "-65.61361699999998");
    /* around the eight places the search starts at, and the 10^7 it stops at */
    CHECK_PUT_REAL(0.5, "0.5");
    CHECK_PUT_REAL(0.25, "0.25");
    CHECK_PUT_REAL(43250.12, "43250.12");
    CHECK_PUT_REAL(0.0005, "0.0005");
    CHECK_PUT_REAL(0.00001, "0.00001");
    CHECK_PUT_REAL(0.1234567, "0.1234567");
    CHECK_PUT_REAL(0.12345678, "0.12345678");
    CHECK_PUT_REAL(0.123456789, "0.123456789");
    CHECK_PUT_REAL(0.1234567891, "0.1234567891");
    CHECK_PUT_REAL(0.00000001, "1e-08");
    CHECK_PUT_REAL(1.00000001, "1.00000001");
    CHECK_PUT_REAL(1234567.12345678, "1234567.12345678");
    CHECK_PUT_REAL(9999999.5, "9999999.5");
    CHECK_PUT_REAL(9999999.99999999, "9999999.99999999");
    CHECK_PUT_REAL(10000000.5, "10000000.5");
    CHECK_PUT_REAL(12345678.125, "12345678.125");
    CHECK_PUT_REAL(9999999.0, "9999999.0");
    CHECK_PUT_REAL(10000000.0, "10000000.0");
    CHECK_PUT_REAL(-0.5, "-0.5");
    CHECK_PUT_REAL(-1234.5678, "-1234.5678");
    CHECK_PUT_REAL(NAN, "<error 6>");
    CHECK_PUT_REAL(INFINITY, "<error 6>");
    CHECK_PUT_REAL(-INFINITY, "<error 6>");
    CHECK(JSON_ERR_NUMBER == 6);

    ROUNDTRIP("[0, -0, 1.0, 1e2, 1E-2, 0.5e1, 18446744073709551616, -9223372036854775808]",
              "[0,0,1.0,100.0,0.01,5.0,1.8446744073709552e+19,-9223372036854775808]");
}

/* Every misuse must set JSON_ERR_USAGE and stick. */
static void test_writer_usage(void)
{
    json_writer *w = new_writer(0);

#define USAGE_ERROR(calls)                                                  \
    do {                                                                    \
        json_writer_reset(w);                                               \
        calls;                                                              \
        CHECK(json_writer_data(w, NULL) == NULL);                           \
        CHECK(json_writer_error(w) == JSON_ERR_USAGE);                      \
    } while (0)

    USAGE_ERROR((void)0);                                           /* nothing written */
    USAGE_ERROR(json_begin_arr(w));                                 /* unclosed */
    USAGE_ERROR(json_begin_obj(w));
    USAGE_ERROR((json_put_int(w, 1), json_put_int(w, 2)));          /* two top-level values */
    USAGE_ERROR((json_begin_arr(w), json_end_arr(w), json_put_null(w)));
    USAGE_ERROR((json_begin_arr(w), json_end_arr(w), json_begin_arr(w)));
    USAGE_ERROR(json_put_key(w, "k"));                              /* key outside an object */
    USAGE_ERROR((json_begin_arr(w), json_put_key(w, "k")));
    USAGE_ERROR((json_begin_obj(w), json_put_int(w, 1)));           /* value without a key */
    USAGE_ERROR((json_begin_obj(w), json_begin_arr(w)));
    USAGE_ERROR((json_begin_obj(w), json_put_key(w, "a"), json_put_key(w, "b")));
    USAGE_ERROR((json_begin_obj(w), json_put_key(w, "a"), json_end_obj(w)));
    USAGE_ERROR((json_begin_obj(w), json_end_arr(w)));              /* mismatched end */
    USAGE_ERROR((json_begin_arr(w), json_end_obj(w)));
    USAGE_ERROR(json_end_arr(w));
    USAGE_ERROR(json_end_obj(w));
    USAGE_ERROR((json_begin_arr(w), json_end_arr(w), json_end_arr(w)));
    USAGE_ERROR(json_put_str(w, NULL));
    USAGE_ERROR(json_put_strn(w, NULL, 1));
    USAGE_ERROR(json_put_raw(w, NULL, 3));
    USAGE_ERROR(json_put_raw(w, "", 0));
    USAGE_ERROR((json_begin_obj(w), json_put_key(w, NULL)));
#undef USAGE_ERROR

    /* the first error sticks, later calls change nothing */
    json_writer_reset(w);
    json_begin_arr(w);
    json_put_real(w, NAN);
    json_put_int(w, 1);
    json_end_arr(w);
    json_end_obj(w);
    CHECK(json_writer_error(w) == JSON_ERR_NUMBER);
    CHECK(json_writer_data(w, NULL) == NULL);
    CHECK(json_writer_to_file(w, "/tmp/hijson_never_written.json") == -1);

    /* reset clears it */
    json_writer_reset(w);
    CHECK(json_writer_error(w) == JSON_OK);
    json_put_bool(w, true);
    CHECK_STR(text_of(w), "true");
    free_writer(w);

    /* a NULL writer is a no-op everywhere */
    json_writer_reset(NULL);
    json_begin_obj(NULL);
    json_put_key(NULL, "k");
    json_put_keyn(NULL, "k", 1);
    json_put_null(NULL);
    json_put_bool(NULL, true);
    json_put_int(NULL, 1);
    json_put_uint(NULL, 1);
    json_put_real(NULL, 1);
    json_put_str(NULL, "s");
    json_put_strn(NULL, "s", 1);
    json_put_raw(NULL, "1", 1);
    json_put_val(NULL, NULL);
    json_begin_arr(NULL);
    json_end_arr(NULL);
    json_end_obj(NULL);
    CHECK(json_writer_data(NULL, NULL) == NULL);
    CHECK(json_writer_error(NULL) != JSON_OK);
    CHECK(json_writer_to_file(NULL, "/tmp/x") == -1);
}

static void test_put_val(void)
{
    const char *text = "{\"id\":\"abc\",\"params\":[1,-2,3.5,true,false,null,{\"k\":[]}],"
                       "\"big\":18446744073709551615}";
    json_val *doc = parse(text);
    const json_val *root = doc;
    json_writer *w = new_writer(0);

    /* a JSON-RPC style reply that echoes the request id */
    json_begin_obj(w);
    json_put_key(w, "id");
    json_put_val(w, json_obj_get(root, "id"));
    json_put_key(w, "missing");
    json_put_val(w, json_obj_get(root, "nope"));
    json_put_key(w, "echo");
    json_put_val(w, json_obj_get(root, "params"));
    json_end_obj(w);
    CHECK_STR(text_of(w), "{\"id\":\"abc\",\"missing\":null,"
                          "\"echo\":[1,-2,3.5,true,false,null,{\"k\":[]}]}");
    free_writer(w);
    json_free(doc);

    ROUNDTRIP(text, text);
    ROUNDTRIP(" [ ] ", "[]");
    ROUNDTRIP(" { } ", "{}");
    ROUNDTRIP("{\"a\":{\"b\":{\"c\":[[[]]]}}}", "{\"a\":{\"b\":{\"c\":[[[]]]}}}");
    ROUNDTRIP("{\"a\\u0000b\":\"c\\u0000d\"}", "{\"a\\u0000b\":\"c\\u0000d\"}");
    ROUNDTRIP("{\"dup\":1,\"dup\":2}", "{\"dup\":1,\"dup\":2}");
}

static void test_files(void)
{
    const char *path = "/tmp/hijson_test.json";
    json_writer *w = new_writer(JSON_WRITE_PRETTY);
    json_err err;
    json_val *doc;
    const json_val *root;
    FILE *fp;
    bool full = true;
    size_t i;

    json_begin_obj(w);
    json_put_key(w, "port");
    json_put_int(w, 8080);
    json_put_key(w, "hosts");
    json_begin_arr(w);
    for (i = 0; i < 2000; i++)      /* larger than one read buffer */
        json_put_str(w, "host.example.com");
    json_end_arr(w);
    json_end_obj(w);
    CHECK(json_writer_to_file(w, path) == 0);
    errno = 0;
    CHECK(json_writer_to_file(w, "/nonexistent-dir/x.json") == -1 && errno != 0);
    errno = 0;
    CHECK(json_writer_to_file(w, NULL) == -1 && errno == EINVAL);
    CHECK(json_writer_error(w) == JSON_OK);
    CHECK(json_writer_error(w) == JSON_OK);         /* the text is not at fault */
    CHECK(json_writer_to_file(w, path) == 0);       /* and can be written elsewhere */

    /* A full disk, where the system has a file that plays one. This long
     * text fails when it is written, a short one only when the file is
     * closed. The writer is not at fault either time. */
    fp = fopen("/dev/full", "wb");
    if (fp != NULL) {
        json_writer small;

        fclose(fp);
        json_writer_init(&small, 0);
        json_put_int(&small, 1);
        errno = 0;
        full = json_writer_to_file(w, "/dev/full") == -1 && errno == ENOSPC;
        errno = 0;
        full = full && json_writer_to_file(&small, "/dev/full") == -1 && errno == ENOSPC;
        full = full && json_writer_error(w) == JSON_OK && json_writer_error(&small) == JSON_OK;
        json_writer_clear(&small);
    }
    CHECK(full);

    doc = json_parse_file(path, 0, &err);
    root = doc;
    CHECK(doc != NULL && err.code == JSON_OK);
    CHECK(json_get_int(json_obj_get(root, "port")) == 8080);
    CHECK(json_arr_size(json_obj_get(root, "hosts")) == 2000);
    CHECK_STR(json_get_str(json_arr_get(json_obj_get(root, "hosts"), 1999)), "host.example.com");
    json_free(doc);
    free_writer(w);

    doc = json_parse_file("/nonexistent-dir/x.json", 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_IO && err.msg != NULL);
    errno = 0;
    doc = json_parse_file(".", 0, &err);        /* a directory: opened or not, it cannot be read */
    CHECK(doc == NULL && err.code == JSON_ERR_IO && errno != 0);
    doc = json_parse_file(NULL, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_IO);

    fp = fopen(path, "wb");
    fputs("{\n  \"a\": [1, 2,\n  }\n", fp);
    fclose(fp);
    doc = json_parse_file(path, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX && err.line == 3 && err.col == 3);

    fp = fopen(path, "wb");
    fclose(fp);
    doc = json_parse_file(path, 0, &err);       /* empty file */
    CHECK(doc == NULL && err.code == JSON_ERR_SYNTAX);

    fp = fopen(path, "wb");
    fputs("12.5", fp);
    fclose(fp);
    doc = json_parse_file(path, JSON_PARSE_NUM_RAW, &err);
    CHECK_STR(json_get_str(doc), "12.5");
    json_free(doc);
    remove(path);
}

/* xorshift64*, good enough to generate test data */
static uint64_t rng_state = 0x9e3779b97f4a7c15ull;

static uint64_t rng(void)
{
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return rng_state * 0x2545f4914f6cdd1dull;
}

/* Any finite double must survive write + parse bit for bit. */
static void test_real_roundtrip(void)
{
    json_writer *w = new_writer(0);
    int i, bad = 0;

    for (i = 0; i < 200000; i++) {
        uint64_t bits = rng();
        double d, back;
        json_val *doc;
        size_t len;
        const char *text;

        if (i % 4 == 0)     /* mix in "ordinary" values */
            d = (double)(int64_t)(rng() % 2000000 - 1000000) / (double)(1 << (rng() % 20));
        else if (i % 4 == 1)
            d = (double)(int64_t)(rng() % 200000000) / 1e4;
        else
            memcpy(&d, &bits, sizeof(d));
        if (!isfinite(d))
            continue;

        json_writer_reset(w);
        json_put_real(w, d);
        text = json_writer_data(w, &len);
        doc = text ? json_parse(text, len, 0, NULL) : NULL;
        back = json_get_real(doc);
        if (doc == NULL || !json_is_real(doc) ||
            memcmp(&d, &back, sizeof(d)) != 0) {
            if (bad++ < 5)
                printf("FAIL real roundtrip: %.17g -> %s\n", d, text ? text : "(error)");
        }
        json_free(doc);
    }
    CHECK(bad == 0);
    free_writer(w);
}

/* Parsed reals must match strtod() on the same text. */
static void test_real_vs_strtod(void)
{
    char text[64];
    int i, bad = 0;

    for (i = 0; i < 300000; i++) {
        int ndigits = 1 + (int)(rng() % 20);
        int point = (int)(rng() % (unsigned)(ndigits + 1));
        int n = 0, j;
        double want, got;
        json_val *doc;

        if (rng() % 2)
            text[n++] = '-';
        if (point == 0)
            text[n++] = '0';
        for (j = 0; j < ndigits; j++) {
            if (j == point)
                text[n++] = '.';
            text[n++] = (char)('0' + (j == 0 && point > 1 ? 1 + rng() % 9 : rng() % 10));
        }
        if (point == ndigits)
            n += sprintf(text + n, ".0");
        if (rng() % 2)
            n += sprintf(text + n, "e%d", (int)(rng() % 700) - 350);
        text[n] = '\0';

        want = strtod(text, NULL);
        doc = json_parse(text, (size_t)n, 0, NULL);
        got = json_get_real(doc);
        if (isfinite(want) ? (doc == NULL || memcmp(&want, &got, sizeof(got)) != 0)
                           : doc != NULL) {
            if (bad++ < 5)
                printf("FAIL strtod mismatch: %s -> %.17g, strtod %.17g\n", text, got, want);
        }
        json_free(doc);
    }
    CHECK(bad == 0);
}

static void test_int_roundtrip(void)
{
    json_writer *w = new_writer(0);
    int i, bad = 0;

    for (i = 0; i < 100000; i++) {
        uint64_t u = rng() >> (rng() % 64);
        int64_t s = (int64_t)(rng() >> (rng() % 64)) * (rng() % 2 ? 1 : -1);
        json_val *doc;
        const json_val *root;
        size_t len;
        const char *text;

        json_writer_reset(w);
        json_begin_arr(w);
        json_put_uint(w, u);
        json_put_int(w, s);
        json_end_arr(w);
        text = json_writer_data(w, &len);
        doc = json_parse(text, len, 0, NULL);
        root = doc;
        if (json_get_uint(json_arr_get(root, 0)) != u || json_get_int(json_arr_get(root, 1)) != s ||
            !json_is_uint(json_arr_get(root, 0)) || !json_is_int(json_arr_get(root, 1)))
            bad++;
        json_free(doc);
    }
    CHECK(bad == 0);
    free_writer(w);
}

/* Numbers must not depend on the locale's decimal point. */
/* Read and write reals under the first of `names` that is installed and
 * whose decimal point is not a '.'. Returns false if there is none. */
static bool locale_case(const char *const *names, size_t point_bytes)
{
    const char *text = "[0.1234567890123456789, 1.5e-7, 1.234567890123456789, "
                       "123456789012345678901234567890, -0.000001234567890123456789]";
    json_val *doc, *back;
    json_writer *w;
    size_t len;
    int i;

    for (i = 0; names[i] != NULL; i++) {
        if (setlocale(LC_NUMERIC, names[i]) != NULL &&
            strlen(localeconv()->decimal_point) == point_bytes &&
            strcmp(localeconv()->decimal_point, ".") != 0)
            break;
    }
    if (names[i] == NULL) {
        setlocale(LC_NUMERIC, "C");
        return false;
    }

    doc = parse(text);
    CHECK(json_get_real(json_arr_get(doc, 0)) == 0.1234567890123456789);
    CHECK(json_get_real(json_arr_get(doc, 1)) == 1.5e-7);
    CHECK(json_get_real(json_arr_get(doc, 2)) == 1.234567890123456789);
    CHECK(json_get_real(json_arr_get(doc, 3)) == 123456789012345678901234567890.0);
    CHECK(json_get_real(json_arr_get(doc, 4)) == -0.000001234567890123456789);
    w = new_writer(0);
    json_put_val(w, doc);
    CHECK_STR(text_of(w), "[0.12345678901234568,1.5e-07,1.2345678901234567,"
                          "1.2345678901234568e+29,-1.2345678901234567e-06]");

    /* what was written is JSON again, and gives the same numbers */
    back = json_parse(text_of(w), strlen(text_of(w)), 0, NULL);
    CHECK(json_arr_size(back) == 5);
    for (i = 0; i < 5; i++)
        CHECK(json_get_real(json_arr_get(back, (size_t)i)) == json_get_real(json_arr_get(doc, (size_t)i)));
    json_free(back);

    json_writer_reset(w);
    json_begin_arr(w);
    json_put_real(w, 2.5);
    json_put_real(w, 0.1 + 0.2);        /* 17 digits, through snprintf() */
    json_put_real(w, 1e300);
    json_put_real(w, -1.0 / 3);
    json_end_arr(w);
    CHECK_STR(text_of(w), "[2.5,0.30000000000000004,1e+300,-0.3333333333333333]");
    (void)json_writer_data(w, &len);
    CHECK(len == strlen("[2.5,0.30000000000000004,1e+300,-0.3333333333333333]"));
    free_writer(w);
    json_free(doc);
    setlocale(LC_NUMERIC, "C");
    return true;
}

/* strtod() and snprintf() follow the locale, JSON does not. `make test`
 * builds the two locales used here; elsewhere they may not be installed. */
static void test_locale(void)
{
    static const char *const comma[] = {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "de_DE", NULL};
    static const char *const wide[] = {"ps_AF.UTF-8", "ps_AF.utf8", "ps_AF", NULL};

    if (!locale_case(comma, 1))
        printf("note: no locale with a decimal comma, that test is skipped\n");
    if (!locale_case(wide, 2))      /* U+066B, two bytes in UTF-8 */
        printf("note: no locale with a decimal point of two bytes, that test is skipped\n");
}

/* A document large enough to make every internal array grow many times. */
/* Parse "0." followed by `zeros` zeros, a 5 and `exp`. Returns the value, or
 * NAN with the error code in `*code` when the text is refused. */
static double parse_small(size_t zeros, const char *exp, int *code)
{
    size_t len = 2 + zeros + 1 + strlen(exp);
    char *text = malloc(len + 1);
    json_err err;
    json_val *doc;
    double d = NAN;

    memcpy(text, "0.", 2);
    memset(text + 2, '0', zeros);
    text[2 + zeros] = '5';
    strcpy(text + 3 + zeros, exp);
    doc = json_parse(text, len, 0, &err);
    if (json_is_real(doc))
        d = json_get_real(doc);
    *code = err.code;
    json_free(doc);
    free(text);
    return d;
}

/* Numbers too long to count their digits in an int, and sizes that cannot
 * be: the answer is still right, or an error, never something else. */
static void test_extremes(void)
{
    json_writer w;
    json_err err;
    json_val *doc;
    char buf[16];
    char *text;
    int code;

    /* 99,999 places after the point are counted, 100,001 are not */
    CHECK(parse_small(99998, "e99999", &code) == 5.0);
    CHECK(parse_small(99999, "e100000", &code) == 5.0);
    CHECK(parse_small(100000, "e100001", &code) == 5.0);
    CHECK(parse_small(100000, "e100000", &code) == 0.5);
    CHECK(parse_small(100001, "e100000", &code) == 0.05);
    CHECK(parse_small(100001, "e100003", &code) == 50.0);
    CHECK(parse_small(250000, "e250001", &code) == 5.0);
    CHECK(parse_small(250000, "", &code) == 0.0 && code == JSON_OK);

    /* the same for an exponent of more digits than are kept */
    CHECK(isnan(parse_small(99998, "e1000001", &code)) && code == JSON_ERR_NUMBER);
    CHECK(isnan(parse_small(5, "e999999999999", &code)) && code == JSON_ERR_NUMBER);
    CHECK(parse_small(99998, "e-1000001", &code) == 0.0 && code == JSON_OK);
    CHECK(parse_small(5, "e-999999999999", &code) == 0.0 && code == JSON_OK);
    CHECK(parse_small(5, "e0000000000000000000007", &code) == 50.0);     /* zeros do not count */

    /* 100,001 digits before the point */
    text = malloc(100020);
    text[0] = '1';
    memset(text + 1, '0', 100000);
    strcpy(text + 100001, "e-100000");
    doc = json_parse(text, strlen(text), 0, &err);
    CHECK(json_get_real(doc) == 1.0);
    json_free(doc);
    text[100001] = '\0';
    doc = json_parse(text, 100001, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_NUMBER);
    doc = json_parse(text, 100001, JSON_PARSE_NUM_RAW, &err);       /* fine as text */
    CHECK(json_get_len(doc) == 100001);
    json_free(doc);
    free(text);

    /* a length that leaves no room for the copy: refused before `data` is read */
    doc = json_parse("1", SIZE_MAX, 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_NOMEM);
    doc = json_parse("1", SIZE_MAX - sizeof(json_val), 0, &err);
    CHECK(doc == NULL && err.code == JSON_ERR_NOMEM);

    /* a string or a fragment of more than half the address space */
    json_writer_init(&w, 0);
    json_put_strn(&w, "x", SIZE_MAX / 2 + 10);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_reset(&w);
    json_put_raw(&w, "1", SIZE_MAX / 2 + 10);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_clear(&w);
    json_writer_init_buf(&w, buf, sizeof(buf), 0);
    json_put_strn(&w, "x", SIZE_MAX / 2 + 10);
    CHECK(json_writer_error(&w) == JSON_ERR_NOSPACE);

    /* a length to which nothing can be added */
    json_writer_init(&w, 0);
    json_put_strn(&w, "x", SIZE_MAX);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_reset(&w);
    json_put_strn(&w, "x", SIZE_MAX - 1);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_reset(&w);
    json_begin_obj(&w);
    json_put_keyn(&w, "k", SIZE_MAX);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_reset(&w);
    json_put_raw(&w, "1", SIZE_MAX);
    CHECK(json_writer_error(&w) == JSON_ERR_NOMEM);
    json_writer_reset(&w);
    json_put_int(&w, 7);                /* and it still works */
    CHECK_STR(text_of(&w), "7");
    json_writer_clear(&w);
}

/* The key of member `i`, in six shapes so that lengths and bytes vary. */
static size_t make_key(char *key, size_t i)
{
    switch (i % 6) {
    case 0:
        return (size_t)sprintf(key, "k%zu", i);
    case 1:
        return (size_t)sprintf(key, "%zu", i);
    case 2:
        return (size_t)sprintf(key, "a_rather_long_key_number_%zu", i);
    case 3:
        return (size_t)sprintf(key, "quote\"tab\t%zu", i);          /* escaped in the text */
    case 4:
        return (size_t)sprintf(key, "\xe9\x94\xae%zu", i);          /* outside ASCII */
    default:
        key[0] = 'n';
        key[1] = '\0';                                              /* a NUL inside */
        return 2 + (size_t)sprintf(key + 2, "%zu", i);
    }
}

/* Objects on both sides of the size from which the parser adds an index:
 * a lookup has to give the same answer either way. */
static void test_large_objects(void)
{
    static const size_t sizes[] = {1, 2, 12, 63, 64, 65, 66, 100, 127, 128, 129, 1000, 5000};
    json_writer *w = new_writer(0);
    json_val *doc;
    const json_val *v, *inner;
    const char *text, *str;
    char key[64];
    char *copy, *buf;
    uint64_t u;
    size_t s, i, j, n, len, klen;
    int wrong;

    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        n = sizes[s];
        json_writer_reset(w);
        json_begin_obj(w);
        for (i = 0; i < n; i++) {
            klen = make_key(key, i);
            json_put_keyn(w, key, klen);
            json_put_uint(w, i);
        }
        json_end_obj(w);
        text = json_writer_data(w, &len);
        copy = malloc(len + 1);
        buf = malloc(len + 1);
        memcpy(copy, text, len + 1);
        memcpy(buf, text, len + 1);
        doc = s % 2 ? json_parse_inplace(buf, len, 0, NULL) : json_parse(copy, len, 0, NULL);
        CHECK(json_obj_size(doc) == n);

        wrong = 0;
        for (i = 0; i < n; i++) {
            klen = make_key(key, i);
            v = json_obj_getn(doc, key, klen);
            wrong += v == NULL || v != json_obj_val(doc, i) || json_get_uint(v) != i;
            wrong += strcmp(json_obj_key(doc, i), key) != 0;        /* the order is kept */
            key[klen] = '!';                                        /* no key has one */
            wrong += json_obj_getn(doc, key, klen + 1) != NULL;
            key[klen - 1] = '!';
            wrong += json_obj_getn(doc, key, klen) != NULL;
        }
        CHECK(wrong == 0);
        CHECK(json_obj_get(doc, "") == NULL && json_obj_get(doc, "absent") == NULL);
        CHECK(json_obj_getn(doc, "k0", 1) == NULL && json_obj_get(doc, NULL) == NULL);
        CHECK(json_obj_get_uint(doc, "k0", &u) == 0 && u == 0);

        json_writer_reset(w);
        json_put_val(w, doc);                   /* and it is written back as it was */
        CHECK(strcmp(text_of(w), copy) == 0);
        json_free(doc);
        free(copy);
        free(buf);
    }

    /* of two equal keys the first one is found, wherever the second one is */
    json_writer_reset(w);
    json_begin_obj(w);
    for (i = 0; i < 200; i++) {
        sprintf(key, "k%zu", i % 150);          /* k0 to k49 come back at the end */
        json_add_uint(w, key, i);
    }
    json_add_str(w, "", "empty");
    json_add_str(w, "", "again");
    json_end_obj(w);
    doc = parse(text_of(w));
    CHECK(json_obj_size(doc) == 202);
    wrong = 0;
    for (i = 0; i < 150; i++) {
        sprintf(key, "k%zu", i);
        v = json_obj_get(doc, key);
        wrong += v != json_obj_val(doc, i) || json_get_uint(v) != i;
    }
    CHECK(wrong == 0);
    CHECK(json_obj_get_str(doc, "", &str) == 0 && strcmp(str, "empty") == 0);
    json_free(doc);

    /* one key, many times */
    json_writer_reset(w);
    json_begin_obj(w);
    for (i = 0; i < 300; i++)
        json_add_uint(w, "same", i + 1);
    json_end_obj(w);
    doc = parse(text_of(w));
    CHECK(json_obj_size(doc) == 300 && json_obj_get(doc, "same") == json_obj_val(doc, 0));
    CHECK(json_obj_get(doc, "sam") == NULL && json_obj_get(doc, "same!") == NULL);
    json_free(doc);

    /* large objects inside a large object, directly and in an array */
    json_writer_reset(w);
    json_begin_obj(w);
    for (i = 0; i < 70; i++) {
        sprintf(key, "k%zu", i);
        if (i == 5) {
            json_add_obj(w, key);
        } else if (i == 6) {
            json_add_arr(w, key);
            json_begin_obj(w);
            json_end_obj(w);
            json_begin_obj(w);
        } else {
            json_add_uint(w, key, i);
            continue;
        }
        for (j = 0; j < 80; j++) {
            sprintf(key, "in%zu", j);
            json_add_uint(w, key, 1000 + j);
        }
        json_end_obj(w);
        if (i == 6)
            json_end_arr(w);
    }
    json_end_obj(w);
    doc = parse(text_of(w));
    CHECK(json_obj_size(doc) == 70 && json_obj_get_uint(doc, "k69", &u) == 0 && u == 69);
    wrong = 0;
    for (i = 0; i < 2; i++) {
        inner = i ? json_arr_get(json_obj_get(doc, "k6"), 1) : json_obj_get(doc, "k5");
        wrong += json_obj_size(inner) != 80;
        for (j = 0; j < 80; j++) {
            sprintf(key, "in%zu", j);
            wrong += json_get_uint(json_obj_get(inner, key)) != 1000 + j;
        }
        wrong += json_obj_get(inner, "k69") != NULL;    /* a key of the outer one */
    }
    CHECK(wrong == 0);
    CHECK(json_obj_size(json_arr_get(json_obj_get(doc, "k6"), 0)) == 0);
    CHECK(json_obj_get(json_arr_get(json_obj_get(doc, "k6"), 0), "in0") == NULL);
    json_free(doc);
    free_writer(w);
}

static void test_large(void)
{
    json_writer *w = new_writer(0);
    json_val *doc;
    const json_val *root, *v;
    size_t len, i, n = 0;
    const char *text;
    char *copy;

    json_begin_arr(w);
    for (i = 0; i < 50000; i++) {
        json_begin_obj(w);
        json_put_key(w, "id");
        json_put_uint(w, i);
        json_put_key(w, "name");
        json_put_str(w, "some \"quoted\" name \xe4\xb8\xad");
        json_put_key(w, "tags");
        json_begin_arr(w);
        json_put_real(w, (double)i / 8);
        json_put_null(w);
        json_end_arr(w);
        json_end_obj(w);
    }
    json_end_arr(w);
    text = json_writer_data(w, &len);
    CHECK(text != NULL);

    doc = json_parse(text, len, 0, NULL);
    root = doc;
    CHECK(json_arr_size(root) == 50000);
    json_arr_foreach(root, i, v) {
        if (json_get_uint(json_obj_get(v, "id")) == i &&
            json_get_real(json_arr_get(json_obj_get(v, "tags"), 0)) == (double)i / 8 &&
            json_get_len(json_obj_get(v, "name")) == 22)
            n++;
    }
    CHECK(n == 50000);

    /* and it reads back to the same text */
    copy = malloc(len + 1);
    memcpy(copy, text, len + 1);
    json_writer_reset(w);
    json_put_val(w, root);
    CHECK_STR(text_of(w), copy);
    free(copy);
    json_free(doc);
    free_writer(w);
}

int main(void)
{
    test_scalars();
    test_numbers();
    test_strings();
    test_containers();
    test_obj_getters();
    test_arr_getters();
    test_foreach();
    test_null_safety();
    test_type_mismatch();
    test_whitespace();
    test_string_lengths();
    test_string_pieces();
    test_write_back();
    test_cstrings();
    test_text_ends();
    test_integer_digits();
    test_container_sizes();
    test_free();
    test_errors();
    test_put_val_tree();
    test_depth();
    test_raw_numbers();
    test_inplace();
    test_writer_basic();
    test_writer_add();
    test_writer_add_like_put();
    test_writer_val_room();
    test_writer_own();
    test_writer_pretty();
    test_writer_strings();
    test_writer_string_places();
    test_writer_numbers();
    test_writer_integer_digits();
    test_real_round_trip();
    test_writer_usage();
    test_put_val();
    test_files();
    test_real_roundtrip();
    test_real_vs_strtod();
    test_int_roundtrip();
    test_locale();
    test_extremes();
    test_large_objects();
    test_large();

    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
