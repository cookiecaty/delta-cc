#define _POSIX_C_SOURCE 200809L

#include "gptHash.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define HASH_DEFAULT_CAPACITY 16u
#define HASH_MAX_LOAD_NUMERATOR 3u
#define HASH_MAX_LOAD_DENOMINATOR 4u

typedef struct HashNode {
    char *key;
    char *value;
    uint64_t code;
    struct HashNode *next;
} HashNode;

struct HashTable {
    HashNode **buckets;
    size_t bucketCount;
    size_t size;
};

static char *hash_duplicate_string(const char *text)
{
    size_t length;
    char *copy;

    if (text == NULL) return NULL;

    length = strlen(text);
    if (length == SIZE_MAX) return NULL;

    copy = (char *)malloc(length + 1);
    if (copy == NULL) return NULL;

    memcpy(copy, text, length + 1);
    return copy;
}

uint64_t hash_hash_code(const char *key)
{
    uint64_t code = UINT64_C(14695981039346656037);

    if (key == NULL) return 0;

    while (*key != '\0') {
        code ^= (unsigned char)*key++;
        code *= UINT64_C(1099511628211);
    }

    return code;
}

static size_t hash_bucket_index(uint64_t code, size_t bucketCount)
{
    return (size_t)(code % (uint64_t)bucketCount);
}

static HashNode *hash_find_node(const HashTable *table,
                                const char *key,
                                uint64_t code)
{
    HashNode *node;
    size_t index;

    if (table == NULL || key == NULL || table->bucketCount == 0) {
        return NULL;
    }

    index = hash_bucket_index(code, table->bucketCount);
    node = table->buckets[index];

    while (node != NULL) {
        if (node->code == code && strcmp(node->key, key) == 0) {
            return node;
        }
        node = node->next;
    }

    return NULL;
}

static int hash_resize(HashTable *table, size_t newBucketCount)
{
    HashNode **newBuckets;

    if (table == NULL || newBucketCount == 0 ||
        newBucketCount > SIZE_MAX / sizeof(*newBuckets)) {
        return 0;
    }

    newBuckets = (HashNode **)calloc(newBucketCount, sizeof(*newBuckets));
    if (newBuckets == NULL) return 0;

    for (size_t i = 0; i < table->bucketCount; ++i) {
        HashNode *node = table->buckets[i];

        while (node != NULL) {
            HashNode *next = node->next;
            size_t newIndex = hash_bucket_index(node->code, newBucketCount);

            node->next = newBuckets[newIndex];
            newBuckets[newIndex] = node;
            node = next;
        }
    }

    free(table->buckets);
    table->buckets = newBuckets;
    table->bucketCount = newBucketCount;
    return 1;
}

static int hash_ensure_capacity(HashTable *table)
{
    size_t threshold;
    size_t newBucketCount;

    /* Keep the load factor at or below approximately 0.75. */
    threshold = table->bucketCount -
                table->bucketCount / HASH_MAX_LOAD_DENOMINATOR;

    if (table->size + 1 <= threshold) return 1;

    if (table->bucketCount > SIZE_MAX / 2) return 0;
    newBucketCount = table->bucketCount * 2;

    return hash_resize(table, newBucketCount);
}

HashTable *hash_create(size_t initialCapacity)
{
    HashTable *table;

    if (initialCapacity == 0) initialCapacity = HASH_DEFAULT_CAPACITY;
    if (initialCapacity > SIZE_MAX / sizeof(HashNode *)) return NULL;

    table = (HashTable *)malloc(sizeof(*table));
    if (table == NULL) return NULL;

    table->buckets = (HashNode **)calloc(initialCapacity,
                                         sizeof(*table->buckets));
    if (table->buckets == NULL) {
        free(table);
        return NULL;
    }

    table->bucketCount = initialCapacity;
    table->size = 0;
    return table;
}

void hash_destroy(HashTable *table)
{
    if (table == NULL) return;

    for (size_t i = 0; i < table->bucketCount; ++i) {
        HashNode *node = table->buckets[i];

        while (node != NULL) {
            HashNode *next = node->next;
            free(node->key);
            free(node->value);
            free(node);
            node = next;
        }
    }

    free(table->buckets);
    free(table);
}

int hash_contains(const HashTable *table, const char *key)
{
    uint64_t code;

    if (table == NULL || key == NULL) return 0;
    code = hash_hash_code(key);
    return hash_find_node(table, key, code) != NULL;
}

const char *hash_get(const HashTable *table, const char *key)
{
    uint64_t code;
    HashNode *node;

    if (table == NULL || key == NULL) return NULL;

    code = hash_hash_code(key);
    node = hash_find_node(table, key, code);
    return node != NULL ? node->value : NULL;
}

int hash_insert(HashTable *table, const char *key, const char *value)
{
    uint64_t code;
    HashNode *node;
    char *newValue;
    size_t index;

    if (table == NULL || key == NULL || value == NULL) return 0;

    code = hash_hash_code(key);
    node = hash_find_node(table, key, code);

    /* Existing key: replace its value without adding another node. */
    if (node != NULL) {
        newValue = hash_duplicate_string(value);
        if (newValue == NULL) return 0;

        free(node->value);
        node->value = newValue;
        return 1;
    }

    if (!hash_ensure_capacity(table)) return 0;

    node = (HashNode *)malloc(sizeof(*node));
    if (node == NULL) return 0;

    node->key = hash_duplicate_string(key);
    node->value = hash_duplicate_string(value);
    if (node->key == NULL || node->value == NULL) {
        free(node->key);
        free(node->value);
        free(node);
        return 0;
    }

    node->code = code;
    index = hash_bucket_index(code, table->bucketCount);
    node->next = table->buckets[index];
    table->buckets[index] = node;
    ++table->size;

    return 1;
}

int hash_value_equals(const HashTable *table,
                      const char *key,
                      const char *expectedValue)
{
    const char *value;

    if (table == NULL || key == NULL || expectedValue == NULL) return 0;

    value = hash_get(table, key);
    return value != NULL && strcmp(value, expectedValue) == 0;
}

size_t hash_count(const HashTable *table)
{
    return table != NULL ? table->size : 0;
}

static int hash_write_escaped(FILE *output, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;

    while (*p != '\0') {
        switch (*p) {
            case '\\':
                if (fputs("\\\\", output) == EOF) return 0;
                break;
            case '\t':
                if (fputs("\\t", output) == EOF) return 0;
                break;
            case '\n':
                if (fputs("\\n", output) == EOF) return 0;
                break;
            case '\r':
                if (fputs("\\r", output) == EOF) return 0;
                break;
            default:
                if (fputc(*p, output) == EOF) return 0;
                break;
        }
        ++p;
    }

    return 1;
}

int hash_export(const HashTable *table, FILE *output)
{
    if (table == NULL || output == NULL) return 0;

    if (fputs("bucket\thash64\tkey\tvalue\n", output) == EOF) {
        return 0;
    }

    for (size_t i = 0; i < table->bucketCount; ++i) {
        const HashNode *node = table->buckets[i];

        while (node != NULL) {
            if (fprintf(output, "%zu\t%016" PRIx64 "\t", i,
                        node->code) < 0) {
                return 0;
            }

            if (!hash_write_escaped(output, node->key)) return 0;
            if (fputc('\t', output) == EOF) return 0;
            if (!hash_write_escaped(output, node->value)) return 0;
            if (fputc('\n', output) == EOF) return 0;

            node = node->next;
        }
    }

    return ferror(output) == 0;
}

int hash_save(const HashTable *table, const char *filename)
{
    FILE *output;
    int result;
    int closeResult;

    if (table == NULL || filename == NULL) return 0;

    output = fopen(filename, "w");
    if (output == NULL) return 0;

    result = hash_export(table, output);
    closeResult = fclose(output);

    return result && closeResult == 0;
}

/* Decode one escaped key/value field written by hash_write_escaped(). */
static char *hash_decode_escaped(const char *text, size_t length)
{
    char *decoded;
    size_t readIndex = 0;
    size_t writeIndex = 0;

    decoded = (char *)malloc(length + 1);
    if (decoded == NULL) return NULL;

    while (readIndex < length) {
        unsigned char ch = (unsigned char)text[readIndex++];

        if (ch == '\\') {
            if (readIndex >= length) {
                free(decoded);
                return NULL;
            }

            switch (text[readIndex++]) {
                case '\\': ch = '\\'; break;
                case 't':  ch = '\t'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                default:
                    free(decoded);
                    return NULL;
            }
        }

        decoded[writeIndex++] = (char)ch;
    }

    decoded[writeIndex] = '\0';
    return decoded;
}

static int hash_is_unsigned_decimal(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;

    if (p == NULL || *p == '\0') return 0;

    while (*p != '\0') {
        if (*p < '0' || *p > '9') return 0;
        ++p;
    }

    return 1;
}

static int hash_is_hexadecimal(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;

    if (p == NULL || *p == '\0') return 0;

    while (*p != '\0') {
        if (!((*p >= '0' && *p <= '9') ||
              (*p >= 'a' && *p <= 'f') ||
              (*p >= 'A' && *p <= 'F'))) {
            return 0;
        }
        ++p;
    }

    return 1;
}

int hash_load(HashTable *table, const char *filename)
{
    FILE *input;
    char *line = NULL;
    size_t lineCapacity = 0;
    ssize_t lineLength;
    size_t lineNumber = 0;
    int result = 1;
    int sawHeader = 0;

    if (table == NULL || filename == NULL) return 0;

    input = fopen(filename, "r");
    if (input == NULL) return 0;

    while ((lineLength = getline(&line, &lineCapacity, input)) != -1) {
        char *tab1;
        char *tab2;
        char *tab3;
        char *key;
        char *value;
        size_t contentLength = (size_t)lineLength;
        size_t keyLength;
        size_t valueLength;

        ++lineNumber;

        /* The exported format is text and must not contain embedded NULs. */
        if (memchr(line, '\0', contentLength) != NULL) {
            result = 0;
            break;
        }

        /* Remove the physical line ending; escaped \\n remains data. */
        if (contentLength > 0 && line[contentLength - 1] == '\n') {
            line[--contentLength] = '\0';
        }
        if (contentLength > 0 && line[contentLength - 1] == '\r') {
            line[--contentLength] = '\0';
        }

        if (lineNumber == 1) {
            static const char expectedHeader[] =
                "bucket\thash64\tkey\tvalue";

            if (strcmp(line, expectedHeader) != 0) {
                result = 0;
                break;
            }
            sawHeader = 1;
            continue;
        }

        /* Ignore empty lines, but reject malformed non-empty records. */
        if (contentLength == 0) continue;

        tab1 = strchr(line, '\t');
        if (tab1 == NULL) {
            result = 0;
            break;
        }
        *tab1 = '\0';

        tab2 = strchr(tab1 + 1, '\t');
        if (tab2 == NULL) {
            result = 0;
            break;
        }
        *tab2 = '\0';

        tab3 = strchr(tab2 + 1, '\t');
        if (tab3 == NULL || strchr(tab3 + 1, '\t') != NULL) {
            result = 0;
            break;
        }
        *tab3 = '\0';

        if (!hash_is_unsigned_decimal(line) ||
            strlen(tab1 + 1) != 16 ||
            !hash_is_hexadecimal(tab1 + 1)) {
            result = 0;
            break;
        }

        keyLength = (size_t)(tab3 - (tab2 + 1));
        valueLength = contentLength - (size_t)((tab3 + 1) - line);

        key = hash_decode_escaped(tab2 + 1, keyLength);
        if (key == NULL) {
            result = 0;
            break;
        }

        value = hash_decode_escaped(tab3 + 1, valueLength);
        if (value == NULL) {
            free(key);
            result = 0;
            break;
        }

        /* hash_insert recomputes FNV-1a and updates duplicate keys. */
        if (!hash_insert(table, key, value)) {
            free(key);
            free(value);
            result = 0;
            break;
        }

        free(key);
        free(value);
    }

    if (ferror(input)) result = 0;
    if (!sawHeader) result = 0;

    free(line);
    if (fclose(input) != 0) result = 0;

    return result;
}

