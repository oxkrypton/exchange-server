/*
 * Conformance helper for JSONTestSuite: parses each file given on the
 * command line and prints one line per file:
 *
 *     y <path>    accepted
 *     n <path>    rejected
 *     ! <path>    accepted, but writing it back and parsing again did not
 *                 reproduce the same text
 */

#include "hijson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path, size_t *len)
{
    FILE *fp = fopen(path, "rb");
    char *buf;
    long size;

    if (fp == NULL)
        return NULL;
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    buf = malloc(size > 0 ? (size_t)size : 1);
    *len = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    return buf;
}

/* Write `doc`, parse the result, write again: both texts must be equal. */
static int stable(const json_val *doc, uint32_t wflags)
{
    json_writer w1, w2;
    size_t n1 = 0, n2 = 0;
    const char *s1, *s2;
    json_val *again;
    int ok;

    json_writer_init(&w1, wflags);
    json_writer_init(&w2, wflags);
    json_put_val(&w1, doc);
    s1 = json_writer_data(&w1, &n1);
    again = s1 ? json_parse(s1, n1, 0, NULL) : NULL;
    json_put_val(&w2, again);
    s2 = json_writer_data(&w2, &n2);
    ok = s1 != NULL && again != NULL && s2 != NULL && n1 == n2 && memcmp(s1, s2, n1) == 0;
    json_free(again);
    json_writer_clear(&w1);
    json_writer_clear(&w2);
    return ok;
}

int main(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        size_t len = 0;
        char *text = read_file(argv[i], &len);
        char *copy;
        json_val *doc, *inplace, *from_file;
        char verdict;

        if (text == NULL) {
            printf("? %s\n", argv[i]);
            continue;
        }
        doc = json_parse(text, len, 0, NULL);

        /* the three entry points must agree */
        copy = malloc(len + 1);
        memcpy(copy, text, len);
        copy[len] = '\0';
        inplace = json_parse_inplace(copy, len, 0, NULL);
        from_file = json_parse_file(argv[i], 0, NULL);

        verdict = doc ? 'y' : 'n';
        if ((doc == NULL) != (inplace == NULL) || (doc == NULL) != (from_file == NULL))
            verdict = '!';
        else if (doc != NULL && (!stable(doc, 0) || !stable(inplace, JSON_WRITE_PRETTY) ||
                                 !stable(from_file, JSON_WRITE_ESCAPE_UNICODE)))
            verdict = '!';
        printf("%c %s\n", verdict, argv[i]);

        json_free(doc);
        json_free(inplace);
        json_free(from_file);
        free(copy);
        free(text);
    }
    return 0;
}
