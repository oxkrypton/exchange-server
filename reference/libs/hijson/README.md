# hijson

A small JSON library for C with a clean, elegant API and high performance in ordinary use. It is one header and one source file, about 4,000 lines together, with no dependency other than the standard library.

Reading parses a text into an immutable tree of values and returns its root. Every value and every string belongs to the root and is released by a single `json_free()`. Writing goes through a `json_writer` that emits text directly, without building a tree first.

The API is in the style of jansson, with every name starting with `json_`. Ordinary use is the messages a server exchanges: on those it is about twenty times faster than jansson and about as fast as yyjson: a small message is parsed with a single allocation instead of one per value, and a message is written without building a tree at all. On large files yyjson, which is more than five times the size, is still faster, by up to two times.

The parser is strict. It accepts RFC 8259 JSON in UTF-8 and nothing else.

`hijson.h` is the reference: every function is documented there.

## Use

Copy `hijson.h` and `hijson.c` into your project and compile them with it. They need a C99 compiler. There is nothing to configure.

## Reading

```c
const char *text = "{\"id\": 42, \"user\": {\"name\": \"haipo\"}, \"tags\": [\"a\", \"b\"]}";
json_err err;
json_val *root = json_parse(text, strlen(text), 0, &err);
if (root == NULL) {
    fprintf(stderr, "line %zu, column %zu: %s\n", err.line, err.col, err.msg);
    return;
}

int64_t id = json_get_int(json_obj_get(root, "id"));
const char *name = json_get_str(json_obj_get(json_obj_get(root, "user"), "name"));

size_t i;
const json_val *tag;
json_arr_foreach(json_obj_get(root, "tags"), i, tag)
    printf("%s\n", json_get_str(tag));

json_free(root);        /* `name` and `tag` are gone with it */
```

- **Queries never fail.** Each one accepts NULL and returns NULL, 0 or false when the value is missing or has another type. This is why the lookups above are chained without a check in between. Use the `json_is_xxx()` functions when the difference between a missing value and a zero matters.
- **The root owns everything.** `json_parse()` returns the only pointer that is not `const`, and `json_free()` takes only that one, so the compiler warns when a value from inside the tree is passed to it. There is no reference counting: every value and string lives until `json_free(root)`, and what has to outlive it must be copied.
- **Arrays are indexed in O(1)** with `json_arr_size()` and `json_arr_get()`.
- **The loops evaluate the array or object once**, so it can be a lookup, as with `tags` above.
- **Objects keep the order of their keys.** When a key appears twice, `json_obj_get()` returns the first one. `json_obj_key()` and `json_obj_val()` reach a pair by position, and `json_obj_foreach` walks all of them.
- **A lookup compares the keys one by one** in an object of up to 64 keys, which is the fastest way for the objects of ordinary messages. A larger object is given an index when it is parsed, and a lookup in it takes about the same time whatever its size.
- **Strings are NUL-terminated UTF-8.** `json_get_len()` gives the length in bytes, which is needed for a string that contains `\u0000`.
- **`json_parse()` copies the text.** `json_parse_inplace()` parses a buffer in place instead and saves the copy. It modifies the buffer, which from then on belongs to the values: until `json_free()` it has to stay where it is and must not be changed. It also has to end with a NUL that `len` does not count: `data[len] == '\0'`.

To read a member of an object and check it in the same call:

```c
int64_t id;
int64_t limit = 100;

if (json_obj_get_int(request, "id", &id) < 0)   /* required */
    return bad_request("id must be an integer");
json_obj_get_int(request, "limit", &limit);     /* optional, 100 if there is none */
```

`json_obj_get_bool()`, `json_obj_get_int()`, `json_obj_get_uint()`, `json_obj_get_real()` and `json_obj_get_str()` return 0 and store the value when the object has the key and its value has that type. Otherwise they return -1 and leave the variable as it was.

The same exists for an item of an array, by position: `json_arr_get_bool()`, `json_arr_get_int()`, `json_arr_get_uint()`, `json_arr_get_real()` and `json_arr_get_str()`, as in `json_arr_get_int(params, 0, &id)`.

## Writing

```c
json_writer w;

json_writer_init(&w, 0);                /* or JSON_WRITE_PRETTY */
json_begin_obj(&w);
json_add_int(&w, "id", 42);
json_add_real(&w, "price", 1.5);
json_add_arr(&w, "tags");
json_put_str(&w, "a");
json_put_str(&w, "b");
json_end_arr(&w);
json_end_obj(&w);

size_t len;
const char *out = json_writer_data(&w, &len);   /* {"id":42,"price":1.5,"tags":["a","b"]} */
if (out == NULL)
    fprintf(stderr, "writer error %d\n", json_writer_error(&w));

json_writer_clear(&w);                  /* frees the text */
```

- **Two families of calls.** `json_put_xxx()` writes one value: an item of an array, or the top-level value. `json_add_xxx()` writes one member of an object, the key and its value together. `json_add_obj()` and `json_add_arr()` write the key and begin the container, which is closed by `json_end_obj()` or `json_end_arr()` as usual. `json_put_key()` writes a key alone, for the rare value that takes several steps.
- **Errors stick.** A call in the wrong place (a value in an object without a key, an end that does not match), a string that is not UTF-8, a NaN, or running out of memory sets an error on the writer, and every later call does nothing. Only the result needs a check.
- **The writer handles the syntax**: commas, quoting, escaping and indentation.
- **`json_put_raw()` appends bytes as they are**, for a value that is already JSON, such as a decimal amount kept as text.
- **`json_writer_reset()` starts a new value** in the same buffer, so one writer can serve a whole loop.

A writer is a variable of yours, a little over 100 bytes. Its text grows on the heap as above, or goes to memory of your own:

```c
char buf[4096];
json_writer w;

json_writer_init_buf(&w, buf, sizeof(buf), 0);
json_begin_obj(&w);
json_add_int(&w, "id", 42);
json_end_obj(&w);

const char *out = json_writer_data(&w, &len);   /* out == buf */
if (out == NULL && json_writer_error(&w) == JSON_ERR_NOSPACE)
    fprintf(stderr, "the reply does not fit\n");
```

With `json_writer_init_buf()` nothing is ever allocated and nothing has to be freed, which suits writing straight into a send buffer. Text that does not fit is an error, and the buffer is never overrun.

## Changing what was parsed

Parsed values are immutable, and there is no function that sets or removes one. To change a JSON text, write a new one. `json_put_val()` and `json_add_val()` copy a parsed value, with everything under it, into a writer, so each part that stays the same costs one line.

```c
/* reply with the id of the request, whatever its type */
json_begin_obj(w);
json_add_val(w, "id", json_obj_get(request, "id"));     /* null if there is none */
json_add_bool(w, "result", true);
json_end_obj(w);
```

This is the largest difference from jansson. A function that used to return a `json_t *` for its caller to attach now takes the writer and writes into it.

## Numbers

| Text | Read as |
|------|---------|
| An integer that fits in `int64_t` | `json_is_int()`, `json_get_int()` |
| An integer that fits in `uint64_t` | `json_is_uint()`, `json_get_uint()` |
| A number with a fraction or an exponent, or an integer too large for 64 bits | `json_is_real()`, `json_get_real()` |
| A number too large for a double, such as `1e400` | a parse error, `JSON_ERR_NUMBER` |

An integer from 0 to `INT64_MAX` is both an int and a uint. `json_get_real()` returns any number as a double.

With the flag `JSON_PARSE_NUM_RAW` numbers are not converted at all. `json_is_num()` is true and `json_get_str()` returns the text as it was written, so `1.10` stays `1.10` and an integer of any length keeps all its digits. `json_put_val()` writes such a number back unchanged.

`json_put_real()` writes the shortest text that reads back as exactly the same double: `0.1`, `1.0`, `65.25`. From 1e-5 to below 1e16 the text has a point, and outside that range an exponent: `1e-06`, `1.5e+16`.

## Files

```c
json_val *root = json_parse_file("config.json", 0, &err);

if (json_writer_to_file(&w, "config.json") < 0)
    fprintf(stderr, "cannot write config.json\n");
```

Both read or write the whole file at once.

## Errors

A failed parse returns NULL and fills in the `json_err` it was given: `code`, the byte offset `pos`, `line` and `col` (both starting at 1), and `msg`, a short text in English. A writer reports its error through `json_writer_error()`. The functions that return an `int` to say whether they succeeded, `json_obj_get_xxx()`, `json_arr_get_xxx()` and `json_writer_to_file()`, return 0 on success and -1 on failure.

| Code | Meaning |
|------|---------|
| `JSON_ERR_NOMEM` | Out of memory. |
| `JSON_ERR_IO` | A file could not be read or written. |
| `JSON_ERR_SYNTAX` | The text is not JSON. |
| `JSON_ERR_UTF8` | A string is not valid UTF-8. |
| `JSON_ERR_DEPTH` | Arrays and objects are nested deeper than `JSON_MAX_DEPTH`. |
| `JSON_ERR_NUMBER` | A number is too large for a double, or a NaN or an infinity was given to the writer. |
| `JSON_ERR_USAGE` | The writer was called in an order that cannot produce JSON, or `json_parse()` was given NULL for a text, or `json_parse_inplace()` a buffer that does not end with a NUL. |
| `JSON_ERR_NOSPACE` | The text does not fit in the buffer given to `json_writer_init_buf()`. |

## Things to know

**What the parser rejects.** Comments, trailing commas, single quotes, `NaN` and `Infinity`, a byte order mark, control characters inside a string, invalid UTF-8, a `\u` escape of half a surrogate pair, anything after the value except whitespace, and nesting deeper than 64 levels. There is no flag to accept any of these.

**Threads.** The library has no global state. Parsed values can be read from several threads at once. A writer belongs to one thread at a time.

**Nesting.** Arrays and objects can be nested 64 levels deep, which is far more than messages and configuration files use; `JSON_MAX_DEPTH` changes the limit. The parser does not recurse: it takes about 2 KB of stack whatever the text is, and 5.5 KB if the limit is raised to 512. Writing a parsed value back with `json_put_val()` follows the nesting by recursion, about 110 bytes of stack for each level: 7 KB at 64 levels.

**Memory.** A parsed value takes 16 bytes, and `json_parse()` keeps a copy of the text next to the values. Together that is 2 to 4 times the size of an ordinary text. The worst case is an array of single digits, `[1,1,1,...]`: 9 times the size of the text once parsed, and for a moment up to 25 times while it is parsed. A server that accepts JSON from outside should limit the size of a text with this in mind.

**Locale.** Numbers are read and written with a `.` whatever the locale of the program is. The library never changes the locale. A program that changes it has to do so while no other thread parses, as with anything else that uses `strtod()`, which the parser still asks for a few numbers in a million.

**Structures in the header.** `struct json_val` and `struct json_writer` are defined in `hijson.h`, and the queries (`json_is_xxx()`, `json_get_xxx()`, `json_arr_xxx()`, `json_obj_xxx()`) are inline functions, so reading a field of a parsed value costs no function call. The fields are for the library: use the functions.

**Large objects.** The index of an object with more than 64 keys is a hash table that the parser puts behind its members. It takes 6 to 12 bytes for each key, and about a third more time to parse such an object. The hash is no secret: when the keys of an object are chosen to fall on the same slot, the parser leaves the index out and the object is searched key by key, so such a text costs no more than it did without the index.

**Build-time options.** `JSON_MAX_DEPTH` changes the nesting limit (64 by default). It sizes `json_writer`, so define it for the whole project. `JSON_MALLOC`, `JSON_REALLOC` and `JSON_FREE` replace the allocator; define all three when compiling `hijson.c`. `JSON_INDEX_MIN` is the number of keys above which an object gets its index (64 by default); it is also defined when compiling `hijson.c`. So is `JSON_PLAIN_C`, which leaves out what is not C99: with gcc and clang the library uses a few builtins of the compiler, its integers of 128 bits, and the vector instructions of the processor to look at sixteen bytes at once: SSE2 on x86, with SSSE3 for UTF-8 once the processor says it has it, and NEON on 64-bit ARM. Other compilers get the plain code without asking. The results are the same either way.

**Keys with `\u0000`.** `json_obj_key()` returns a C string, so a key that contains `\u0000` appears cut at that point. Looking such a key up with `json_obj_getn()` and writing it back with `json_put_val()` both work.

**In the same program as jansson.** hijson and jansson have no exported symbol in common, so both can be linked into one binary and code can move over file by file. One `.c` file cannot include both headers, because both define `json_type`, and `json_is_null` and `json_is_real` are macros in `jansson.h`.

## Coming from jansson

| jansson | hijson |
|---------|--------|
| `json_loads()`, `json_loadb()` | `json_parse()` |
| `json_load_file()` | `json_parse_file()` |
| `json_decref()` on the root | `json_free()` |
| `json_object_get()`, `json_array_get()` | `json_obj_get()`, `json_arr_get()` |
| `json_string_value()`, `json_integer_value()`, `json_real_value()` | `json_get_str()`, `json_get_int()`, `json_get_real()` |
| `json_object_get()`, `json_is_integer()` and `json_integer_value()` together | `json_obj_get_int()` |
| `json_array_get()`, `json_is_integer()` and `json_integer_value()` together | `json_arr_get_int()` |
| `json_object_foreach`, `json_array_foreach` | `json_obj_foreach`, `json_arr_foreach` |
| `json_object()` ... `json_object_set_new()` | `json_begin_obj()`, `json_add_xxx()`, `json_end_obj()` |
| `json_array()` ... `json_array_append_new()` | `json_begin_arr()`, `json_put_xxx()`, `json_end_arr()` |
| `json_dumps()` | `json_writer_data()` |
| `json_dumpb()` | `json_writer_init_buf()` |
| `json_dump_file()` | `json_writer_to_file()` |
| `json_deep_copy()` | `json_put_val()` |
| `json_error_t` | `json_err` |

Not provided: changing a tree in place, reference counting, `json_pack()` and `json_unpack()`, `json_equal()`, and output with sorted keys.

## Performance

A server does three different things with JSON: it builds a message from fields, it parses a message and reads some fields, and sometimes it passes a parsed message on with a change. They cost differently, so they are measured separately. Time for one message, in nanoseconds:

| | hijson | jansson | yyjson |
|---|--------|---------|--------|
| Build a reply of 250 bytes from fields | 137 | 2740 | 192 |
| Parse a request of 239 bytes and read 6 fields | 152 | 3560 | 142 |
| Parse 250 bytes, change one field, write them back | 305 | 5820 | 416 |

`make bench` measures the hijson column; the messages are in `bench/bench.c`. For the first row jansson and yyjson build a tree and then write it. For the third, jansson changes the parsed tree, and yyjson copies the parsed document into one that can be changed.

For large texts, throughput in MB/s, as parse / write back. Parsing includes freeing the result; writing back produces compact text from the parsed values.

| File | hijson | jansson | yyjson |
|------|--------|---------|--------|
| twitter.json (mostly strings) | 2170 / 3740 | 85 / 181 | 3060 / 4030 |
| citm_catalog.json (mostly structure) | 2210 / 1520 | 106 / 104 | 2940 / 2700 |
| a list of 60,000 trades with short decimals | 925 / 760 | 35 / 141 | 925 / 835 |
| canada.json (coordinates of 15 to 17 digits) | 790 / 505 | 43 / 134 | 1040 / 995 |

`make bench FILES="a.json b.json"` measures hijson on files of your own.

Writing back is not the same work as building a text from fields. A parsed value is in order by construction, so it is written without the checks on the order of calls. A string that had nothing to unescape is also known to need no escaping, and is copied as it is. This is one reason why a buffer parsed in place must not be changed before `json_free()`.

Looking a key up takes 10 ns in an object of 8 keys, 17 ns with 32 keys and 27 ns with 64. Above that the index takes over: 12 ns with 128 keys, 12 ns with 1,024 and 21 ns with 16,384, where a search key by key would take thousands. The index costs a third more time when such an object is parsed, and earns it back from about ten lookups in the same object: parsing an object of 1,024 keys and looking up 64 of them takes 20 microseconds with the index and 53 without, looking up one takes 19 and 14.

The two tables were measured in December 2026 with gcc 13 at `-O2` on one virtual machine (Xeon, 2.3 GHz, shared), taking the best of seven runs. jansson is its master branch of that month, which is 2.15.1 with later changes, and yyjson is 0.13.0. The messages moved by about 3% between runs and the large files by up to 25%, so a difference smaller than that means nothing. `make compare` runs the three libraries side by side on your own machine. For the large files glibc was told to keep the memory it is given back, with `MALLOC_TRIM_THRESHOLD_=1000000000 MALLOC_MMAP_THRESHOLD_=33554432` in the environment: otherwise it returns some of it to the system between passes, and the time to get it again can halve any of the figures. The times for looking a key up, above, and for a single real, below, are from earlier in the month and a somewhat slower machine.

A real costs the same whatever its length: about 35 ns to read and as much to write, for 17 digits as for 5. Both are done with integers, by the algorithm of Eisel and Lemire for reading and by Schubfach for writing, and `strtod()` is asked only for the few numbers in a million that the first cannot settle. The powers of ten they need are a table of 10 KB at the end of `hijson.c`.

## Example

`example/example.c` is a tour of the API in one program: it answers JSON-RPC style requests, passes numbers through as text, and saves and loads a configuration file.

```
make example
./build/example
```

## Testing

```
make test                               # unit tests and out-of-memory tests, under ASan and UBSan
make conformance SUITE=<dir>            # JSONTestSuite, <dir> is its test_parsing directory
make fuzz CORPUS=<dir> ITER=1000000     # mutation fuzzing from the JSON files in <dir>
make bench                              # timings, see Performance
make compare YYJSON=<dir>               # the same next to jansson and yyjson
```

- The unit tests cover every function, 1636 checks in all. They run a second time with an index on every object, however small, and a third time with `JSON_PLAIN_C`. Reals are also read and written under two locales that `make test` builds for the purpose: one with a decimal comma, one whose decimal point is two bytes long.
- `tests/test_index.c` reaches inside `hijson.c` for what cannot be seen from outside: which objects have an index, that keys made to collide lose it and are still found, that the tests on eight and on sixteen bytes of a string at a time agree with the one made byte by byte, that the check of UTF-8 sixteen bytes at a time passes nothing that the check of one character refuses, that the quick check of a UTF-8 character of two or three bytes agrees with the full one, that every row of the table of powers of ten is what it is said to be, and that reals are read as `strtod()` reads them. It runs twice, with the vector instructions and with `JSON_PLAIN_C`.
- Reals were also checked outside `make test`: reading against the expected bits of the 5.3 million numbers of [parse-number-fxx-test-data](https://github.com/nigeltao/parse-number-fxx-test-data) and against `strtod()` on 30 million generated texts; writing on 6 million doubles of every kind, which all read back the same and are as short as `printf()` can find.
- The out-of-memory tests fail each allocation of the parser and of the writer in turn, and check that the error is reported and nothing leaks.
- Of [JSONTestSuite](https://github.com/nst/JSONTestSuite), all 95 files that must be accepted are accepted and all 188 that must be rejected are rejected.
- `tests/fuzz.c` checks that the three ways to parse agree, that whatever was parsed can be written and parses back to the same text, that writing it in one call gives the same text as writing it one value at a time and as writing its members with `json_add_xxx()`, and that looking a key up gives the first member with that key, with an index or without. It works with libFuzzer, and has a mutator of its own for when libFuzzer is not available.

## License

MIT, see [LICENSE](LICENSE).
