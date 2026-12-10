/* render.m: the HIGH level, a first-person Metal renderer for macOS.
 *
 * One file, as MEDIUM is api.c. The part between "BEGIN PURE C" and
 * "END PURE C" has no Apple dependency: JSON, PNG, the block state table, the
 * model/atlas/chunk mesher. tests/high_mesh_test.c includes this file with
 * RENDER_NO_METAL defined to test it without a GPU. The rest is Objective-C:
 * window, input, Metal pipelines (shaders embedded as a string and compiled at
 * run time), the connection to a 26.3 server through the MEDIUM McSession.
 *
 * Mojang assets (blockstates, models, textures, colormaps and the data
 * generator report reports/blocks.json) are never part of the repository: the
 * renderer reads them from --assets (default ./assets, then $MC_ASSETS). */

#include "api.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <zlib.h>

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

#if MC_MEDIUM_AVAILABLE

/* BEGIN PURE C */

/* ------------------------------------------------------------------------
 * JSON
 * ---------------------------------------------------------------------- */

typedef enum { HJ_NULL, HJ_BOOL, HJ_NUM, HJ_STR, HJ_ARR, HJ_OBJ } HJType;

typedef struct HJson HJson;
struct HJson {
    HJType type;
    double num;      /* HJ_NUM; HJ_BOOL 0 or 1 */
    char *str;       /* HJ_STR */
    size_t count;    /* HJ_ARR / HJ_OBJ */
    HJson **items;   /* HJ_ARR / HJ_OBJ values */
    char **keys;     /* HJ_OBJ */
};




typedef struct {
    const char *p;
    const char *end;
    int depth;
} Parser;

static HJson *parse_value(Parser *ps);

static void skip_ws(Parser *ps)
{
    while (ps->p < ps->end && (*ps->p == ' ' || *ps->p == '\t' ||
            *ps->p == '\n' || *ps->p == '\r')) {
        ps->p++;
    }
}

static void hjson_free(HJson *json)
{
    size_t i;

    if (json == NULL) return;
    for (i = 0; i < json->count; i++) {
        hjson_free(json->items[i]);
        if (json->keys != NULL) free(json->keys[i]);
    }
    free(json->items);
    free(json->keys);
    free(json->str);
    free(json);
}

static int hex4(const char *s, unsigned *out)
{
    unsigned v = 0;
    int i;

    for (i = 0; i < 4; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static size_t put_utf8(char *out, unsigned cp)
{
    /* U+0000 is written as the two bytes C0 80 (modified UTF-8) so that a
     * string holding it (the font grids do) is not cut at the NUL */
    if (cp == 0U) { out[0] = (char)0xC0; out[1] = (char)0x80; return 2; }
    if (cp < 0x80U) { out[0] = (char)cp; return 1; }
    if (cp < 0x800U) {
        out[0] = (char)(0xC0U | (cp >> 6));
        out[1] = (char)(0x80U | (cp & 0x3FU));
        return 2;
    }
    out[0] = (char)(0xE0U | (cp >> 12));
    out[1] = (char)(0x80U | ((cp >> 6) & 0x3FU));
    out[2] = (char)(0x80U | (cp & 0x3FU));
    return 3;
}

/* Parses a string at ps->p (on the opening quote); returns a malloc'd copy. */
static char *parse_string(Parser *ps)
{
    const char *start;
    char *out;
    size_t n = 0;

    if (ps->p >= ps->end || *ps->p != '"') return NULL;
    ps->p++;
    start = ps->p;
    {
        /* size the copy by the string itself, not by the rest of the input */
        const char *q = start;

        while (q < ps->end && *q != '"') q += (*q == '\\' && q + 1 < ps->end) ? 2 : 1;
        out = malloc((size_t)(q - start) + 1U);
    }
    if (out == NULL) return NULL;
    while (ps->p < ps->end && *ps->p != '"') {
        char c = *ps->p++;

        if (c == '\\') {
            unsigned cp;

            if (ps->p >= ps->end) goto fail;
            c = *ps->p++;
            switch (c) {
            case 'n': out[n++] = '\n'; break;
            case 't': out[n++] = '\t'; break;
            case 'r': out[n++] = '\r'; break;
            case 'b': out[n++] = '\b'; break;
            case 'f': out[n++] = '\f'; break;
            case 'u':
                if (ps->end - ps->p < 4 || !hex4(ps->p, &cp)) goto fail;
                ps->p += 4;
                n += put_utf8(out + n, cp);
                break;
            default: out[n++] = c; break;
            }
        } else {
            out[n++] = c;
        }
    }
    if (ps->p >= ps->end) goto fail;
    ps->p++;
    out[n] = '\0';
    return out;
fail:
    free(out);
    return NULL;
}

static int push(HJson *node, HJson *item, char *key)
{
    HJson **items = realloc(node->items, (node->count + 1U) * sizeof(*items));

    if (items == NULL) return 0;
    node->items = items;
    if (node->type == HJ_OBJ) {
        char **keys = realloc(node->keys, (node->count + 1U) * sizeof(*keys));

        if (keys == NULL) return 0;
        node->keys = keys;
        keys[node->count] = key;
    }
    items[node->count++] = item;
    return 1;
}

static HJson *parse_container(Parser *ps, HJType type)
{
    HJson *node = calloc(1, sizeof(*node));
    char close = type == HJ_ARR ? ']' : '}';

    if (node == NULL) return NULL;
    node->type = type;
    ps->p++;
    skip_ws(ps);
    if (ps->p < ps->end && *ps->p == close) { ps->p++; return node; }
    for (;;) {
        char *key = NULL;
        HJson *item;

        skip_ws(ps);
        if (type == HJ_OBJ) {
            key = parse_string(ps);
            if (key == NULL) goto fail;
            skip_ws(ps);
            if (ps->p >= ps->end || *ps->p != ':') { free(key); goto fail; }
            ps->p++;
        }
        item = parse_value(ps);
        if (item == NULL) { free(key); goto fail; }
        if (!push(node, item, key)) { hjson_free(item); free(key); goto fail; }
        skip_ws(ps);
        if (ps->p >= ps->end) goto fail;
        if (*ps->p == ',') { ps->p++; continue; }
        if (*ps->p == close) { ps->p++; return node; }
        goto fail;
    }
fail:
    hjson_free(node);
    return NULL;
}

static HJson *parse_value(Parser *ps)
{
    HJson *node;

    skip_ws(ps);
    if (ps->p >= ps->end || ps->depth > 64) return NULL;
    if (*ps->p == '{' || *ps->p == '[') {
        ps->depth++;
        node = parse_container(ps, *ps->p == '{' ? HJ_OBJ : HJ_ARR);
        ps->depth--;
        return node;
    }
    node = calloc(1, sizeof(*node));
    if (node == NULL) return NULL;
    if (*ps->p == '"') {
        node->type = HJ_STR;
        node->str = parse_string(ps);
        if (node->str == NULL) { free(node); return NULL; }
        return node;
    }
    if ((size_t)(ps->end - ps->p) >= 4U && strncmp(ps->p, "true", 4) == 0) {
        node->type = HJ_BOOL; node->num = 1.0; ps->p += 4; return node;
    }
    if ((size_t)(ps->end - ps->p) >= 5U && strncmp(ps->p, "false", 5) == 0) {
        node->type = HJ_BOOL; ps->p += 5; return node;
    }
    if ((size_t)(ps->end - ps->p) >= 4U && strncmp(ps->p, "null", 4) == 0) {
        node->type = HJ_NULL; ps->p += 4; return node;
    }
    {
        char buf[64];
        size_t n = 0;
        char *endp;

        while (ps->p < ps->end && n < sizeof(buf) - 1U &&
                *ps->p != '\0' && strchr("+-0123456789.eE", *ps->p) != NULL) {
            buf[n++] = *ps->p++;
        }
        buf[n] = '\0';
        if (n == 0) { free(node); return NULL; }
        node->type = HJ_NUM;
        node->num = strtod(buf, &endp);
        if (endp == buf) { free(node); return NULL; }
    }
    return node;
}

static HJson *hjson_parse(const char *text, size_t length)
{
    Parser ps;
    HJson *root;

    ps.p = text;
    ps.end = text + length;
    ps.depth = 0;
    /* skip a UTF-8 byte order mark */
    if (length >= 3U && (unsigned char)text[0] == 0xEFU &&
            (unsigned char)text[1] == 0xBBU && (unsigned char)text[2] == 0xBFU) {
        ps.p += 3;
    }
    root = parse_value(&ps);
    if (root == NULL) return NULL;
    skip_ws(&ps);
    if (ps.p != ps.end) { hjson_free(root); return NULL; }
    return root;
}

static const HJson *hjson_get(const HJson *json, const char *key)
{
    size_t i;

    if (json == NULL || json->type != HJ_OBJ) return NULL;
    for (i = 0; i < json->count; i++) {
        if (strcmp(json->keys[i], key) == 0) return json->items[i];
    }
    return NULL;
}

static const HJson *hjson_at(const HJson *json, size_t index)
{
    if (json == NULL || json->type != HJ_ARR || index >= json->count) return NULL;
    return json->items[index];
}

static double hjson_num(const HJson *json, double fallback)
{
    return json != NULL && (json->type == HJ_NUM || json->type == HJ_BOOL)
        ? json->num : fallback;
}

static const char *hjson_str(const HJson *json, const char *fallback)
{
    return json != NULL && json->type == HJ_STR ? json->str : fallback;
}


typedef struct {
    int width, height;
    uint8_t *rgba;   /* width * height * 4, malloc'd */
} HImage;



static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void himage_free(HImage *image)
{
    free(image->rgba);
    image->rgba = NULL;
}

static int paeth(int a, int b, int c)
{
    int p = a + b - c;
    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);

    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

static int hpng_decode(const uint8_t *data, size_t size, HImage *image)
{
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    size_t pos = 8;
    uint32_t width = 0, height = 0;
    int depth = 0, ctype = 0, interlace = 0;
    uint8_t palette[256][4];
    size_t palette_n = 0;
    uint8_t *idat = NULL;
    size_t idat_n = 0;
    uint8_t *raw = NULL, *out = NULL;
    int channels, ok = -1;
    size_t bpp, stride, raw_size;
    uLongf raw_len;
    uint32_t y, x;
    uint8_t trns_gray[2] = {0, 0};
    int has_trns_key = 0;
    uint16_t key_rgb[3] = {0, 0, 0};

    memset(image, 0, sizeof(*image));
    memset(palette, 255, sizeof(palette));
    if (size < 8U || memcmp(data, sig, 8) != 0) return -1;
    while (pos + 8U <= size) {
        uint32_t len = be32(data + pos);
        const uint8_t *type = data + pos + 4;
        const uint8_t *body = data + pos + 8;

        if ((size_t)len > size - pos - 8U) goto done;
        if (memcmp(type, "IHDR", 4) == 0 && len >= 13U) {
            width = be32(body);
            height = be32(body + 4);
            depth = body[8];
            ctype = body[9];
            interlace = body[12];
        } else if (memcmp(type, "PLTE", 4) == 0) {
            size_t i;

            palette_n = len / 3U;
            if (palette_n > 256U) palette_n = 256U;
            for (i = 0; i < palette_n; i++) {
                palette[i][0] = body[i * 3U];
                palette[i][1] = body[i * 3U + 1U];
                palette[i][2] = body[i * 3U + 2U];
            }
        } else if (memcmp(type, "tRNS", 4) == 0) {
            if (ctype == 3) {
                size_t i;

                for (i = 0; i < len && i < 256U; i++) palette[i][3] = body[i];
            } else if (ctype == 0 && len >= 2U) {
                has_trns_key = 1;
                trns_gray[0] = body[0];
                trns_gray[1] = body[1];
                key_rgb[0] = (uint16_t)(((unsigned)body[0] << 8) | body[1]);
            } else if (ctype == 2 && len >= 6U) {
                has_trns_key = 1;
                key_rgb[0] = (uint16_t)(((unsigned)body[0] << 8) | body[1]);
                key_rgb[1] = (uint16_t)(((unsigned)body[2] << 8) | body[3]);
                key_rgb[2] = (uint16_t)(((unsigned)body[4] << 8) | body[5]);
            }
        } else if (memcmp(type, "IDAT", 4) == 0) {
            uint8_t *grown = realloc(idat, idat_n + len);

            if (grown == NULL) goto done;
            idat = grown;
            memcpy(idat + idat_n, body, len);
            idat_n += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12U + (size_t)len;
    }
    if (width == 0U || height == 0U || width > 16384U || height > 65536U ||
            interlace != 0) {
        goto done;
    }
    switch (ctype) {
    case 0: channels = 1; break;
    case 2: channels = 3; break;
    case 3: channels = 1; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: goto done;
    }
    if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) goto done;
    if (depth < 8 && ctype != 0 && ctype != 3) goto done;
    stride = ((size_t)width * (size_t)channels * (size_t)depth + 7U) / 8U;
    bpp = ((size_t)channels * (size_t)depth + 7U) / 8U;
    raw_size = (stride + 1U) * height;
    raw = malloc(raw_size);
    out = malloc((size_t)width * height * 4U);
    if (raw == NULL || out == NULL) goto done;
    raw_len = (uLongf)raw_size;
    if (uncompress(raw, &raw_len, idat, (uLong)idat_n) != Z_OK || raw_len != raw_size) {
        goto done;
    }
    /* unfilter in place */
    for (y = 0; y < height; y++) {
        uint8_t *row = raw + (size_t)y * (stride + 1U);
        uint8_t *cur = row + 1;
        const uint8_t *prev = y > 0U ? row - (stride + 1U) + 1 : NULL;
        size_t i;

        switch (row[0]) {
        case 0: break;
        case 1:
            for (i = bpp; i < stride; i++) cur[i] = (uint8_t)(cur[i] + cur[i - bpp]);
            break;
        case 2:
            if (prev != NULL) for (i = 0; i < stride; i++) cur[i] = (uint8_t)(cur[i] + prev[i]);
            break;
        case 3:
            for (i = 0; i < stride; i++) {
                int a = i >= bpp ? cur[i - bpp] : 0;
                int b = prev != NULL ? prev[i] : 0;

                cur[i] = (uint8_t)(cur[i] + (a + b) / 2);
            }
            break;
        case 4:
            for (i = 0; i < stride; i++) {
                int a = i >= bpp ? cur[i - bpp] : 0;
                int b = prev != NULL ? prev[i] : 0;
                int c = (prev != NULL && i >= bpp) ? prev[i - bpp] : 0;

                cur[i] = (uint8_t)(cur[i] + paeth(a, b, c));
            }
            break;
        default: goto done;
        }
    }
    /* expand to RGBA8 */
    for (y = 0; y < height; y++) {
        const uint8_t *cur = raw + (size_t)y * (stride + 1U) + 1;
        uint8_t *dst = out + (size_t)y * width * 4U;

        for (x = 0; x < width; x++) {
            uint8_t r, g, b, a = 255;

            if (depth == 8 || depth == 16) {
                size_t step = depth == 16 ? 2U : 1U;
                const uint8_t *px = cur + (size_t)x * (size_t)channels * step;

                switch (ctype) {
                case 0:
                    r = g = b = px[0];
                    if (has_trns_key && depth == 8 && px[0] == trns_gray[1]) a = 0;
                    break;
                case 2:
                    r = px[0]; g = px[step]; b = px[2U * step];
                    if (has_trns_key && depth == 8 && r == key_rgb[0] &&
                            g == key_rgb[1] && b == key_rgb[2]) {
                        a = 0;
                    }
                    break;
                case 3:
                    r = palette[px[0]][0]; g = palette[px[0]][1];
                    b = palette[px[0]][2]; a = palette[px[0]][3];
                    break;
                case 4:
                    r = g = b = px[0]; a = px[step];
                    break;
                default:
                    r = px[0]; g = px[step]; b = px[2U * step]; a = px[3U * step];
                    break;
                }
            } else {
                size_t bit = (size_t)x * (size_t)depth;
                unsigned v = (cur[bit / 8U] >> (8U - (unsigned)depth - (bit % 8U))) &
                    ((1U << depth) - 1U);

                if (ctype == 3) {
                    r = palette[v][0]; g = palette[v][1];
                    b = palette[v][2]; a = palette[v][3];
                } else {
                    r = g = b = (uint8_t)(v * 255U / ((1U << depth) - 1U));
                    if (ctype == 0 && has_trns_key && v == key_rgb[0]) a = 0;   /* tRNS key of a 1/2/4 bit gray image (clouds.png) */
                }
            }
            dst[(size_t)x * 4U] = r;
            dst[(size_t)x * 4U + 1U] = g;
            dst[(size_t)x * 4U + 2U] = b;
            dst[(size_t)x * 4U + 3U] = a;
        }
    }
    (void)palette_n;
    image->width = (int)width;
    image->height = (int)height;
    image->rgba = out;
    out = NULL;
    ok = 0;
done:
    free(idat);
    free(raw);
    free(out);
    return ok;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static int write_chunk(FILE *f, const char *type, const uint8_t *body, size_t n)
{
    uint8_t head[8];
    uint8_t tail[4];
    uLong crc;

    put32(head, (uint32_t)n);
    memcpy(head + 4, type, 4);
    crc = crc32(0L, (const Bytef *)type, 4);
    if (n > 0U) crc = crc32(crc, body, (uInt)n);
    put32(tail, (uint32_t)crc);
    if (fwrite(head, 1, 8, f) != 8) return -1;
    if (n > 0U && fwrite(body, 1, n, f) != n) return -1;
    return fwrite(tail, 1, 4, f) == 4 ? 0 : -1;
}

static int hpng_write(const char *path, const uint8_t *rgba, int width, int height)
{
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    size_t row = (size_t)width * 4U;
    size_t raw_size = (row + 1U) * (size_t)height;
    uint8_t *raw = malloc(raw_size);
    uLongf comp_len = compressBound((uLong)raw_size);
    uint8_t *comp = malloc(comp_len);
    uint8_t ihdr[13];
    FILE *f = NULL;
    int y, rc = -1;

    if (raw == NULL || comp == NULL) goto done;
    for (y = 0; y < height; y++) {
        raw[(size_t)y * (row + 1U)] = 0;
        memcpy(raw + (size_t)y * (row + 1U) + 1U, rgba + (size_t)y * row, row);
    }
    if (compress2(comp, &comp_len, raw, (uLong)raw_size, 6) != Z_OK) goto done;
    put32(ihdr, (uint32_t)width);
    put32(ihdr + 4, (uint32_t)height);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    f = fopen(path, "wb");
    if (f == NULL) goto done;
    if (fwrite(sig, 1, 8, f) != 8 || write_chunk(f, "IHDR", ihdr, 13) != 0 ||
            write_chunk(f, "IDAT", comp, comp_len) != 0 ||
            write_chunk(f, "IEND", NULL, 0) != 0) {
        goto done;
    }
    rc = 0;
done:
    if (f != NULL && fclose(f) != 0) rc = -1;
    free(raw);
    free(comp);
    return rc;
}


typedef struct HBlocks HBlocks;




typedef struct {
    char *name;
    int nprops;
    char **keys;        /* nprops */
    int *nvalues;       /* nprops */
    char ***values;     /* nprops arrays of strings */
    int default_state;
} Block;

typedef struct {
    uint16_t block;
    uint32_t offset;    /* into vals: one value index per property of the block */
} State;

struct HBlocks {
    Block *blocks;
    int nblocks;
    State *states;
    int nstates;
    uint8_t *vals;
    size_t nvals;
};

static char *dup_str(const char *s)
{
    size_t n = strlen(s) + 1U;
    char *p = malloc(n);

    if (p != NULL) memcpy(p, s, n);
    return p;
}

static char *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;

    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = malloc((size_t)n + 1U);
    if (buf == NULL || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    buf[n] = '\0';
    *size = (size_t)n;
    return buf;
}

static void hb_free(HBlocks *blocks)
{
    int i, p, v;

    if (blocks == NULL) return;
    for (i = 0; i < blocks->nblocks; i++) {
        Block *b = &blocks->blocks[i];

        for (p = 0; p < b->nprops; p++) {
            for (v = 0; v < b->nvalues[p]; v++) free(b->values[p][v]);
            free(b->values[p]);
            free(b->keys[p]);
        }
        free(b->keys);
        free(b->nvalues);
        free(b->values);
        free(b->name);
    }
    free(blocks->blocks);
    free(blocks->states);
    free(blocks->vals);
    free(blocks);
}

static int value_index(const Block *b, int prop, const char *value)
{
    int v;

    for (v = 0; v < b->nvalues[prop]; v++) {
        if (strcmp(b->values[prop][v], value) == 0) return v;
    }
    return -1;
}

static HBlocks *hb_load(const char *path)
{
    size_t size = 0;
    char *text = read_file(path, &size);
    HJson *root;
    HBlocks *hb;
    size_t bi, si;
    int max_id = -1;

    if (text == NULL) return NULL;
    root = hjson_parse(text, size);
    free(text);
    if (root == NULL || root->type != HJ_OBJ) { hjson_free(root); return NULL; }
    hb = calloc(1, sizeof(*hb));
    if (hb == NULL) { hjson_free(root); return NULL; }
    hb->nblocks = (int)root->count;
    hb->blocks = calloc(root->count, sizeof(Block));
    if (hb->blocks == NULL) goto fail;
    for (bi = 0; bi < root->count; bi++) {
        const HJson *jb = root->items[bi];
        const HJson *props = hjson_get(jb, "properties");
        const HJson *states = hjson_get(jb, "states");
        Block *b = &hb->blocks[bi];
        size_t pi;

        b->name = dup_str(root->keys[bi]);
        b->default_state = -1;
        if (props != NULL && props->type == HJ_OBJ && props->count > 0U) {
            b->nprops = (int)props->count;
            b->keys = calloc(props->count, sizeof(char *));
            b->nvalues = calloc(props->count, sizeof(int));
            b->values = calloc(props->count, sizeof(char **));
            if (b->keys == NULL || b->nvalues == NULL || b->values == NULL) goto fail;
            for (pi = 0; pi < props->count; pi++) {
                const HJson *vals = props->items[pi];
                size_t vi;

                b->keys[pi] = dup_str(props->keys[pi]);
                b->nvalues[pi] = (int)vals->count;
                b->values[pi] = calloc(vals->count + 1U, sizeof(char *));
                if (b->values[pi] == NULL) goto fail;
                for (vi = 0; vi < vals->count; vi++) {
                    b->values[pi][vi] = dup_str(hjson_str(vals->items[vi], ""));
                }
            }
        }
        if (states == NULL) continue;
        for (si = 0; si < states->count; si++) {
            int id = (int)hjson_num(hjson_get(states->items[si], "id"), -1.0);

            if (id > max_id) max_id = id;
            if (hjson_num(hjson_get(states->items[si], "default"), 0.0) != 0.0) {
                b->default_state = id;
            }
        }
    }
    hb->nstates = max_id + 1;
    hb->states = calloc((size_t)hb->nstates + 1U, sizeof(State));
    if (hb->states == NULL) goto fail;
    {
        size_t total = 0;

        for (bi = 0; bi < root->count; bi++) {
            const HJson *states = hjson_get(root->items[bi], "states");

            if (states != NULL) total += states->count * (size_t)hb->blocks[bi].nprops;
        }
        hb->vals = calloc(total + 1U, 1);
        if (hb->vals == NULL) goto fail;
    }
    for (bi = 0; bi < root->count; bi++) {
        const HJson *states = hjson_get(root->items[bi], "states");
        const Block *b = &hb->blocks[bi];

        if (states == NULL) continue;
        for (si = 0; si < states->count; si++) {
            const HJson *js = states->items[si];
            const HJson *sprops = hjson_get(js, "properties");
            int id = (int)hjson_num(hjson_get(js, "id"), -1.0);
            int p;

            if (id < 0 || id >= hb->nstates) continue;
            hb->states[id].block = (uint16_t)bi;
            hb->states[id].offset = (uint32_t)hb->nvals;
            for (p = 0; p < b->nprops; p++) {
                int vi = value_index(b, p, hjson_str(hjson_get(sprops, b->keys[p]), ""));

                hb->vals[hb->nvals++] = (uint8_t)(vi < 0 ? 0 : vi);
            }
        }
    }
    hjson_free(root);
    return hb;
fail:
    hjson_free(root);
    hb_free(hb);
    return NULL;
}

static int hb_state_count(const HBlocks *blocks)
{
    return blocks->nstates;
}

static int hb_block_of(const HBlocks *blocks, int state)
{
    if (state < 0 || state >= blocks->nstates) return -1;
    return blocks->states[state].block;
}

static const char *hb_name(const HBlocks *blocks, int state)
{
    if (state < 0 || state >= blocks->nstates) return NULL;
    return blocks->blocks[blocks->states[state].block].name;
}

static bool hb_prop_at(const HBlocks *blocks, int state, int index, const char **key,
    const char **value)
{
    const Block *b;
    const State *s;

    if (state < 0 || state >= blocks->nstates) return false;
    s = &blocks->states[state];
    b = &blocks->blocks[s->block];
    if (index < 0 || index >= b->nprops) return false;
    *key = b->keys[index];
    *value = b->values[index][blocks->vals[s->offset + (uint32_t)index]];
    return true;
}

static int hb_prop_count(const HBlocks *blocks, int state)
{
    if (state < 0 || state >= blocks->nstates) return 0;
    return blocks->blocks[blocks->states[state].block].nprops;
}

static const char *hb_prop(const HBlocks *blocks, int state, const char *key)
{
    int i, n = hb_prop_count(blocks, state);

    for (i = 0; i < n; i++) {
        const char *k, *v;

        if (hb_prop_at(blocks, state, i, &k, &v) && strcmp(k, key) == 0) return v;
    }
    return NULL;
}

static int hb_find(const HBlocks *blocks, const char *name, const char *props)
{
    char full[160];
    int i, state = -1;
    const Block *b = NULL;
    uint8_t want[32];
    char buf[256];
    char *tok, *save = NULL;
    int s;

    if (strchr(name, ':') == NULL) snprintf(full, sizeof(full), "minecraft:%s", name);
    else snprintf(full, sizeof(full), "%s", name);
    for (i = 0; i < blocks->nblocks; i++) {
        if (strcmp(blocks->blocks[i].name, full) == 0) { b = &blocks->blocks[i]; break; }
    }
    if (b == NULL || b->default_state < 0) return -1;
    if (props == NULL || props[0] == '\0') return b->default_state;
    if (b->nprops > 32) return b->default_state;
    for (i = 0; i < b->nprops; i++) {
        int sidx = b->default_state;

        want[i] = blocks->vals[blocks->states[sidx].offset + (uint32_t)i];
    }
    snprintf(buf, sizeof(buf), "%s", props);
    for (tok = strtok_r(buf, ",", &save); tok != NULL; tok = strtok_r(NULL, ",", &save)) {
        char *eq = strchr(tok, '=');
        int p;

        if (eq == NULL) return -1;
        *eq = '\0';
        for (p = 0; p < b->nprops; p++) {
            if (strcmp(b->keys[p], tok) == 0) {
                int vi = value_index(b, p, eq + 1);

                if (vi < 0) return -1;
                want[p] = (uint8_t)vi;
                break;
            }
        }
        if (p == b->nprops) return -1;
    }
    /* linear scan of the states of this block */
    for (s = 0; s < blocks->nstates; s++) {
        if (&blocks->blocks[blocks->states[s].block] == b &&
                memcmp(blocks->vals + blocks->states[s].offset, want, (size_t)b->nprops) == 0) {
            state = s;
            break;
        }
    }
    return state;
}

/* ------------------------------------------------------------------------
 * Mesher
 * ---------------------------------------------------------------------- */

/* 16 bytes per vertex: memory bandwidth is the budget on Apple GPUs. The
 * position is a fixed point offset (1/512 block, +-64 blocks) from the origin
 * of the buffer it lives in. */
typedef struct {
    int16_t x, y, z;     /* (world - origin) * 512 */
    uint16_t u, v;       /* atlas coordinates, 0..65535 for 0..1 */
    uint8_t sky, blk;    /* sky and block light, 0..255 for 0..15 */
    uint8_t r, g, b, a;  /* tint * face shade * ambient occlusion */
} HVertex;

#define HV_POS_SCALE 512.0

enum { HM_SOLID = 0, HM_CUTOUT = 1, HM_TRANSLUCENT = 2, HM_LAYERS = 3 };

typedef struct {
    HVertex *v;          /* quads of 4 vertices, counter-clockwise from outside */
    size_t count;        /* vertices (a multiple of 4) */
    size_t cap;
    int origin[3];       /* world position of the fixed point zero */
} HVertexBuf;

static int16_t hv_pack_pos(double world, int origin)
{
    double v = (world - (double)origin) * HV_POS_SCALE;

    if (v > 32767.0) v = 32767.0;
    if (v < -32768.0) v = -32768.0;
    return (int16_t)lrint(v);
}

static uint16_t hv_pack_uv(float t)
{
    float v = t * 65535.0f;

    if (v < 0.0f) v = 0.0f;
    if (v > 65535.0f) v = 65535.0f;
    return (uint16_t)(v + 0.5f);
}

static double hv_x(const HVertexBuf *b, const HVertex *v) { return (double)b->origin[0] + (double)v->x / HV_POS_SCALE; }
static double hv_y(const HVertexBuf *b, const HVertex *v) { return (double)b->origin[1] + (double)v->y / HV_POS_SCALE; }
static double hv_z(const HVertexBuf *b, const HVertex *v) { return (double)b->origin[2] + (double)v->z / HV_POS_SCALE; }

static void hv_set(const HVertexBuf *b, HVertex *v, double x, double y, double z, float u,
    float tv, float r, float g, float bl, int a, float sky, float blk);

typedef struct {
    HVertexBuf layer[HM_LAYERS];
} HMesh;

enum { D_DOWN, D_UP, D_NORTH, D_SOUTH, D_WEST, D_EAST };

static const int DV[6][3] = {
    {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}
};
static const int OPP[6] = {1, 0, 3, 2, 5, 4};
static const int AXIS_OF[6] = {1, 1, 2, 2, 0, 0};
static const float DIR_SHADE[6] = {0.5f, 1.0f, 0.8f, 0.8f, 0.6f, 0.6f};

/* Brightness of a light value l (0..1 for light level 0..15) as the vertex
 * shader computes it: the vanilla lightmap curve (gamma blends the linear
 * level/(4 - 3 level) with its eased form), on top of an ambient floor, so a
 * face at light 0 is dim but never pure black. The Metal source below repeats
 * this formula: keep the two in step. */
#define HM_LIGHT_FLOOR 0.05f

static float hm_light_brightness(float l, float gamma)
{
    float v, g, b;

    if (l < 0.0f) l = 0.0f;
    if (l > 1.0f) l = 1.0f;
    v = l / (4.0f - 3.0f * l);
    g = 1.0f - powf(1.0f - v, 4.0f);
    b = v + (g - v) * gamma;
    return HM_LIGHT_FLOOR + (1.0f - HM_LIGHT_FLOOR) * b;
}
static const char *const DIR_NAME[6] = {"down", "up", "north", "south", "west", "east"};
/* Vanilla FaceInfo vertex order: 0 selects the element "from", 1 its "to". */
static const int FACE_CORNER[6][4][3] = {
    {{0, 0, 1}, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}},
    {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}},
    {{1, 1, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}},
    {{0, 1, 1}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}},
    {{0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 1, 1}},
    {{1, 1, 1}, {1, 0, 1}, {1, 0, 0}, {1, 1, 0}}
};

#define ATLAS_SIZE 2048
#define ATLAS_CELLS (ATLAS_SIZE / 16)
#define WORLD_MIN_Y (-64)
#define WORLD_MAX_Y 320

typedef struct {
    char *tex;
    float uv[4];
    int has_uv;
    int cull;
    int rot;
    int tint;
    int present;
} MFace;

typedef struct {
    float from[3], to[3];
    int has_rot;
    float origin[3];
    int axis;
    float angle;
    int rescale;
    int shade_dir;
    MFace face[6];
} MElem;

typedef struct {
    char *key;
    char *val;
} MTex;

/* display transforms of an item model (the "display" object) */
enum { HD_GUI, HD_GROUND, HD_FIXED, HD_FP_RIGHT, HD_FP_LEFT, HD_TP_RIGHT, HD_TP_LEFT, HD_COUNT };
static const char *const HD_NAME[HD_COUNT] = {
    "gui", "ground", "fixed", "firstperson_righthand", "firstperson_lefthand", "thirdperson_righthand", "thirdperson_lefthand"
};

typedef struct {
    int present;
    float rot[3], tr[3], sc[3];
} HDisp;

typedef struct {
    char *name;
    MTex *tex;
    int ntex;
    MElem *el;
    int nel;
    int generated;       /* inherits builtin/generated: the layerN textures are extruded */
    int gui_front;       /* gui_light "front" */
    HDisp disp[HD_COUNT];
    int bad_parent;      /* a parent that is neither a file nor a builtin model */
    int builtin;         /* a builtin/ parent (generated, entity, missing): no elements */
} Model;

typedef struct {
    char *name;
    int x, y, w, h;      /* pixels in the atlas */
    int layer;
    int missing;         /* the missing texture checkerboard stands in for a file that is not there */
    int animated;        /* first frame of an animation strip (.mcmeta) */
    float u0, v0, u1, v1;
} Sprite;

typedef struct {
    float p[4][3];       /* block space, 0..1 */
    float uv[4][2];      /* atlas */
    int8_t cull;         /* direction hidden by an occluding neighbour, or -1 */
    int8_t dir;          /* direction that selects the face shade */
    int8_t tint;
    uint8_t layer;
} Quad;

typedef struct {
    Quad *q;
    int nq;
    int weight;
} Alt;

typedef struct {
    Alt *alt;
    int nalt;
    int total;
} Group;

typedef struct {
    Group *g;
    int ng;
    int occ;             /* bit d: face d is fully covered and opaque */
    int fluid;           /* 0 none, 1 water, 2 lava */
    float fh;            /* FluidState.getOwnHeight of the fluid */
    int empty;           /* air */
    int hidden;          /* vanilla draws nothing for it: barrier, light, ... */
    int standin;         /* block entity renderer in vanilla: a cuboid of the particle texture here */
    int empty_model;     /* every model is only a particle texture and the block is no block entity */
    int empty_mp;        /* a multipart blockstate where no part applies to this state */
    int no_model;        /* no blockstate file, no matching variant or a model file that is missing */
    int missing_tex;     /* faces that use the missing texture (file not found) */
    int unresolved;      /* faces whose #variable has no value */
    int bad_parent;      /* models with a parent that cannot be found */
    int builtin;         /* models with a builtin/ parent and no elements of their own */
    int animated;        /* faces that use an animation strip (first frame) */
    char bad_tex[80];    /* first texture or model that gave a problem */
    char *first_model;   /* model of the first variant, for the particle texture */
} BakedState;

typedef struct HMesher {
    char *root;
    const HBlocks *blocks;
    Model **models;
    int nmodels, capmodels;
    Sprite *sprites;
    int nsprites, capsprites;
    uint8_t *atlas;
    uint8_t cells[ATLAS_CELLS * ATLAS_CELLS];
    unsigned version;
    int used_height;
    struct HAnim *anims; /* the animated sprites; the tick and the upload run under lock */
    int nanims, capanims;
    BakedState **states;
    HJson **bs_json;
    uint8_t *bs_loaded;
    uint32_t grass, foliage, dry_foliage;
    BakedState *au;      /* the state being baked: where the bake counts its problems */
    pthread_mutex_t lock;
} HMesher;

static char *str_dup(const char *s)
{
    size_t n = strlen(s) + 1U;
    char *p = malloc(n);

    if (p != NULL) memcpy(p, s, n);
    return p;
}

static const char *strip_ns(const char *s)
{
    return strncmp(s, "minecraft:", 10) == 0 ? s + 10 : s;
}

static uint8_t *read_asset(const HMesher *m, const char *rel, size_t *size)
{
    char path[1024];

    snprintf(path, sizeof(path), "%s/minecraft/%s", m->root, rel);
    return (uint8_t *)read_file(path, size);
}

static HJson *load_json(const HMesher *m, const char *rel)
{
    size_t n = 0;
    uint8_t *data = read_asset(m, rel, &n);
    HJson *j;

    if (data == NULL) return NULL;
    j = hjson_parse((const char *)data, n);
    free(data);
    return j;
}

/* ---- atlas ---- */

static int atlas_place(HMesher *m, int cw, int ch, int *cx, int *cy)
{
    int x, y, i, j;

    for (y = 0; y + ch <= ATLAS_CELLS; y++) {
        for (x = 0; x + cw <= ATLAS_CELLS; x++) {
            int free_ok = 1;

            for (j = 0; j < ch && free_ok; j++) {
                for (i = 0; i < cw; i++) {
                    if (m->cells[(y + j) * ATLAS_CELLS + x + i] != 0U) { free_ok = 0; break; }
                }
            }
            if (free_ok) {
                for (j = 0; j < ch; j++) {
                    memset(&m->cells[(y + j) * ATLAS_CELLS + x], 1, (size_t)cw);
                }
                *cx = x;
                *cy = y;
                return 1;
            }
        }
    }
    return 0;
}

static Sprite *sprite_add(HMesher *m, const char *name, const uint8_t *rgba, int w, int h)
{
    int cw = (w + 15) / 16, ch = (h + 15) / 16, cx = 0, cy = 0;
    Sprite *s;
    int x, y;
    long sum[3] = {0, 0, 0}, opaque = 0;
    int zero = 0, partial = 0;

    if (m->nsprites == m->capsprites) {
        int cap = m->capsprites == 0 ? 64 : m->capsprites * 2;
        Sprite *grown = realloc(m->sprites, (size_t)cap * sizeof(Sprite));

        if (grown == NULL) return NULL;
        m->sprites = grown;
        m->capsprites = cap;
    }
    if (!atlas_place(m, cw, ch, &cx, &cy)) return NULL;
    s = &m->sprites[m->nsprites++];
    memset(s, 0, sizeof(*s));
    s->name = str_dup(name);
    s->x = cx * 16;
    s->y = cy * 16;
    s->w = w;
    s->h = h;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const uint8_t *src = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4U;
            uint8_t a = src[3];

            if (a == 0U) zero++;
            else if (a != 255U) partial++;
            if (a > 0U) { sum[0] += src[0]; sum[1] += src[1]; sum[2] += src[2]; opaque++; }
        }
    }
    s->layer = partial > 0 ? HM_TRANSLUCENT : (zero > 0 ? HM_CUTOUT : HM_SOLID);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const uint8_t *src = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4U;
            uint8_t *dst = m->atlas + ((size_t)(s->y + y) * ATLAS_SIZE + (size_t)(s->x + x)) * 4U;

            memcpy(dst, src, 4);
            /* transparent texels take the average colour so mip levels do not
             * darken the edges of cut-out sprites */
            if (src[3] == 0U && opaque > 0) {
                dst[0] = (uint8_t)(sum[0] / opaque);
                dst[1] = (uint8_t)(sum[1] / opaque);
                dst[2] = (uint8_t)(sum[2] / opaque);
            }
        }
    }
    /* the rect is pulled in by 3% of a texel: a UV on the very edge of a tile, or the coarse
     * mips of a far quad, otherwise read the next tile of the atlas (stray magenta dots of the
     * missing texture next to the grass top) */
    s->u0 = ((float)s->x + 0.03f) / (float)ATLAS_SIZE;
    s->v0 = ((float)s->y + 0.03f) / (float)ATLAS_SIZE;
    s->u1 = ((float)(s->x + w) - 0.03f) / (float)ATLAS_SIZE;
    s->v1 = ((float)(s->y + h) - 0.03f) / (float)ATLAS_SIZE;
    m->version++;
    if (s->y + ch * 16 > m->used_height) m->used_height = s->y + ch * 16;
    return s;
}

/* ---- animated textures (SpriteContents.AnimatedTexture / AnimationState) ---- */

/* The mip chain of one 16x16 atlas tile (levels 1..4, 8x8 .. 1x1), built like the vanilla cutout
 * mipmaps: colours are weighted by alpha, and a tile whose alpha is only 0 or 255 (a cutout: grass,
 * flowers, leaves) has the alpha of each level scaled until as many texels pass the 0.5 cutoff as at
 * level 0. A plain box filter lets thin plants drop under the cutoff, and flicker, as the camera
 * moves. out[L] holds (16 >> L)^2 RGBA texels; out[0] is not used. The atlas (atlas_build_mips) and
 * the frames of the animated sprites use this one function, so a frame has the mips it would have
 * as a static texture. */
static void hatlas_tile_mips(const uint8_t *tile, uint8_t *out[5])
{
    int L, x, y, solid = 0, bin = 1;
    float cover;

    for (y = 0; y < 16 && bin; y++) {
        const uint8_t *p = tile + (size_t)y * 64U;

        for (x = 0; x < 16; x++, p += 4) {
            if (p[3] != 0 && p[3] != 255) { bin = 0; break; }
            if (p[3] == 255) solid++;
        }
    }
    cover = (float)solid / 256.0f;
    for (L = 1; L <= 4; L++) {
        int w = 16 >> L, bs = w, n = w * w, sw = 32 >> L, j;
        const uint8_t *src = L == 1 ? tile : out[L - 1];
        uint8_t *dst = out[L];

        for (y = 0; y < w; y++) {
            for (x = 0; x < w; x++) {
                const uint8_t *p0 = src + ((size_t)(2 * y) * (size_t)sw + (size_t)(2 * x)) * 4U;
                const uint8_t *p1 = p0 + 4, *p2 = p0 + (size_t)sw * 4U, *p3 = p2 + 4;
                unsigned sa = (unsigned)p0[3] + p1[3] + p2[3] + p3[3];
                uint8_t *o = dst + ((size_t)y * (size_t)w + (size_t)x) * 4U;
                int c;

                for (c = 0; c < 3; c++) {
                    unsigned v;

                    if (sa == 0U) v = ((unsigned)p0[c] + p1[c] + p2[c] + p3[c] + 2U) / 4U;
                    else v = ((unsigned)p0[c] * p0[3] + (unsigned)p1[c] * p1[3] +
                              (unsigned)p2[c] * p2[3] + (unsigned)p3[c] * p3[3] + sa / 2U) / sa;
                    o[c] = (uint8_t)v;
                }
                o[3] = (uint8_t)((sa + 2U) / 4U);
            }
        }
        if (bin) {
            int target = (int)(cover * (float)n + 0.5f), i;
            float lo = 0.25f, hi = 16.0f, scale = 1.0f;

            if (target > 0) {
                for (i = 0; i < 14; i++) {
                    float mid = sqrtf(lo * hi);
                    int count = 0;

                    for (j = 0; j < n; j++) if ((float)dst[(size_t)j * 4U + 3U] * mid >= 127.5f) count++;
                    if (count >= target) { hi = mid; scale = mid; } else lo = mid;
                }
                for (j = 0; j < n; j++) {
                    float v = (float)dst[(size_t)j * 4U + 3U] * scale;

                    dst[(size_t)j * 4U + 3U] = (uint8_t)(v > 255.0f ? 255.0f : v);
                }
            }
        }
        (void)bs;
    }
}

/* The "animation" section of name.png.mcmeta: AnimationMetadataSection + the frame list that
 * SpriteContents.createAnimatedTexture derives from it. */
typedef struct {
    int index;           /* frame of the strip (row-major, frames of fw x fh) */
    int time;            /* game ticks */
} HAnimFrame;

typedef struct {
    int fw, fh;          /* size of one frame (FrameSize) */
    int cols, total;     /* frames per row of the strip, frames in the strip */
    int nframes;         /* length of the playlist */
    int interpolate;
    HAnimFrame *frames;  /* the playlist; owned */
} HAnimInfo;

/* AnimationState: frame is the position in the playlist, sub the ticks spent on it. */
typedef struct {
    int frame, sub, dirty;
} HAnimState;

static void hanim_info_free(HAnimInfo *a)
{
    free(a->frames);
    a->frames = NULL;
    a->nframes = 0;
}

/* Reads the animation section of an .mcmeta of a texture of iw x ih pixels. Returns -1 when the
 * file has no animation section, 0 when it has one but the playlist has at most one frame (vanilla
 * then draws the texture still, cut to the frame size) and 1 when the texture is animated. fw/fh
 * are set for 0 and 1. */
static int hanim_parse(const char *text, size_t n, int iw, int ih, HAnimInfo *out)
{
    HJson *j = hjson_parse(text, n);
    const HJson *anim, *frames;
    int w, h, dtime;

    memset(out, 0, sizeof(*out));
    anim = hjson_get(j, "animation");
    if (anim == NULL) { hjson_free(j); return -1; }
    w = hjson_get(anim, "width") != NULL ? (int)hjson_num(hjson_get(anim, "width"), 0.0) : 0;
    h = hjson_get(anim, "height") != NULL ? (int)hjson_num(hjson_get(anim, "height"), 0.0) : 0;
    /* AnimationMetadataSection.calculateFrameSize */
    if (w > 0) { if (h <= 0) h = ih; }
    else if (h > 0) w = iw;
    else { w = iw < ih ? iw : ih; h = w; }
    if (w > iw) w = iw;
    if (h > ih) h = ih;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    out->fw = w;
    out->fh = h;
    out->cols = iw / w;
    if (out->cols < 1) out->cols = 1;
    out->total = out->cols * (ih / h);
    if (out->total < 1) out->total = 1;
    dtime = (int)hjson_num(hjson_get(anim, "frametime"), 1.0);
    if (dtime < 1) dtime = 1;
    out->interpolate = hjson_get(anim, "interpolate") != NULL &&
        hjson_get(anim, "interpolate")->type == HJ_BOOL && hjson_get(anim, "interpolate")->num != 0.0;
    frames = hjson_get(anim, "frames");
    if (frames != NULL && frames->type == HJ_ARR) {
        size_t i;

        out->frames = calloc(frames->count + 1U, sizeof(HAnimFrame));
        for (i = 0; i < frames->count && out->frames != NULL; i++) {
            const HJson *f = hjson_at(frames, i);
            int index, t;

            if (f == NULL) continue;
            if (f->type == HJ_OBJ) {
                index = (int)hjson_num(hjson_get(f, "index"), -1.0);
                t = hjson_get(f, "time") != NULL ? (int)hjson_num(hjson_get(f, "time"), 0.0) : dtime;
            } else {
                index = (int)hjson_num(f, -1.0);
                t = dtime;
            }
            /* a frame with a time under 1 or an index outside the strip is dropped */
            if (t <= 0 || index < 0 || index >= out->total) continue;
            out->frames[out->nframes].index = index;
            out->frames[out->nframes].time = t;
            out->nframes++;
        }
    } else {
        int i;

        out->frames = calloc((size_t)out->total + 1U, sizeof(HAnimFrame));
        for (i = 0; i < out->total && out->frames != NULL; i++) {
            out->frames[i].index = i;
            out->frames[i].time = dtime;
        }
        if (out->frames != NULL) out->nframes = out->total;
    }
    hjson_free(j);
    if (out->nframes <= 1) { hanim_info_free(out); return 0; }
    return 1;
}

static void hanim_state_init(HAnimState *s)
{
    s->frame = 0;
    s->sub = 0;
    s->dirty = 1;
}

/* SpriteContents.AnimationState.tick, once per client game tick (20 Hz). */
static void hanim_tick(const HAnimInfo *a, HAnimState *s)
{
    const HAnimFrame *cur = &a->frames[s->frame];

    s->sub++;
    s->dirty = 0;
    if (s->sub >= cur->time) {
        int old = cur->index;

        s->frame = (s->frame + 1) % a->nframes;
        s->sub = 0;
        if (old != a->frames[s->frame].index) s->dirty = 1;
    }
}

/* AnimationState.needsToDraw */
static int hanim_needs_draw(const HAnimInfo *a, const HAnimState *s)
{
    return a->interpolate || s->dirty;
}

/* What drawToAtlas draws: the strip frame now showing, the next one (the same when the sprite is
 * not interpolated) and the mix of the two as a count of thousandths (frameProgressAsInt). */
static void hanim_draw_params(const HAnimInfo *a, const HAnimState *s, int *cur, int *next, int *permille)
{
    float progress = (float)s->sub / (float)a->frames[s->frame].time;

    *cur = a->frames[s->frame].index;
    *next = a->interpolate ? a->frames[(s->frame + 1) % a->nframes].index : *cur;
    *permille = a->interpolate ? (int)(progress * 1000.0f) : 0;
}

/* animate_sprite_interpolate.fsh: mix(current, next, progress) in float on the unorm texels, written
 * to an RGBA8 target (round to nearest). */
static void hanim_mix(const uint8_t *a, const uint8_t *b, int permille, uint8_t *out, size_t texels)
{
    float t = (float)permille / 1000.0f;
    size_t i;

    for (i = 0; i < texels * 4U; i++) {
        float x = (float)a[i] / 255.0f, y = (float)b[i] / 255.0f;
        float r = (x * (1.0f - t) + y * t) * 255.0f + 0.5f;

        out[i] = (uint8_t)(r > 255.0f ? 255.0f : (r < 0.0f ? 0.0f : r));
    }
}

/* One animated sprite of the atlas: the playlist, where it is, and the mip chains of the frames
 * the playlist uses (levels 0..4, padded to whole 16x16 tiles like the sprite's cells). */
typedef struct HAnim {
    int sprite;          /* index in HMesher.sprites */
    HAnimInfo info;
    HAnimState st;
    int pending;         /* the atlas still shows another frame than the state */
    int tw, th;          /* size of level 0 of a chain: the cells of the sprite */
    int *slot;           /* strip frame -> chain, -1 when the playlist never shows it */
    uint8_t **lv;        /* chain c, level L: lv[c * 5 + L] */
    int nchain;
} HAnim;

static void hanim_free(HAnim *a)
{
    int i;

    if (a->lv != NULL) for (i = 0; i < a->nchain * 5; i++) free(a->lv[i]);
    free(a->lv);
    free(a->slot);
    hanim_info_free(&a->info);
    memset(a, 0, sizeof(*a));
}

/* The mip chain of frame f of the strip: the frame cut out, the texels of the transparent ones
 * given the average colour of the opaque ones (as sprite_add does) and the tiles mipped. */
static int hanim_build_chain(HAnim *a, const uint8_t *strip, int iw, int f, int chain)
{
    int fx = (f % a->info.cols) * a->info.fw, fy = (f / a->info.cols) * a->info.fh;
    int x, y, L, tx, ty, w = a->info.fw, h = a->info.fh;
    long sum[3] = {0, 0, 0}, opaque = 0;
    uint8_t **lv = &a->lv[chain * 5];

    for (L = 0; L < 5; L++) {
        lv[L] = calloc((size_t)(a->tw >> L) * (size_t)(a->th >> L), 4U);
        if (lv[L] == NULL) return 0;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const uint8_t *s = strip + ((size_t)(fy + y) * (size_t)iw + (size_t)(fx + x)) * 4U;

            if (s[3] > 0U) { sum[0] += s[0]; sum[1] += s[1]; sum[2] += s[2]; opaque++; }
        }
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const uint8_t *s = strip + ((size_t)(fy + y) * (size_t)iw + (size_t)(fx + x)) * 4U;
            uint8_t *d = lv[0] + ((size_t)y * (size_t)a->tw + (size_t)x) * 4U;

            memcpy(d, s, 4);
            if (s[3] == 0U && opaque > 0) {
                d[0] = (uint8_t)(sum[0] / opaque);
                d[1] = (uint8_t)(sum[1] / opaque);
                d[2] = (uint8_t)(sum[2] / opaque);
            }
        }
    }
    for (ty = 0; ty < a->th / 16; ty++) {
        for (tx = 0; tx < a->tw / 16; tx++) {
            uint8_t tile[16 * 16 * 4], m1[8 * 8 * 4], m2[4 * 4 * 4], m3[2 * 2 * 4], m4[4];
            uint8_t *o[5];

            o[0] = NULL; o[1] = m1; o[2] = m2; o[3] = m3; o[4] = m4;
            for (y = 0; y < 16; y++) {
                memcpy(tile + (size_t)y * 64U,
                    lv[0] + ((size_t)(ty * 16 + y) * (size_t)a->tw + (size_t)tx * 16U) * 4U, 64U);
            }
            hatlas_tile_mips(tile, o);
            for (L = 1; L <= 4; L++) {
                int bs = 16 >> L, lw = a->tw >> L;

                for (y = 0; y < bs; y++) {
                    memcpy(lv[L] + ((size_t)(ty * bs + y) * (size_t)lw + (size_t)(tx * bs)) * 4U,
                        o[L] + (size_t)y * (size_t)bs * 4U, (size_t)bs * 4U);
                }
            }
        }
    }
    return 1;
}

/* Registers the animation of a sprite whose first frame is already in the atlas. The strip is the
 * decoded texture. The info passes into the animation (it is cleared in the caller). */
static int hanim_init(HAnim *a, int sprite, HAnimInfo *info, const uint8_t *strip, int iw, int cw, int ch)
{
    int i, n = 0;

    memset(a, 0, sizeof(*a));
    a->sprite = sprite;
    a->info = *info;
    memset(info, 0, sizeof(*info));
    hanim_state_init(&a->st);
    a->st.dirty = 0;
    a->tw = cw * 16;
    a->th = ch * 16;
    a->slot = malloc((size_t)a->info.total * sizeof(int));
    if (a->slot == NULL) { hanim_free(a); return 0; }
    for (i = 0; i < a->info.total; i++) a->slot[i] = -1;
    for (i = 0; i < a->info.nframes; i++) {
        if (a->slot[a->info.frames[i].index] < 0) a->slot[a->info.frames[i].index] = n++;
    }
    a->lv = calloc((size_t)n * 5U, sizeof(uint8_t *));
    if (a->lv == NULL) { hanim_free(a); return 0; }
    a->nchain = n;
    for (i = 0; i < a->info.total; i++) {
        if (a->slot[i] >= 0 && !hanim_build_chain(a, strip, iw, i, a->slot[i])) { hanim_free(a); return 0; }
    }
    return 1;
}

/* The texels of level L of what the sprite shows now (tw >> L by th >> L, RGBA). */
static void hanim_level_pixels(const HAnim *a, int L, uint8_t *out)
{
    int cur, next, permille;
    size_t texels = (size_t)(a->tw >> L) * (size_t)(a->th >> L);

    hanim_draw_params(&a->info, &a->st, &cur, &next, &permille);
    if (a->info.interpolate) {
        hanim_mix(a->lv[a->slot[cur] * 5 + L], a->lv[a->slot[next] * 5 + L], permille, out, texels);
    } else {
        memcpy(out, a->lv[a->slot[cur] * 5 + L], texels * 4U);
    }
}

static void missing_pixels(uint8_t px[16 * 16 * 4])
{
    int x, y;

    /* the vanilla missing texture: magenta and black, 8 pixel squares */
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int on = ((x / 8) + (y / 8)) % 2;
            uint8_t *p = &px[((size_t)y * 16U + (size_t)x) * 4U];

            p[0] = on ? 248 : 0; p[1] = 0; p[2] = on ? 248 : 0; p[3] = 255;
        }
    }
}

/* ---- the animated sprites of a mesher ---- */

static void hm_anim_register(HMesher *m, int sprite, HAnimInfo *info, const uint8_t *strip, int iw)
{
    const Sprite *s = &m->sprites[sprite];
    HAnim a;

    /* a frame chain is 1.33 x the cells of the sprite; the playlists of vanilla are far below this */
    if (!hanim_init(&a, sprite, info, strip, iw, (s->w + 15) / 16, (s->h + 15) / 16)) return;
    if (m->nanims == m->capanims) {
        int cap = m->capanims == 0 ? 16 : m->capanims * 2;
        struct HAnim *grown = realloc(m->anims, (size_t)cap * sizeof(*grown));

        if (grown == NULL) { hanim_free(&a); return; }
        m->anims = grown;
        m->capanims = cap;
    }
    m->anims[m->nanims++] = a;
}

/* One client game tick for every animated sprite. The caller holds the lock. */
static void hm_anim_tick(HMesher *m)
{
    int i;

    for (i = 0; i < m->nanims; i++) {
        struct HAnim *a = &m->anims[i];

        hanim_tick(&a->info, &a->st);
        if (hanim_needs_draw(&a->info, &a->st)) a->pending = 1;
    }
}

static Sprite *get_sprite(HMesher *m, const char *name)
{
    char rel[512];
    size_t n = 0;
    uint8_t *data;
    HImage img;
    Sprite *s;
    int i;

    name = strip_ns(name);
    for (i = 0; i < m->nsprites; i++) {
        if (strcmp(m->sprites[i].name, name) == 0) return &m->sprites[i];
    }
    snprintf(rel, sizeof(rel), "textures/%s.png", name);
    data = read_asset(m, rel, &n);
    memset(&img, 0, sizeof(img));
    if (data == NULL || hpng_decode(data, n, &img) != 0) {
        uint8_t px[16 * 16 * 4];

        free(data);
        missing_pixels(px);
        s = sprite_add(m, name, px, 16, 16);
        if (s == NULL) return &m->sprites[0];
        s->missing = 1;
        s->layer = HM_SOLID;
        return s;
    }
    free(data);
    {
        HAnimInfo ai;
        char mrel[512];
        size_t mn = 0;
        uint8_t *md;
        int ar = -1;

        snprintf(mrel, sizeof(mrel), "textures/%s.png.mcmeta", name);
        md = read_asset(m, mrel, &mn);
        if (md != NULL) {
            ar = hanim_parse((const char *)md, mn, img.width, img.height, &ai);
            free(md);
        }
        if (ar >= 0) {
            /* the first frame of the playlist, cropped to the frame size */
            int fw = ai.fw, fh = ai.fh;
            int first = ar == 1 ? ai.frames[0].index : 0;
            int fx = (first % ai.cols) * fw, fy = (first / ai.cols) * fh;
            uint8_t *crop = malloc((size_t)fw * (size_t)fh * 4U);

            if (crop != NULL) {
                int y;

                for (y = 0; y < fh; y++) {
                    memcpy(crop + (size_t)y * (size_t)fw * 4U,
                        img.rgba + ((size_t)(fy + y) * (size_t)img.width + (size_t)fx) * 4U,
                        (size_t)fw * 4U);
                }
                s = sprite_add(m, name, crop, fw, fh);
                free(crop);
                if (s != NULL) {
                    s->animated = 1;
                    if (ar == 1) hm_anim_register(m, (int)(s - m->sprites), &ai, img.rgba, img.width);
                }
                hanim_info_free(&ai);
                himage_free(&img);
                return s != NULL ? s : &m->sprites[0];
            }
            hanim_info_free(&ai);
        }
    }
    s = sprite_add(m, name, img.rgba, img.width, img.height);
    himage_free(&img);
    return s != NULL ? s : &m->sprites[0];
}

/* ---- models ---- */

static void free_elem(MElem *e)
{
    int f;

    for (f = 0; f < 6; f++) free(e->face[f].tex);
}

static void model_free(Model *md)
{
    int i;

    if (md == NULL) return;
    for (i = 0; i < md->ntex; i++) { free(md->tex[i].key); free(md->tex[i].val); }
    for (i = 0; i < md->nel; i++) free_elem(&md->el[i]);
    free(md->tex);
    free(md->el);
    free(md->name);
    free(md);
}

static void model_set_tex(Model *md, const char *key, const char *val)
{
    int i;

    for (i = 0; i < md->ntex; i++) {
        if (strcmp(md->tex[i].key, key) == 0) {
            free(md->tex[i].val);
            md->tex[i].val = str_dup(val);
            return;
        }
    }
    {
        MTex *grown = realloc(md->tex, (size_t)(md->ntex + 1) * sizeof(MTex));

        if (grown == NULL) return;
        md->tex = grown;
        md->tex[md->ntex].key = str_dup(key);
        md->tex[md->ntex].val = str_dup(val);
        md->ntex++;
    }
}

static const char *model_tex(const Model *md, const char *key)
{
    int i;

    for (i = 0; i < md->ntex; i++) {
        if (strcmp(md->tex[i].key, key) == 0) return md->tex[i].val;
    }
    return NULL;
}

static int dir_from_name(const char *s)
{
    int d;

    for (d = 0; d < 6; d++) if (strcmp(s, DIR_NAME[d]) == 0) return d;
    return -1;
}

static void read3(const HJson *j, float out[3])
{
    int i;

    for (i = 0; i < 3; i++) out[i] = (float)hjson_num(hjson_at(j, (size_t)i), 0.0);
}

static int parse_elem(const HJson *je, MElem *e)
{
    const HJson *faces = hjson_get(je, "faces");
    const HJson *rot = hjson_get(je, "rotation");
    const char *so = hjson_str(hjson_get(je, "shade_direction_override"), NULL);
    int f;

    memset(e, 0, sizeof(*e));
    e->shade_dir = so != NULL ? dir_from_name(so) : -1;
    read3(hjson_get(je, "from"), e->from);
    read3(hjson_get(je, "to"), e->to);
    if (rot != NULL && hjson_get(rot, "axis") != NULL) {
        const char *ax = hjson_str(hjson_get(rot, "axis"), "y");

        e->has_rot = 1;
        e->axis = ax[0] == 'x' ? 0 : (ax[0] == 'z' ? 2 : 1);
        e->angle = (float)hjson_num(hjson_get(rot, "angle"), 0.0);
        read3(hjson_get(rot, "origin"), e->origin);
        e->rescale = hjson_num(hjson_get(rot, "rescale"), 0.0) != 0.0;
    }
    if (faces == NULL) return 1;
    for (f = 0; f < 6; f++) {
        const HJson *jf = hjson_get(faces, DIR_NAME[f]);
        const HJson *uv;
        MFace *mf = &e->face[f];
        const char *cf;

        if (jf == NULL) continue;
        mf->present = 1;
        mf->tex = str_dup(hjson_str(hjson_get(jf, "texture"), "#missing"));
        uv = hjson_get(jf, "uv");
        if (uv != NULL && uv->count >= 4U) {
            int i;

            mf->has_uv = 1;
            for (i = 0; i < 4; i++) mf->uv[i] = (float)hjson_num(hjson_at(uv, (size_t)i), 0.0);
        }
        cf = hjson_str(hjson_get(jf, "cullface"), NULL);
        mf->cull = cf != NULL ? dir_from_name(cf) : -1;
        mf->rot = (int)hjson_num(hjson_get(jf, "rotation"), 0.0);
        mf->tint = (int)hjson_num(hjson_get(jf, "tintindex"), -1.0);
    }
    return 1;
}

static Model *model_get(HMesher *m, const char *id, int depth)
{
    char rel[512];
    const char *name = strip_ns(id);
    HJson *j;
    Model *md;
    const HJson *tex, *els;
    const char *parent;
    int i;

    for (i = 0; i < m->nmodels; i++) {
        if (strcmp(m->models[i]->name, name) == 0) return m->models[i];
    }
    if (depth > 16) return NULL;
    snprintf(rel, sizeof(rel), "models/%s.json", name);
    j = load_json(m, rel);
    if (j == NULL) return NULL;
    md = calloc(1, sizeof(*md));
    if (md == NULL) { hjson_free(j); return NULL; }
    md->name = str_dup(name);
    parent = hjson_str(hjson_get(j, "parent"), NULL);
    if (parent != NULL) {
        Model *pm = model_get(m, parent, depth + 1);

        if (pm == NULL) {
            if (strncmp(strip_ns(parent), "builtin/", 8) == 0) md->builtin = 1;
            else md->bad_parent = 1;
        } else {
            md->bad_parent = pm->bad_parent;
            md->builtin = pm->builtin;
        }
        if (pm != NULL) {
            for (i = 0; i < pm->ntex; i++) model_set_tex(md, pm->tex[i].key, pm->tex[i].val);
            md->el = calloc((size_t)pm->nel + 1U, sizeof(MElem));
            if (md->el != NULL) {
                for (i = 0; i < pm->nel; i++) {
                    int f;

                    md->el[i] = pm->el[i];
                    for (f = 0; f < 6; f++) {
                        if (pm->el[i].face[f].tex != NULL) {
                            md->el[i].face[f].tex = str_dup(pm->el[i].face[f].tex);
                        }
                    }
                }
                md->nel = pm->nel;
            }
        }
    }
    if (parent != NULL && strcmp(strip_ns(parent), "builtin/generated") == 0) md->generated = 1;
    if (parent != NULL) {
        Model *pm = model_get(m, parent, depth + 1);

        if (pm != NULL) {
            md->generated = md->generated || pm->generated;
            md->gui_front = pm->gui_front;
            memcpy(md->disp, pm->disp, sizeof(md->disp));
        }
    }
    if (hjson_get(j, "gui_light") != NULL) {
        md->gui_front = strcmp(hjson_str(hjson_get(j, "gui_light"), "side"), "front") == 0;
    }
    {
        const HJson *dj = hjson_get(j, "display");
        int k;

        for (k = 0; dj != NULL && k < HD_COUNT; k++) {
            const HJson *e = hjson_get(dj, HD_NAME[k]);
            int c;

            if (e == NULL) continue;
            md->disp[k].present = 1;
            for (c = 0; c < 3; c++) {
                md->disp[k].rot[c] = (float)hjson_num(hjson_at(hjson_get(e, "rotation"), (size_t)c), 0.0);
                md->disp[k].tr[c] = (float)hjson_num(hjson_at(hjson_get(e, "translation"), (size_t)c), 0.0);
                md->disp[k].sc[c] = (float)hjson_num(hjson_at(hjson_get(e, "scale"), (size_t)c), 1.0);
            }
        }
    }
    tex = hjson_get(j, "textures");
    if (tex != NULL && tex->type == HJ_OBJ) {
        for (i = 0; i < (int)tex->count; i++) {
            const HJson *tv = tex->items[i];

            if (tv->type == HJ_OBJ) {
                /* 26.x texture object: {"sprite": ..., "force_translucent": true}.
                 * A leading '!' marks force_translucent in the stored value. */
                char buf[512];

                snprintf(buf, sizeof(buf), "%s%s",
                    hjson_num(hjson_get(tv, "force_translucent"), 0.0) != 0.0 ? "!" : "",
                    hjson_str(hjson_get(tv, "sprite"), ""));
                model_set_tex(md, tex->keys[i], buf);
            } else {
                model_set_tex(md, tex->keys[i], hjson_str(tv, ""));
            }
        }
    }
    els = hjson_get(j, "elements");
    if (els != NULL && els->type == HJ_ARR) {
        for (i = 0; i < md->nel; i++) free_elem(&md->el[i]);
        free(md->el);
        md->nel = 0;
        md->el = calloc(els->count + 1U, sizeof(MElem));
        if (md->el != NULL) {
            for (i = 0; i < (int)els->count; i++) {
                if (parse_elem(els->items[i], &md->el[md->nel])) md->nel++;
            }
        }
    }
    hjson_free(j);
    if (m->nmodels == m->capmodels) {
        int cap = m->capmodels == 0 ? 64 : m->capmodels * 2;
        Model **grown = realloc(m->models, (size_t)cap * sizeof(Model *));

        if (grown == NULL) { model_free(md); return NULL; }
        m->models = grown;
        m->capmodels = cap;
    }
    m->models[m->nmodels++] = md;
    return md;
}

/* ---- baking ---- */

static void default_uv(int dir, const float from[3], const float to[3], float uv[4])
{
    switch (dir) {
    case D_DOWN: uv[0] = from[0]; uv[1] = 16.0f - to[2]; uv[2] = to[0]; uv[3] = 16.0f - from[2]; break;
    case D_UP: uv[0] = from[0]; uv[1] = from[2]; uv[2] = to[0]; uv[3] = to[2]; break;
    case D_NORTH: uv[0] = 16.0f - to[0]; uv[1] = 16.0f - to[1]; uv[2] = 16.0f - from[0]; uv[3] = 16.0f - from[1]; break;
    case D_SOUTH: uv[0] = from[0]; uv[1] = 16.0f - to[1]; uv[2] = to[0]; uv[3] = 16.0f - from[1]; break;
    case D_WEST: uv[0] = from[2]; uv[1] = 16.0f - to[1]; uv[2] = to[2]; uv[3] = 16.0f - from[1]; break;
    default: uv[0] = 16.0f - to[2]; uv[1] = 16.0f - to[1]; uv[2] = 16.0f - from[2]; uv[3] = 16.0f - from[1]; break;
    }
}

/* texture coordinate of a world-space position on a face (uvlock) */
static void lock_uv(int dir, const float p[3], float *u, float *v)
{
    switch (dir) {
    case D_DOWN: *u = p[0]; *v = 16.0f - p[2]; break;
    case D_UP: *u = p[0]; *v = p[2]; break;
    case D_NORTH: *u = 16.0f - p[0]; *v = 16.0f - p[1]; break;
    case D_SOUTH: *u = p[0]; *v = 16.0f - p[1]; break;
    case D_WEST: *u = p[2]; *v = 16.0f - p[1]; break;
    default: *u = 16.0f - p[2]; *v = 16.0f - p[1]; break;
    }
}

static void rotate_axis(float v[3], int axis, float deg)
{
    float r = deg * 3.14159265358979f / 180.0f;
    float c = cosf(r), s = sinf(r);
    float a, b;

    if (axis == 1) { a = v[0]; b = v[2]; v[0] = a * c + b * s; v[2] = -a * s + b * c; }
    else if (axis == 0) { a = v[1]; b = v[2]; v[1] = a * c - b * s; v[2] = a * s + b * c; }
    else { a = v[0]; b = v[1]; v[0] = a * c - b * s; v[1] = a * s + b * c; }
}

/* variant rotation of the model: x then y, clockwise as the game turns it */
static void variant_rotate(float v[3], int xrot, int yrot, int is_point)
{
    float off = is_point ? 8.0f : 0.0f;
    int k;

    for (k = 0; k < xrot / 90 % 4; k++) {
        float y = v[1] - off, z = v[2] - off;

        v[1] = z + off;
        v[2] = -y + off;
    }
    for (k = 0; k < yrot / 90 % 4; k++) {
        float x = v[0] - off, z = v[2] - off;

        v[0] = -z + off;
        v[2] = x + off;
    }
}

static int nearest_dir(const float n[3])
{
    float ax = fabsf(n[0]), ay = fabsf(n[1]), az = fabsf(n[2]);

    if (ay >= ax && ay >= az) return n[1] < 0.0f ? D_DOWN : D_UP;
    if (az >= ax) return n[2] < 0.0f ? D_NORTH : D_SOUTH;
    return n[0] < 0.0f ? D_WEST : D_EAST;
}

static int rotate_dir(int dir, int xrot, int yrot)
{
    float n[3];
    int i;

    for (i = 0; i < 3; i++) n[i] = (float)DV[dir][i];
    variant_rotate(n, xrot, yrot, 0);
    return nearest_dir(n);
}

static const char *resolve_tex(const Model *md, const char *t)
{
    int guard;

    for (guard = 0; guard < 12 && t != NULL && t[0] == '#'; guard++) t = model_tex(md, t + 1);
    return (t == NULL || t[0] == '#') ? NULL : t;
}

static int bake_face(HMesher *m, const Model *md, const MElem *e, int f, int xrot,
    int yrot, int uvlock, Quad *q)
{
    const MFace *mf = &e->face[f];
    const char *texname = resolve_tex(md, mf->tex);
    Sprite *sp;
    float pos[4][3], uv[4], n[3];

    /* a face texture written without the '#' (the 26.3 heavy_core model does it) names
     * a variable of the model when there is one: the game would draw a missing
     * texture, a block with an obvious intent should not */
    if (mf->tex != NULL && mf->tex[0] != '#' && strchr(mf->tex, '/') == NULL &&
            model_tex(md, mf->tex) != NULL) {
        texname = resolve_tex(md, model_tex(md, mf->tex));
    }
    float uvr[4][2];
    int i, c, dir, force_translucent = 0;

    if (!mf->present) return 0;
    if (texname == NULL) {
        /* a #variable nobody defines: the game draws the missing texture */
        if (m->au != NULL) {
            m->au->unresolved++;
            if (m->au->bad_tex[0] == '\0') snprintf(m->au->bad_tex, sizeof(m->au->bad_tex), "%s", mf->tex);
        }
        texname = "missingno";
    }
    if (texname[0] == '!') { force_translucent = 1; texname++; }
    sp = get_sprite(m, texname);
    if (m->au != NULL) {
        if (sp->missing || (sp == &m->sprites[0] && strcmp(strip_ns(texname), "white") != 0)) {
            m->au->missing_tex++;
            if (m->au->bad_tex[0] == '\0') snprintf(m->au->bad_tex, sizeof(m->au->bad_tex), "%s", texname);
        }
        if (sp->animated) m->au->animated++;
    }
    for (i = 0; i < 4; i++) {
        for (c = 0; c < 3; c++) pos[i][c] = FACE_CORNER[f][i][c] ? e->to[c] : e->from[c];
    }
    if (e->has_rot) {
        float s = 1.0f;

        if (e->rescale) {
            float cs = cosf(e->angle * 3.14159265358979f / 180.0f);

            s = cs > 0.01f ? 1.0f / cs : 1.0f;
        }
        for (i = 0; i < 4; i++) {
            float v[3];

            for (c = 0; c < 3; c++) v[c] = pos[i][c] - e->origin[c];
            for (c = 0; c < 3; c++) if (c != e->axis) v[c] *= s;
            rotate_axis(v, e->axis, e->angle);
            for (c = 0; c < 3; c++) pos[i][c] = v[c] + e->origin[c];
        }
    }
    for (c = 0; c < 3; c++) n[c] = (float)DV[f][c];
    if (e->has_rot) rotate_axis(n, e->axis, e->angle);
    variant_rotate(n, xrot, yrot, 0);
    dir = e->shade_dir >= 0 ? e->shade_dir : nearest_dir(n);
    for (i = 0; i < 4; i++) variant_rotate(pos[i], xrot, yrot, 1);
    if (mf->has_uv) memcpy(uv, mf->uv, sizeof(uv));
    else default_uv(f, e->from, e->to, uv);
    for (i = 0; i < 4; i++) {
        int sh = (i + mf->rot / 90) % 4;

        uvr[i][0] = (sh == 0 || sh == 1) ? uv[0] : uv[2];
        uvr[i][1] = (sh == 0 || sh == 3) ? uv[1] : uv[3];
        if (uvlock && (xrot != 0 || yrot != 0)) {
            lock_uv(nearest_dir(n), pos[i], &uvr[i][0], &uvr[i][1]);
        }
    }
    for (i = 0; i < 4; i++) {
        for (c = 0; c < 3; c++) q->p[i][c] = pos[i][c] / 16.0f;
        q->uv[i][0] = sp->u0 + (uvr[i][0] / 16.0f) * (sp->u1 - sp->u0);
        q->uv[i][1] = sp->v0 + (uvr[i][1] / 16.0f) * (sp->v1 - sp->v0);
    }
    q->cull = (int8_t)(mf->cull >= 0 ? rotate_dir(mf->cull, xrot, yrot) : -1);
    q->dir = (int8_t)dir;
    q->tint = (int8_t)mf->tint;
    q->layer = (uint8_t)(force_translucent ? HM_TRANSLUCENT : sp->layer);
    return 1;
}

static int bake_model(HMesher *m, const char *model_id, int xrot, int yrot,
    int uvlock, Alt *alt)
{
    Model *md = model_get(m, model_id, 0);
    int i, f, cap;

    alt->q = NULL;
    alt->nq = 0;
    if (md == NULL) {
        if (m->au != NULL) {
            m->au->no_model++;
            if (m->au->bad_tex[0] == '\0') snprintf(m->au->bad_tex, sizeof(m->au->bad_tex), "model %s", model_id);
        }
        return 0;
    }
    if (m->au != NULL) {
        if (md->bad_parent) m->au->bad_parent++;
        if (md->builtin && md->nel == 0) m->au->builtin++;
    }
    cap = md->nel * 6;
    if (cap == 0) return 1;
    alt->q = calloc((size_t)cap, sizeof(Quad));
    if (alt->q == NULL) return 0;
    for (i = 0; i < md->nel; i++) {
        for (f = 0; f < 6; f++) {
            if (bake_face(m, md, &md->el[i], f, xrot, yrot, uvlock, &alt->q[alt->nq])) alt->nq++;
        }
    }
    return 1;
}

/* A box of one texture, never culled: the cube the game draws for a model it
 * cannot find (missing texture) and the stand-in of a block entity. Boxes are
 * in 1/16 block. */
static int bake_box(HMesher *m, const char *tex, const float from[3], const float to[3],
    Alt *alt)
{
    Model md;
    MTex mt;
    MElem e;
    int f, c;

    memset(&md, 0, sizeof(md));
    memset(&e, 0, sizeof(e));
    mt.key = (char *)"all";
    mt.val = (char *)tex;
    md.tex = &mt;
    md.ntex = 1;
    for (c = 0; c < 3; c++) { e.from[c] = from[c]; e.to[c] = to[c]; }
    e.shade_dir = -1;
    for (f = 0; f < 6; f++) {
        e.face[f].present = 1;
        e.face[f].tex = (char *)"#all";
        e.face[f].cull = -1;
        e.face[f].tint = -1;
    }
    alt->q = calloc(6, sizeof(Quad));
    alt->nq = 0;
    if (alt->q == NULL) return 0;
    for (f = 0; f < 6; f++) {
        if (bake_face(m, &md, &e, f, 0, 0, 0, &alt->q[alt->nq])) alt->nq++;
    }
    return 1;
}

static int when_match(const HMesher *m, const HJson *when, int state);

static int when_cond(const HMesher *m, const HJson *cond, int state)
{
    size_t i;

    for (i = 0; i < cond->count; i++) {
        const char *key = cond->keys[i];
        const HJson *val = cond->items[i];

        if (strcmp(key, "OR") == 0 || strcmp(key, "AND") == 0) {
            size_t k;
            int any = 0, all = 1;

            for (k = 0; k < val->count; k++) {
                if (when_cond(m, val->items[k], state)) any = 1; else all = 0;
            }
            if (!(key[0] == 'O' ? any : all)) return 0;
        } else {
            const char *have = hb_prop(m->blocks, state, key);
            char want[128];
            char *tok, *save = NULL;
            int ok = 0;

            if (have == NULL) return 0;
            if (val->type == HJ_BOOL) snprintf(want, sizeof(want), "%s", val->num != 0.0 ? "true" : "false");
            else if (val->type == HJ_NUM) snprintf(want, sizeof(want), "%d", (int)val->num);
            else snprintf(want, sizeof(want), "%s", hjson_str(val, ""));
            for (tok = strtok_r(want, "|", &save); tok != NULL; tok = strtok_r(NULL, "|", &save)) {
                if (tok[0] == '!' ? strcmp(tok + 1, have) != 0 : strcmp(tok, have) == 0) ok = 1;
            }
            if (!ok) return 0;
        }
    }
    return 1;
}

static int when_match(const HMesher *m, const HJson *when, int state)
{
    return when == NULL || when_cond(m, when, state);
}

static int variant_match(const HMesher *m, const char *key, int state)
{
    char buf[256];
    char *tok, *save = NULL;

    if (key[0] == '\0') return 1;
    snprintf(buf, sizeof(buf), "%s", key);
    for (tok = strtok_r(buf, ",", &save); tok != NULL; tok = strtok_r(NULL, ",", &save)) {
        char *eq = strchr(tok, '=');
        const char *have;

        if (eq == NULL) return 0;
        *eq = '\0';
        have = hb_prop(m->blocks, state, tok);
        if (have == NULL || strcmp(have, eq + 1) != 0) return 0;
    }
    return 1;
}

static void group_add(BakedState *bs, const HJson *apply, HMesher *m)
{
    Group *grown = realloc(bs->g, (size_t)(bs->ng + 1) * sizeof(Group));
    Group *g;
    size_t count, i;

    if (grown == NULL || apply == NULL) return;
    bs->g = grown;
    g = &bs->g[bs->ng];
    memset(g, 0, sizeof(*g));
    count = apply->type == HJ_ARR ? apply->count : 1U;
    g->alt = calloc(count, sizeof(Alt));
    if (g->alt == NULL) return;
    for (i = 0; i < count; i++) {
        const HJson *v = apply->type == HJ_ARR ? apply->items[i] : apply;
        const char *model = hjson_str(hjson_get(v, "model"), NULL);
        Alt *alt = &g->alt[g->nalt];

        if (model == NULL) continue;
        if (bs->first_model == NULL) bs->first_model = str_dup(model);
        if (!bake_model(m, model, (int)hjson_num(hjson_get(v, "x"), 0.0),
                (int)hjson_num(hjson_get(v, "y"), 0.0),
                hjson_num(hjson_get(v, "uvlock"), 0.0) != 0.0, alt)) {
            /* a model that is not there: the game shows the missing cube */
            static const float lo[3] = {0.0f, 0.0f, 0.0f}, hi[3] = {16.0f, 16.0f, 16.0f};

            if (!bake_box(m, "missingno", lo, hi, alt)) continue;
        }
        alt->weight = (int)hjson_num(hjson_get(v, "weight"), 1.0);
        if (alt->weight < 1) alt->weight = 1;
        g->total += alt->weight;
        g->nalt++;
    }
    if (g->nalt > 0) bs->ng++;
    else free(g->alt);
}

static int is_water_plant(const char *n)
{
    return strcmp(n, "kelp") == 0 || strcmp(n, "kelp_plant") == 0 ||
        strcmp(n, "seagrass") == 0 || strcmp(n, "tall_seagrass") == 0 ||
        strcmp(n, "bubble_column") == 0;
}

/* ---- stand-ins for the blocks vanilla draws with a block entity renderer ----
 * The chunk mesh of the game has no geometry for a chest, a bed, a sign, a banner,
 * a head, a shulker box, a decorated pot or the end portal: their blockstate model
 * is only a particle texture. The renderer here has no block entity models, so it
 * draws the outline of the block in the particle texture instead of nothing.
 * The outline shapes of those blocks are the vanilla ones (api.h does not expose
 * the physics shapes to the renderer). */

static int name_ends(const char *name, const char *suffix)
{
    size_t a = strlen(name), b = strlen(suffix);

    return a >= b && strcmp(name + a - b, suffix) == 0;
}

static void box_set(float lo[3], float hi[3], float x0, float y0, float z0, float x1,
    float y1, float z1)
{
    lo[0] = x0; lo[1] = y0; lo[2] = z0;
    hi[0] = x1; hi[1] = y1; hi[2] = z1;
}

/* A flat box against the wall opposite to the way the block faces. */
static void wall_box(float lo[3], float hi[3], const char *facing, float w0, float w1,
    float y0, float y1, float back, float front)
{
    /* w0..w1: extent along the wall; back..front: depth from the wall side (0 = wall) */
    if (facing == NULL) facing = "north";
    if (strcmp(facing, "south") == 0) box_set(lo, hi, w0, y0, 16.0f - front, w1, y1, 16.0f - back);
    else if (strcmp(facing, "east") == 0) box_set(lo, hi, back, y0, w0, front, y1, w1);
    else if (strcmp(facing, "west") == 0) box_set(lo, hi, 16.0f - front, y0, w0, 16.0f - back, y1, w1);
    else box_set(lo, hi, w0, y0, back, w1, y1, front);
}

/* Returns 1 when the block is a block entity the table knows, 0 for the rest: a block
 * whose model is only a particle texture and that is no block entity draws nothing. */
static int standin_box(const char *name, int state, const HBlocks *hb, float lo[3], float hi[3])
{
    const char *facing = hb_prop(hb, state, "facing");

    if (name_ends(name, "shulker_box")) { box_set(lo, hi, 0, 0, 0, 16, 16, 16); return 1; }
    if (name_ends(name, "chest")) {
        const char *type = hb_prop(hb, state, "type");

        box_set(lo, hi, 1, 0, 1, 15, 14, 15);
        if (type != NULL && facing != NULL && strcmp(type, "single") != 0) {
            /* the double chest reaches to its other half: left is the clockwise side */
            static const char *const cw[4] = {"east", "south", "west", "north"};
            static const char *const dirs[4] = {"north", "east", "south", "west"};
            int k, f = 0;

            for (k = 0; k < 4; k++) if (strcmp(dirs[k], facing) == 0) f = k;
            {
                const char *to = strcmp(type, "left") == 0 ? cw[f] : cw[(f + 2) % 4];

                if (strcmp(to, "north") == 0) lo[2] = 0;
                else if (strcmp(to, "south") == 0) hi[2] = 16;
                else if (strcmp(to, "west") == 0) lo[0] = 0;
                else hi[0] = 16;
            }
        }
        return 1;
    }
    if (name_ends(name, "_bed")) { box_set(lo, hi, 0, 0, 0, 16, 9, 16); return 1; }
    if (name_ends(name, "wall_hanging_sign")) {
        if (facing != NULL && (facing[0] == 'e' || facing[0] == 'w')) box_set(lo, hi, 6, 14, 0, 10, 16, 16);
        else box_set(lo, hi, 0, 14, 6, 16, 16, 10);
        return 1;
    }
    if (name_ends(name, "hanging_sign")) { box_set(lo, hi, 3, 0, 3, 13, 16, 13); return 1; }
    if (name_ends(name, "wall_sign")) { wall_box(lo, hi, facing, 0, 16, 4.5f, 12.5f, 14, 16); return 1; }
    if (name_ends(name, "_sign")) { box_set(lo, hi, 4, 0, 4, 12, 16, 12); return 1; }
    if (name_ends(name, "wall_banner")) { wall_box(lo, hi, facing, 0, 16, 0, 12, 14, 16); return 1; }
    if (name_ends(name, "_banner")) { box_set(lo, hi, 4, 0, 4, 12, 16, 12); return 1; }
    if (name_ends(name, "wall_skull") || name_ends(name, "wall_head")) {
        if (strncmp(name, "dragon", 6) == 0 || strncmp(name, "piglin", 6) == 0) {
            wall_box(lo, hi, facing, 3, 13, 4, 12, 8, 16);
        } else {
            wall_box(lo, hi, facing, 4, 12, 4, 12, 8, 16);
        }
        return 1;
    }
    if (name_ends(name, "_skull") || name_ends(name, "_head")) {
        if (strncmp(name, "dragon", 6) == 0 || strncmp(name, "piglin", 6) == 0) box_set(lo, hi, 3, 0, 3, 13, 8, 13);
        else box_set(lo, hi, 4, 0, 4, 12, 8, 12);
        return 1;
    }
    if (strcmp(name, "decorated_pot") == 0) { box_set(lo, hi, 1, 0, 1, 15, 16, 15); return 1; }
    if (strcmp(name, "conduit") == 0) { box_set(lo, hi, 5, 5, 5, 11, 11, 11); return 1; }
    if (strcmp(name, "end_portal") == 0) { box_set(lo, hi, 0, 0, 0, 16, 12, 16); return 1; }
    if (strcmp(name, "end_gateway") == 0) { box_set(lo, hi, 0, 0, 0, 16, 16, 16); return 1; }
    if (name_ends(name, "copper_golem_statue")) { box_set(lo, hi, 3, 0, 3, 13, 14, 13); return 1; }
    return 0;
}

/* The texture of a stand-in: the particle texture of the block model, black for
 * the end portal and gateway (their starry surface is a shader in the game). */
static const char *standin_texture(HMesher *m, const BakedState *bs, const char *name)
{
    const Model *md;
    const char *t;

    if (strcmp(name, "end_portal") == 0 || strcmp(name, "end_gateway") == 0) {
        return "block/black_concrete";
    }
    md = bs->first_model != NULL ? model_get(m, bs->first_model, 0) : NULL;
    t = md != NULL ? resolve_tex(md, "#particle") : NULL;
    return t != NULL ? t : "missingno";
}

static int standin_group(HMesher *m, BakedState *bs, const char *tex, const float lo[3],
    const float hi[3])
{
    Group *grown = realloc(bs->g, (size_t)(bs->ng + 1) * sizeof(Group));
    Group *g;

    if (grown == NULL) return 0;
    bs->g = grown;
    g = &bs->g[bs->ng];
    memset(g, 0, sizeof(*g));
    g->alt = calloc(1, sizeof(Alt));
    if (g->alt == NULL) return 0;
    if (!bake_box(m, tex, lo, hi, &g->alt[0])) { free(g->alt); return 0; }
    g->alt[0].weight = 1;
    g->total = 1;
    g->nalt = 1;
    bs->ng++;
    return 1;
}

static BakedState *state_get(HMesher *m, int state)
{
    BakedState *bs;
    const char *full, *name;
    int block, g;

    if (state < 0 || state >= hb_state_count(m->blocks)) return NULL;
    if (m->states[state] != NULL) return m->states[state];
    bs = calloc(1, sizeof(*bs));
    if (bs == NULL) return NULL;
    m->states[state] = bs;
    full = hb_name(m->blocks, state);
    name = full != NULL ? strip_ns(full) : "air";
    if (strcmp(name, "air") == 0 || strcmp(name, "cave_air") == 0 ||
            strcmp(name, "void_air") == 0) {
        bs->empty = 1;
        bs->hidden = 1;
        return bs;
    }
    /* RenderShape.INVISIBLE in vanilla: no model is drawn without a debug aid */
    if (strcmp(name, "barrier") == 0 || strcmp(name, "light") == 0 ||
            strcmp(name, "structure_void") == 0 || strcmp(name, "moving_piston") == 0) {
        bs->empty = 1;
        bs->hidden = 1;
        return bs;
    }
    if (strcmp(name, "water") == 0 || strcmp(name, "lava") == 0) {
        const char *lv = hb_prop(m->blocks, state, "level");
        int lvl = lv != NULL ? atoi(lv) : 0;

        bs->fluid = name[0] == 'w' ? 1 : 2;
        bs->empty = 1;
        /* FlowingFluid.getOwnHeight: amount / 9 (a source and a falling column are 8) */
        bs->fh = (lvl >= 1 && lvl <= 7 ? (float)(8 - lvl) : 8.0f) / 9.0f;
        return bs;
    }
    {
        const char *wl = hb_prop(m->blocks, state, "waterlogged");

        if ((wl != NULL && strcmp(wl, "true") == 0) || is_water_plant(name)) { bs->fluid = 1; bs->fh = 8.0f / 9.0f; }
    }
    block = hb_block_of(m->blocks, state);
    m->au = bs;
    if (!m->bs_loaded[block]) {
        char rel[256];

        snprintf(rel, sizeof(rel), "blockstates/%s.json", name);
        m->bs_json[block] = load_json(m, rel);
        m->bs_loaded[block] = 1;
    }
    {
        const HJson *js = m->bs_json[block];
        const HJson *variants = hjson_get(js, "variants");
        const HJson *multipart = hjson_get(js, "multipart");
        size_t i;

        if (variants != NULL && variants->type == HJ_OBJ) {
            for (i = 0; i < variants->count; i++) {
                if (variant_match(m, variants->keys[i], state)) {
                    group_add(bs, variants->items[i], m);
                    break;
                }
            }
        } else if (multipart != NULL && multipart->type == HJ_ARR) {
            for (i = 0; i < multipart->count; i++) {
                const HJson *part = multipart->items[i];

                if (when_match(m, hjson_get(part, "when"), state)) {
                    group_add(bs, hjson_get(part, "apply"), m);
                }
            }
        }
    }
    if (bs->ng == 0 && (m->bs_json[block] == NULL ||
            hjson_get(m->bs_json[block], "multipart") == NULL)) {
        /* no blockstate file, or no variant for this state: the missing cube */
        static const float lo[3] = {0.0f, 0.0f, 0.0f}, hi[3] = {16.0f, 16.0f, 16.0f};

        bs->no_model = 1;
        if (bs->bad_tex[0] == '\0') snprintf(bs->bad_tex, sizeof(bs->bad_tex), "blockstate %s", name);
        standin_group(m, bs, "missingno", lo, hi);
    } else if (bs->ng > 0 && bs->no_model == 0) {
        int total = 0;

        for (g = 0; g < bs->ng; g++) total += bs->g[g].alt[0].nq;
        if (total == 0) {
            float lo[3], hi[3];

            if (standin_box(name, state, m->blocks, lo, hi)) {
                if (standin_group(m, bs, standin_texture(m, bs, name), lo, hi)) bs->standin = 1;
            } else {
                bs->empty_model = 1;
            }
        }
    } else if (bs->ng == 0) {
        bs->empty_mp = 1;
    }
    m->au = NULL;
    for (g = 0; g < bs->ng; g++) {
        int a, i;

        for (a = 0; a < bs->g[g].nalt; a++) {
            for (i = 0; i < bs->g[g].alt[a].nq; i++) {
                Quad *q = &bs->g[g].alt[a].q[i];

                if (q->layer == HM_SOLID && strstr(name, "leaves") != NULL) q->layer = HM_CUTOUT;
            }
        }
        {
            const Alt *alt = &bs->g[g].alt[0];

            for (i = 0; i < alt->nq; i++) {
                const Quad *q = &alt->q[i];
                int ax, c, full_face = 1;
                float lo = 1e9f, hi = -1e9f;

                if (q->cull < 0 || q->layer != HM_SOLID) continue;
                ax = AXIS_OF[q->cull];
                for (c = 0; c < 4; c++) {
                    float d = q->p[c][ax] - (float)(q->cull & 1);

                    if (fabsf(d) > 0.001f) full_face = 0;
                }
                for (c = 0; c < 3 && full_face; c++) {
                    int v;

                    if (c == ax) continue;
                    lo = 1e9f; hi = -1e9f;
                    for (v = 0; v < 4; v++) {
                        if (q->p[v][c] < lo) lo = q->p[v][c];
                        if (q->p[v][c] > hi) hi = q->p[v][c];
                    }
                    if (lo > 0.001f || hi < 0.999f) full_face = 0;
                }
                if (full_face) bs->occ |= 1 << q->cull;
            }
        }
    }
    return bs;
}

/* ---- colours ---- */

static uint32_t colormap_pixel(const HMesher *m, const char *rel, int x, int y,
    uint32_t fallback)
{
    size_t n = 0;
    uint8_t *data = read_asset(m, rel, &n);
    HImage img;
    uint32_t out = fallback;

    if (data == NULL) return fallback;
    if (hpng_decode(data, n, &img) == 0) {
        if (x < img.width && y < img.height) {
            const uint8_t *p = img.rgba + ((size_t)y * (size_t)img.width + (size_t)x) * 4U;

            out = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
        }
        himage_free(&img);
    }
    free(data);
    return out;
}

static void unpack_rgb(uint32_t c, float out[3])
{
    out[0] = (float)((c >> 16) & 255U) / 255.0f;
    out[1] = (float)((c >> 8) & 255U) / 255.0f;
    out[2] = (float)(c & 255U) / 255.0f;
}

/* The tint of a face whose model has a tintindex, as the vanilla block colour
 * providers give it (default biome colours here). Returns 0 when the block has no
 * provider: the game then draws the texture untinted (white), which for a grey texture
 * is a defect the audit flags. Tint index -1 is plain white and returns 1. */
static int tint_rgb(const HMesher *m, const char *name, int tint, int state, float out[3])
{
    out[0] = out[1] = out[2] = 1.0f;
    if (tint < 0) return 1;
    if (strcmp(name, "grass_block") == 0 || strcmp(name, "short_grass") == 0 ||
            strcmp(name, "tall_grass") == 0 || strcmp(name, "fern") == 0 ||
            strcmp(name, "large_fern") == 0 || strcmp(name, "sugar_cane") == 0 ||
            strcmp(name, "bush") == 0 || strncmp(name, "potted_fern", 11) == 0 ||
            strcmp(name, "pink_petals") == 0 || strcmp(name, "wildflowers") == 0) {
        /* the flowerbeds tint only their stem (index 1) */
        if ((strcmp(name, "pink_petals") == 0 || strcmp(name, "wildflowers") == 0) && tint == 0) return 1;
        unpack_rgb(m->grass, out);
    } else if (strcmp(name, "leaf_litter") == 0) {
        unpack_rgb(m->dry_foliage, out);
    } else if (strcmp(name, "birch_leaves") == 0) {
        unpack_rgb(0x80a755U, out);
    } else if (strcmp(name, "spruce_leaves") == 0) {
        unpack_rgb(0x619961U, out);
    } else if (strcmp(name, "mangrove_leaves") == 0) {
        unpack_rgb(0x92c648U, out);
    } else if (strcmp(name, "cherry_leaves") == 0 || strcmp(name, "pale_oak_leaves") == 0 ||
            strcmp(name, "azalea_leaves") == 0 || strcmp(name, "flowering_azalea_leaves") == 0) {
        return 1;   /* no colour provider: the texture is drawn as it is */
    } else if (strstr(name, "leaves") != NULL || strcmp(name, "vine") == 0) {
        unpack_rgb(m->foliage, out);
    } else if (strcmp(name, "water") == 0 || strcmp(name, "water_cauldron") == 0 ||
            strcmp(name, "bubble_column") == 0) {
        unpack_rgb(0x3f76e4U, out);
    } else if (strcmp(name, "lily_pad") == 0) {
        unpack_rgb(0x208030U, out);
    } else if (strstr(name, "stem") != NULL && strstr(name, "stripped") == NULL &&
            strncmp(name, "potted", 6) != 0) {
        unpack_rgb(0x58a830U, out);
    } else if (strcmp(name, "redstone_wire") == 0) {
        const char *pw = hb_prop(m->blocks, state, "power");
        float p = pw != NULL ? (float)atoi(pw) / 15.0f : 0.0f;

        out[0] = p * 0.6f + 0.4f;
        out[1] = fmaxf(0.0f, p * p * 0.7f - 0.5f);
        out[2] = fmaxf(0.0f, p * p * 0.6f - 0.7f);
    } else if (strstr(name, "bamboo") != NULL) {
        return 1;
    } else if (strcmp(name, "stonecutter") == 0 || strcmp(name, "lava_cauldron") == 0 ||
            strcmp(name, "powder_snow_cauldron") == 0) {
        return 1;   /* the model has a tint index, the game has no colour for it */
    } else {
        return 0;
    }
    return 1;
}

/* ---- section meshing ---- */

#define CN 18
#define CI(x, y, z) ((((y) * CN) + (z)) * CN + (x))

typedef struct {
    int32_t st[CN * CN * CN];   /* state ids go past 32767 in 26.3: not 16 bits */
    uint8_t sky[CN * CN * CN];
    uint8_t blk[CN * CN * CN];
    uint32_t light_hash;   /* of every sky and block light value of the cells above */
} Cache;

static void vbuf_push(HVertexBuf *b, const HVertex *quad4)
{
    if (b->count + 4U > b->cap) {
        size_t cap = b->cap == 0U ? 4096U : b->cap * 2U;
        HVertex *grown = realloc(b->v, cap * sizeof(HVertex));

        if (grown == NULL) return;
        b->v = grown;
        b->cap = cap;
    }
    memcpy(b->v + b->count, quad4, 4U * sizeof(HVertex));
    b->count += 4U;
}

static void hm_buf_free(HVertexBuf *buf)
{
    free(buf->v);
    memset(buf, 0, sizeof(*buf));
}

static void hm_mesh_clear(HMesh *mesh)
{
    int i;

    for (i = 0; i < HM_LAYERS; i++) mesh->layer[i].count = 0;
}

static void hm_mesh_free(HMesh *mesh)
{
    int i;

    for (i = 0; i < HM_LAYERS; i++) hm_buf_free(&mesh->layer[i]);
}

static size_t hm_mesh_quads(const HMesh *mesh)
{
    return (mesh->layer[0].count + mesh->layer[1].count + mesh->layer[2].count) / 4U;
}

static uint8_t to_byte(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 255.0f) return 255;
    return (uint8_t)(v + 0.5f);
}

static void hv_set(const HVertexBuf *b, HVertex *v, double x, double y, double z, float u,
    float tv, float r, float g, float bl, int a, float sky, float blk)
{
    v->x = hv_pack_pos(x, b->origin[0]);
    v->y = hv_pack_pos(y, b->origin[1]);
    v->z = hv_pack_pos(z, b->origin[2]);
    v->u = hv_pack_uv(u);
    v->v = hv_pack_uv(tv);
    v->r = to_byte(r);
    v->g = to_byte(g);
    v->b = to_byte(bl);
    v->a = (uint8_t)a;
    v->sky = to_byte(sky);
    v->blk = to_byte(blk);
}


static int cell_opaque(HMesher *m, const Cache *c, int idx)
{
    int st = c->st[idx];
    BakedState *bs;

    if (st < 0) return 0;   /* not loaded: open air, as the client treats it */
    bs = state_get(m, st);
    return bs != NULL && bs->occ == 63;
}

/* Smooth light and ambient occlusion of one corner of a block face. */
static void corner_light(HMesher *m, const Cache *c, int cx, int cy, int cz, int dir,
    const float p[3], float *sky, float *blk, float *ao)
{
    int d[3], e1[3] = {0, 0, 0}, e2[3] = {0, 0, 0};
    int ax = AXIS_OF[dir], t1 = (ax + 1) % 3, t2 = (ax + 2) % 3;
    int fx, fy, fz, base, i;
    int idx[4], op[4];
    float ls = 0.0f, lb = 0.0f, la = 0.0f;
    int s1 = p[t1] > 0.5f ? 1 : -1, s2 = p[t2] > 0.5f ? 1 : -1;

    for (i = 0; i < 3; i++) d[i] = DV[dir][i];
    e1[t1] = s1;
    e2[t2] = s2;
    fx = cx + d[0]; fy = cy + d[1]; fz = cz + d[2];
    base = CI(fx, fy, fz);
    if (c->st[base] < 0 || cell_opaque(m, c, base)) base = CI(cx, cy, cz);
    idx[0] = CI(fx, fy, fz);
    idx[1] = CI(fx + e1[0], fy + e1[1], fz + e1[2]);
    idx[2] = CI(fx + e2[0], fy + e2[1], fz + e2[2]);
    idx[3] = CI(fx + e1[0] + e2[0], fy + e1[1] + e2[1], fz + e1[2] + e2[2]);
    for (i = 0; i < 4; i++) op[i] = cell_opaque(m, c, idx[i]);
    if (op[1] && op[2]) { idx[3] = idx[1]; op[3] = op[1]; }
    for (i = 0; i < 4; i++) {
        /* an opaque or not loaded cell has no light of its own: borrow the face's */
        int use = (op[i] || c->st[idx[i]] < 0) ? base : idx[i];

        ls += (float)c->sky[use];
        lb += (float)c->blk[use];
        la += op[i] ? 0.2f : 1.0f;
    }
    *sky = ls / 4.0f;
    *blk = lb / 4.0f;
    *ao = la / 4.0f;
}

/* The random choice among the weighted variants of a blockstate, as the game does it:
 * the generator is java.util.Random (LegacyRandomSource) seeded with
 * Mth.getSeed(x, y, z) of the block position, and each group of variants with more than
 * one choice draws nextInt(total weight) in turn. */
typedef struct { uint64_t seed; } JRand;

static int64_t mth_get_seed(int x, int y, int z)
{
    int64_t l = (int64_t)(int32_t)((uint32_t)x * 3129871U) ^ ((int64_t)z * 116129781LL) ^ (int64_t)y;

    l = (int64_t)((uint64_t)l * (uint64_t)l * 42317861ULL + (uint64_t)l * 11ULL);
    return l >> 16;
}

static void jr_seed(JRand *r, int64_t seed)
{
    r->seed = ((uint64_t)seed ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1U);
}

static int32_t jr_next(JRand *r, int bits)
{
    r->seed = (r->seed * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1U);
    return (int32_t)(int64_t)(r->seed >> (48 - bits));
}

static int jr_next_int(JRand *r, int bound)
{
    int32_t bits = jr_next(r, 31), val;

    if ((bound & (bound - 1)) == 0) return (int)(((int64_t)bound * (int64_t)bits) >> 31);
    for (;;) {
        val = bits % bound;
        if ((int32_t)((uint32_t)bits - (uint32_t)val + (uint32_t)(bound - 1)) >= 0) return val;
        bits = jr_next(r, 31);
    }
}

/* Two quads on the same four corners (the two sides of a plant plane: the cross model has a north and
 * a south face at the same place). Vanilla draws both with a LEQUAL depth test, so the later one wins
 * everywhere; Metal draws both too, and their depths differ by rounding (the vertex order differs), so the
 * two textures, one of them mirrored, fight pixel by pixel. Only the later quad is emitted. */
static int quad_covered_by_later(const Quad *alt_q, int nq, int i)
{
    const Quad *a = &alt_q[i];
    int j, k, m;

    if (a->cull >= 0) return 0;
    for (j = i + 1; j < nq; j++) {
        const Quad *b = &alt_q[j];
        int match = 0;

        if (b->cull >= 0 || b->layer != a->layer) continue;
        for (k = 0; k < 4; k++) {
            for (m = 0; m < 4; m++) {
                if (fabsf(a->p[k][0] - b->p[m][0]) < 1e-4f && fabsf(a->p[k][1] - b->p[m][1]) < 1e-4f &&
                        fabsf(a->p[k][2] - b->p[m][2]) < 1e-4f) { match++; break; }
            }
        }
        if (match == 4) return 1;
    }
    return 0;
}

static void emit_state(HMesher *m, HMesh *out, const Cache *c, BakedState *bs, int st,
    int lx, int ly, int lz, int wx, int wy, int wz)
{
    const char *full = hb_name(m->blocks, st);
    const char *name = full != NULL ? strip_ns(full) : "";
    int cx = lx + 1, cy = ly + 1, cz = lz + 1, g;
    JRand rnd;

    jr_seed(&rnd, mth_get_seed(wx, wy, wz));
    for (g = 0; g < bs->ng; g++) {
        const Group *grp = &bs->g[g];
        uint32_t pick = grp->nalt > 1 && grp->total > 0 ? (uint32_t)jr_next_int(&rnd, grp->total) : 0U;
        const Alt *alt = &grp->alt[0];
        int a, i;

        for (a = 0; a < grp->nalt; a++) {
            if (pick < (uint32_t)grp->alt[a].weight) { alt = &grp->alt[a]; break; }
            pick -= (uint32_t)grp->alt[a].weight;
        }
        for (i = 0; i < alt->nq; i++) {
            const Quad *q = &alt->q[i];
            HVertex vt[4];
            float tint[3];
            int k;

            if (quad_covered_by_later(alt->q, alt->nq, i)) continue;
            if (q->cull >= 0) {
                int ni = CI(cx + DV[q->cull][0], cy + DV[q->cull][1], cz + DV[q->cull][2]);
                int nst = c->st[ni];

                /* a neighbour that is not loaded is air: the face shows (the section is
                 * meshed again when that chunk arrives) */
                if (nst >= 0) {
                    BakedState *nb = state_get(m, nst);

                    if (nb != NULL && (nb->occ & (1 << OPP[q->cull])) != 0) continue;
                    if (q->layer == HM_TRANSLUCENT && nst == st) continue;
                }
            }
            tint_rgb(m, name, q->tint, st, tint);
            for (k = 0; k < 4; k++) {
                float sky, blk, ao = 1.0f;
                float shade = DIR_SHADE[q->dir];

                if (q->cull >= 0) {
                    corner_light(m, c, cx, cy, cz, q->cull, q->p[k], &sky, &blk, &ao);
                } else {
                    sky = (float)c->sky[CI(cx, cy, cz)];
                    blk = (float)c->blk[CI(cx, cy, cz)];
                }
                hv_set(&out->layer[q->layer], &vt[k], (double)wx + (double)q->p[k][0],
                    (double)wy + (double)q->p[k][1], (double)wz + (double)q->p[k][2],
                    q->uv[k][0], q->uv[k][1], tint[0] * shade * ao * 255.0f,
                    tint[1] * shade * ao * 255.0f, tint[2] * shade * ao * 255.0f, 255,
                    sky * 17.0f, blk * 17.0f);
            }
            vbuf_push(&out->layer[q->layer], vt);
        }
    }
}

/* FluidRenderer.getHeight for the cell (x, y, z) of the cache: the fluid's own height (1 under the same
 * fluid), 0 for a non solid block and -1 for a solid one. */
static float fl_height(HMesher *m, const Cache *c, int fluid, int x, int y, int z)
{
    int st = c->st[CI(x, y, z)];
    BakedState *bs = st > 0 ? state_get(m, st) : NULL;

    if (bs == NULL) return 0.0f;
    if (bs->fluid == fluid) {
        int ast = c->st[CI(x, y + 1, z)];
        BakedState *ab = ast > 0 ? state_get(m, ast) : NULL;

        return ab != NULL && ab->fluid == fluid ? 1.0f : bs->fh;
    }
    return bs->occ == 0x3F ? -1.0f : 0.0f;
}

static void fl_weight(float w[2], float h)
{
    if (h >= 0.8f) { w[0] += h * 10.0f; w[1] += 10.0f; }
    else if (h >= 0.0f) { w[0] += h; w[1] += 1.0f; }
}

/* FluidRenderer.calculateAverageHeight */
static float fl_corner(HMesher *m, const Cache *c, int fluid, float self, float h2, float h1, int x, int y, int z)
{
    float w[2] = {0.0f, 0.0f};

    if (h1 >= 1.0f || h2 >= 1.0f) return 1.0f;
    if (h1 > 0.0f || h2 > 0.0f) {
        float hc = fl_height(m, c, fluid, x, y, z);

        if (hc >= 1.0f) return 1.0f;
        fl_weight(w, hc);
    }
    fl_weight(w, self);
    fl_weight(w, h1);
    fl_weight(w, h2);
    return w[1] > 0.0f ? w[0] / w[1] : 0.0f;
}

/* FlowingFluid.getFlow (x and z of the vector): the heights of the four neighbours push the flow. */
static void fl_flow(HMesher *m, const Cache *c, int fluid, float own, int cx, int cy, int cz, float *fx, float *fz)
{
    static const int dx[4] = {0, 0, -1, 1}, dz[4] = {-1, 1, 0, 0};
    int i;

    *fx = 0.0f; *fz = 0.0f;
    for (i = 0; i < 4; i++) {
        int nx = cx + dx[i], nz = cz + dz[i];
        int st = c->st[CI(nx, cy, nz)];
        BakedState *nb = st > 0 ? state_get(m, st) : NULL;
        float nh, dist = 0.0f;
        int nsame = nb != NULL && nb->fluid == fluid;
        int nempty = nb == NULL || nb->fluid == 0;

        if (!nsame && !nempty) continue;
        nh = nsame ? nb->fh : 0.0f;
        if (nh == 0.0f) {
            if (nb == NULL || nb->occ != 0x3F) {      /* !blocksMotion */
                int bst = c->st[CI(nx, cy - 1, nz)];
                BakedState *bb = bst > 0 ? state_get(m, bst) : NULL;

                if (bb != NULL && bb->fluid == fluid && bb->fh > 0.0f) dist = own - (bb->fh - 0.8888889f);
            }
        } else {
            dist = own - nh;
        }
        if (dist != 0.0f) { *fx += (float)dx[i] * dist; *fz += (float)dz[i] * dist; }
    }
}

static void fl_face(HMesher *m, HMesh *out, int layer, int dir, const float p[4][3], const float uv[4][2],
    const Sprite *sp, const float rgb[3], float sky, float blk, int wx, int wy, int wz)
{
    HVertex vt[4];
    float shade = DIR_SHADE[dir];
    int i;

    (void)m;
    for (i = 0; i < 4; i++) {
        hv_set(&out->layer[layer], &vt[i], (double)wx + (double)p[i][0], (double)wy + (double)p[i][1],
            (double)wz + (double)p[i][2], sp->u0 + uv[i][0] * (sp->u1 - sp->u0),
            sp->v0 + uv[i][1] * (sp->v1 - sp->v0), rgb[0] * shade * 255.0f, rgb[1] * shade * 255.0f,
            rgb[2] * shade * 255.0f, 255, sky * 17.0f, blk * 17.0f);
    }
    vbuf_push(&out->layer[layer], vt);
}

/* FluidRenderer.tesselate: heights per corner, the flow rotated top, the sides cut by the corner heights. */
static void emit_fluid(HMesher *m, HMesh *out, const Cache *c, int st, int fluid, int lx,
    int ly, int lz, int wx, int wy, int wz)
{
    int cx = lx + 1, cy = ly + 1, cz = lz + 1, d;
    BakedState *self = state_get(m, st);
    const Sprite *still = get_sprite(m, fluid == 1 ? "block/water_still" : "block/lava_still");
    const Sprite *flow = get_sprite(m, fluid == 1 ? "block/water_flow" : "block/lava_flow");
    float rgb[3] = {1.0f, 1.0f, 1.0f};
    int layer = fluid == 1 ? HM_TRANSLUCENT : HM_SOLID;
    float sky = (float)c->sky[CI(cx, cy, cz)], blk = (float)c->blk[CI(cx, cy, cz)];
    float asky = (float)c->sky[CI(cx, cy + 1, cz)], ablk = (float)c->blk[CI(cx, cy + 1, cz)];
    BakedState *nbs[6];
    int ok[6], render[6];
    float hs, hn, hsu, he, hw, hNE, hNW, hSE, hSW;
    float bottom;

    if (self == NULL || still == NULL || flow == NULL) return;
    if (sky < asky) sky = asky;
    if (blk < ablk) blk = ablk;
    if (fluid == 1) unpack_rgb(0x3f76e4U, rgb);
    else { sky = 15.0f; blk = 15.0f; }
    for (d = 0; d < 6; d++) {
        int nst = c->st[CI(cx + DV[d][0], cy + DV[d][1], cz + DV[d][2])];

        nbs[d] = nst > 0 ? state_get(m, nst) : NULL;
        ok[d] = nst >= 0 && (nst == 0 || nbs[d] != NULL);
        render[d] = ok[d] && !(nbs[d] != NULL && nbs[d]->fluid == fluid);
    }
    hs = fl_height(m, c, fluid, cx, cy, cz);
    if (hs >= 1.0f) {
        hNE = hNW = hSE = hSW = 1.0f;
    } else {
        hn = fl_height(m, c, fluid, cx, cy, cz - 1);
        hsu = fl_height(m, c, fluid, cx, cy, cz + 1);
        he = fl_height(m, c, fluid, cx + 1, cy, cz);
        hw = fl_height(m, c, fluid, cx - 1, cy, cz);
        hNE = fl_corner(m, c, fluid, hs, hn, he, cx + 1, cy, cz - 1);
        hNW = fl_corner(m, c, fluid, hs, hn, hw, cx - 1, cy, cz - 1);
        hSE = fl_corner(m, c, fluid, hs, hsu, he, cx + 1, cy, cz + 1);
        hSW = fl_corner(m, c, fluid, hs, hsu, hw, cx - 1, cy, cz + 1);
    }
    {
        int down_ok = render[D_DOWN] && !(nbs[D_DOWN] != NULL && (nbs[D_DOWN]->occ & (1 << D_UP)) != 0);
        float mn = hNW < hSW ? hNW : hSW;

        if (hSE < mn) mn = hSE;
        if (hNE < mn) mn = hNE;
        bottom = down_ok ? 0.001f : 0.0f;
        if (render[D_UP] && !(nbs[D_UP] != NULL && (nbs[D_UP]->occ & (1 << D_DOWN)) != 0 && mn >= 1.0f)) {
            float fx, fz, uv[4][2], p[4][3];

            hNW -= 0.001f; hSW -= 0.001f; hSE -= 0.001f; hNE -= 0.001f;
            fl_flow(m, c, fluid, self->fh, cx, cy, cz, &fx, &fz);
            if (fx == 0.0f && fz == 0.0f) {
                uv[0][0] = 0.0f; uv[0][1] = 0.0f; uv[1][0] = 0.0f; uv[1][1] = 1.0f;
                uv[2][0] = 1.0f; uv[2][1] = 1.0f; uv[3][0] = 1.0f; uv[3][1] = 0.0f;
            } else {
                float ang = atan2f(fz, fx) - 1.5707964f, s = sinf(ang) * 0.25f, cc = cosf(ang) * 0.25f;

                uv[0][0] = 0.5f + (-cc - s); uv[0][1] = 0.5f + (-cc + s);
                uv[1][0] = 0.5f + (-cc + s); uv[1][1] = 0.5f + (cc + s);
                uv[2][0] = 0.5f + (cc + s); uv[2][1] = 0.5f + (cc - s);
                uv[3][0] = 0.5f + (cc - s); uv[3][1] = 0.5f + (-cc - s);
            }
            p[0][0] = 0.0f; p[0][1] = hNW; p[0][2] = 0.0f;
            p[1][0] = 0.0f; p[1][1] = hSW; p[1][2] = 1.0f;
            p[2][0] = 1.0f; p[2][1] = hSE; p[2][2] = 1.0f;
            p[3][0] = 1.0f; p[3][1] = hNE; p[3][2] = 0.0f;
            fl_face(m, out, layer, D_UP, p, uv, (fx == 0.0f && fz == 0.0f) ? still : flow, rgb, sky, blk, wx, wy, wz);
        }
        if (down_ok) {
            static const float uvd[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            float p[4][3] = {{0, bottom, 0}, {1, bottom, 0}, {1, bottom, 1}, {0, bottom, 1}};
            float dsky = (float)c->sky[CI(cx, cy - 1, cz)], dblk = (float)c->blk[CI(cx, cy - 1, cz)];

            if (dsky < asky) dsky = asky;
            if (dblk < ablk) dblk = ablk;
            if (fluid == 2) { dsky = 15.0f; dblk = 15.0f; }
            fl_face(m, out, layer, D_DOWN, p, uvd, still, rgb, dsky, dblk, wx, wy, wz);
        }
    }
    for (d = D_NORTH; d <= D_EAST; d++) {
        float hh0, hh1, x0, z0, x1, z1;
        float p[4][3], uv[4][2];

        if (!render[d]) continue;
        switch (d) {
        case D_NORTH: hh0 = hNW; hh1 = hNE; x0 = 0.0f; x1 = 1.0f; z0 = 0.001f; z1 = 0.001f; break;
        case D_SOUTH: hh0 = hSE; hh1 = hSW; x0 = 1.0f; x1 = 0.0f; z0 = 0.999f; z1 = 0.999f; break;
        case D_WEST: hh0 = hSW; hh1 = hNW; x0 = 0.001f; x1 = 0.001f; z0 = 1.0f; z1 = 0.0f; break;
        default: hh0 = hNE; hh1 = hSE; x0 = 0.999f; x1 = 0.999f; z0 = 0.0f; z1 = 1.0f; break;
        }
        if (nbs[d] != NULL && (nbs[d]->occ & (1 << OPP[d])) != 0) continue;
        p[0][0] = x0; p[0][1] = hh0; p[0][2] = z0;
        p[1][0] = x1; p[1][1] = hh1; p[1][2] = z1;
        p[2][0] = x1; p[2][1] = bottom; p[2][2] = z1;
        p[3][0] = x0; p[3][1] = bottom; p[3][2] = z0;
        uv[0][0] = 0.0f; uv[0][1] = (1.0f - hh0) * 0.5f;
        uv[1][0] = 0.5f; uv[1][1] = (1.0f - hh1) * 0.5f;
        uv[2][0] = 0.5f; uv[2][1] = 0.5f;
        uv[3][0] = 0.0f; uv[3][1] = 0.5f;
        fl_face(m, out, layer, d, p, uv, flow, rgb, sky, blk, wx, wy, wz);
    }
}

/* Light of one cell as the mesher reads it: the client light engine's value, or
 * full sky light above the build limit and none elsewhere when it has none. */
static void hm_light_at(const McWorld *world, int x, int y, int z, int32_t *sky, int32_t *blk)
{
    *sky = 0;
    *blk = 0;
    if (!mc_world_light(world, x, y, z, sky, blk)) {
        *sky = y >= WORLD_MAX_Y ? 15 : 0;
        *blk = 0;
    }
}

static uint32_t hm_light_hash_step(uint32_t h, int32_t sky, int32_t blk)
{
    return (h ^ (uint32_t)(sky | (blk << 4))) * 16777619U;
}

/* Hash of the light a snapshot of the section would hold (its 18x18x18 cells,
 * the one cell border included, so light that changes next to the section
 * counts). The client light engine runs after the packets that feed it and
 * tells nothing, so the renderer compares this hash with the one of the mesh
 * it drew and meshes the section again when they differ. */
static uint32_t hm_section_light_hash(const McWorld *world, int sx, int sy, int sz)
{
    uint32_t h = 2166136261U;
    int x, y, z;

    for (y = 0; y < CN; y++) {
        for (z = 0; z < CN; z++) {
            for (x = 0; x < CN; x++) {
                int32_t sky, blk;

                hm_light_at(world, sx * 16 + x - 1, sy * 16 + y - 1, sz * 16 + z - 1, &sky, &blk);
                h = hm_light_hash_step(h, sky, blk);
            }
        }
    }
    return h;
}

/* The part that reads the world: must run on the thread that owns it. NULL
 * when the section column is not loaded, or (with *empty set) when the section
 * holds only air and meshes to nothing. */
static Cache *hm_snapshot(const McWorld *world, int sx, int sy, int sz, int *empty)
{
    Cache *c = malloc(sizeof(*c));
    int x, y, z, solid = 0;
    int x0 = sx * 16, y0 = sy * 16, z0 = sz * 16;

    *empty = 0;
    if (c == NULL) return NULL;
    if (mc_world_get_block(world, x0, y0, z0) < 0) { free(c); return NULL; }
    for (y = 0; y < CN; y++) {
        for (z = 0; z < CN; z++) {
            for (x = 0; x < CN; x++) {
                int wy = y0 + y - 1;
                int32_t st = mc_world_get_block(world, x0 + x - 1, wy, z0 + z - 1);

                if (st < 0 && (wy < WORLD_MIN_Y || wy >= WORLD_MAX_Y)) st = 0;
                c->st[CI(x, y, z)] = st;
                if (st != 0 && x >= 1 && x <= 16 && y >= 1 && y <= 16 && z >= 1 && z <= 16) solid = 1;
            }
        }
    }
    if (!solid) { free(c); *empty = 1; return NULL; }
    c->light_hash = 2166136261U;
    for (y = 0; y < CN; y++) {
        for (z = 0; z < CN; z++) {
            for (x = 0; x < CN; x++) {
                int idx = CI(x, y, z);
                int32_t sky, blk;

                hm_light_at(world, x0 + x - 1, y0 + y - 1, z0 + z - 1, &sky, &blk);
                c->sky[idx] = (uint8_t)sky;
                c->blk[idx] = (uint8_t)blk;
                c->light_hash = hm_light_hash_step(c->light_hash, sky, blk);
            }
        }
    }
    return c;
}

/* The part that builds quads from a snapshot: may run on a worker thread
 * (one at a time: the model, sprite and state caches are guarded by the
 * mesher lock, which the main thread also takes to copy the atlas). */
static void hm_mesh_cache(HMesher *m, const Cache *c, int sx, int sy, int sz, HMesh *out)
{
    int x, y, z, i;
    int x0 = sx * 16, y0 = sy * 16, z0 = sz * 16;

    pthread_mutex_lock(&m->lock);
    hm_mesh_clear(out);
    for (i = 0; i < HM_LAYERS; i++) {
        out->layer[i].origin[0] = x0;
        out->layer[i].origin[1] = y0;
        out->layer[i].origin[2] = z0;
    }
    for (y = 0; y < 16; y++) {
        for (z = 0; z < 16; z++) {
            for (x = 0; x < 16; x++) {
                int st = c->st[CI(x + 1, y + 1, z + 1)];
                BakedState *bs;

                if (st <= 0) continue;
                bs = state_get(m, st);
                if (bs == NULL) continue;
                if (bs->fluid != 0) {
                    emit_fluid(m, out, c, st, bs->fluid, x, y, z, x0 + x, y0 + y, z0 + z);
                }
                if (!bs->empty) emit_state(m, out, c, bs, st, x, y, z, x0 + x, y0 + y, z0 + z);
            }
        }
    }
    pthread_mutex_unlock(&m->lock);
}

static int hm_mesh_section(HMesher *m, const McWorld *world, int sx, int sy, int sz,
    HMesh *out)
{
    int empty = 0;
    Cache *c = hm_snapshot(world, sx, sy, sz, &empty);

    if (c == NULL) {
        if (empty) hm_mesh_clear(out);
        return empty;
    }
    hm_mesh_cache(m, c, sx, sy, sz, out);
    free(c);
    return 1;
}

/* ---- mesher lifetime and helpers ---- */

static HMesher *hm_create(const char *assets_root, const HBlocks *blocks)
{
    HMesher *m = calloc(1, sizeof(*m));
    size_t ns;
    int i;

    if (m == NULL) return NULL;
    pthread_mutex_init(&m->lock, NULL);
    m->root = str_dup(assets_root);
    m->blocks = blocks;
    ns = (size_t)hb_state_count(blocks);
    m->atlas = calloc((size_t)ATLAS_SIZE * ATLAS_SIZE, 4);
    m->states = calloc(ns + 1U, sizeof(BakedState *));
    m->bs_json = calloc((size_t)hb_state_count(blocks) + 1U, sizeof(HJson *));
    m->bs_loaded = calloc((size_t)hb_state_count(blocks) + 1U, 1);
    if (m->root == NULL || m->atlas == NULL || m->states == NULL || m->bs_json == NULL ||
            m->bs_loaded == NULL) {
        free(m->root); free(m->atlas); free(m->states); free(m->bs_json);
        free(m->bs_loaded); free(m);
        return NULL;
    }
    {
        uint8_t white[16 * 16 * 4];

        memset(white, 255, sizeof(white));
        if (sprite_add(m, "white", white, 16, 16) == NULL) { free(m); return NULL; }
    }
    m->grass = colormap_pixel(m, "textures/colormap/grass.png", 51, 173, 0x91bd59U);
    m->foliage = colormap_pixel(m, "textures/colormap/foliage.png", 51, 173, 0x77ab2fU);
    m->dry_foliage = colormap_pixel(m, "textures/colormap/dry_foliage.png", 51, 173, 0xae7c4eU);
    (void)i;
    return m;
}

static void hm_destroy(HMesher *m)
{
    int i, g, a;

    if (m == NULL) return;
    for (i = 0; i < m->nmodels; i++) model_free(m->models[i]);
    free(m->models);
    for (i = 0; i < m->nsprites; i++) free(m->sprites[i].name);
    free(m->sprites);
    for (i = 0; i < m->nanims; i++) hanim_free(&m->anims[i]);
    free(m->anims);
    for (i = 0; i < hb_state_count(m->blocks); i++) {
        BakedState *bs = m->states[i];

        if (bs == NULL) continue;
        for (g = 0; g < bs->ng; g++) {
            for (a = 0; a < bs->g[g].nalt; a++) free(bs->g[g].alt[a].q);
            free(bs->g[g].alt);
        }
        free(bs->g);
        free(bs->first_model);
        free(bs);
        hjson_free(m->bs_json[i]);
    }
    free(m->states);
    free(m->bs_json);
    free(m->bs_loaded);
    free(m->atlas);
    free(m->root);
    pthread_mutex_destroy(&m->lock);
    free(m);
}

static const uint8_t *hm_atlas(const HMesher *m, int *width, int *height, unsigned *version)
{
    *width = ATLAS_SIZE;
    *height = ATLAS_SIZE;
    if (version != NULL) *version = m->version;
    return m->atlas;
}

static void hm_white_uv(const HMesher *m, float *u, float *v)
{
    *u = (m->sprites[0].u0 + m->sprites[0].u1) * 0.5f;
    *v = (m->sprites[0].v0 + m->sprites[0].v1) * 0.5f;
}

static int hm_sprite(HMesher *m, const char *name, float *u0, float *v0, float *u1,
    float *v1, int *layer)
{
    Sprite *s = get_sprite(m, name);

    if (s == NULL) return 0;
    *u0 = s->u0; *v0 = s->v0; *u1 = s->u1; *v1 = s->v1;
    if (layer != NULL) *layer = s->layer;
    return 1;
}

static int hm_state_quads(HMesher *m, int state)
{
    BakedState *bs = state_get(m, state);
    int n = 0, g;

    if (bs == NULL) return 0;
    for (g = 0; g < bs->ng; g++) n += bs->g[g].alt[0].nq;
    return n;
}

static int hm_state_occlusion(HMesher *m, int state)
{
    BakedState *bs = state_get(m, state);

    return bs != NULL ? bs->occ : 0;
}

/* ---- block state audit ----
 * For a block state: does it resolve to a model, how many quads does the mesher
 * emit for it alone in a cell of air, did a texture fall back to the missing
 * texture, was it skipped by a rule on purpose (air, the invisible technical
 * blocks) or replaced by a stand-in (block entities). Works on the real meshing
 * path (hm_mesh_cache on a snapshot with the state in the middle), no GPU. */

enum {
    HA_NOMODEL = 1 << 0,     /* no blockstate file or variant, or a model file that is missing */
    HA_MISSTEX = 1 << 1,     /* a texture that is not in the assets: the checkerboard is drawn */
    HA_UNRESOLVED = 1 << 2,  /* a #variable with no value: the checkerboard is drawn */
    HA_NOQUADS = 1 << 3,     /* resolved, not on purpose, and still nothing to draw */
    HA_BADPARENT = 1 << 4,   /* a model parent that cannot be found */
    HA_BUILTIN = 1 << 5,     /* a builtin/ model without elements (nothing to draw) */
    HA_STANDIN = 1 << 6,     /* block entity in vanilla: a stand-in cuboid here */
    HA_HIDDEN = 1 << 7,      /* vanilla draws nothing: air, barrier, light, ... */
    HA_FLUID = 1 << 8,       /* water or lava, or a waterlogged block */
    HA_ANIMATED = 1 << 9,    /* uses an animated texture (the atlas holds the first frame, the client plays it) */
    HA_EMPTYMODEL = 1 << 10, /* its models are only a particle texture: vanilla draws nothing */
    HA_EMPTYMP = 1 << 11,    /* multipart blockstate where no part applies: vanilla draws nothing */
    HA_NOTINT = 1 << 12,     /* a tint index with no colour rule: a grey texture would show grey */
    HA_PROBLEM_MASK = HA_NOMODEL | HA_MISSTEX | HA_UNRESOLVED | HA_NOQUADS | HA_BADPARENT |
        HA_NOTINT
};

typedef struct {
    int state;
    int block;
    unsigned flags;
    int quads;
    long count;          /* cells of this state in the world that was scanned (0 for the table) */
    char bad_tex[80];
} HAuditRow;

static void hm_audit_state(HMesher *m, int state, Cache *c, HMesh *mesh, HAuditRow *row)
{
    BakedState *bs;
    int i;

    memset(row, 0, sizeof(*row));
    row->state = state;
    row->block = hb_block_of(m->blocks, state);
    pthread_mutex_lock(&m->lock);
    bs = state_get(m, state);
    pthread_mutex_unlock(&m->lock);
    if (bs == NULL) { row->flags = HA_NOMODEL; return; }
    for (i = 0; i < CN * CN * CN; i++) {
        c->st[i] = 0;
        c->sky[i] = 15;
        c->blk[i] = 0;
    }
    c->st[CI(9, 9, 9)] = state;
    hm_mesh_cache(m, c, 0, 0, 0, mesh);
    row->quads = (int)hm_mesh_quads(mesh);
    if (bs->hidden) row->flags |= HA_HIDDEN;
    if (bs->fluid != 0) row->flags |= HA_FLUID;
    if (bs->standin) row->flags |= HA_STANDIN;
    if (bs->no_model) row->flags |= HA_NOMODEL;
    if (bs->missing_tex) row->flags |= HA_MISSTEX;
    if (bs->unresolved) row->flags |= HA_UNRESOLVED;
    if (bs->bad_parent) row->flags |= HA_BADPARENT;
    if (bs->builtin) row->flags |= HA_BUILTIN;
    if (bs->animated) row->flags |= HA_ANIMATED;
    if (bs->empty_model) row->flags |= HA_EMPTYMODEL;
    if (bs->empty_mp) row->flags |= HA_EMPTYMP;
    {
        const char *full = hb_name(m->blocks, state);
        const char *nm = full != NULL ? strip_ns(full) : "";
        int g, a, q;

        for (g = 0; g < bs->ng; g++) {
            const Alt *alt = &bs->g[g].alt[0];

            for (q = 0; q < alt->nq; q++) {
                float rgb[3];

                a = alt->q[q].tint;
                if (a >= 0 && !tint_rgb(m, nm, a, state, rgb)) row->flags |= HA_NOTINT;
            }
        }
    }
    if (row->quads == 0 && !(row->flags & (HA_HIDDEN | HA_EMPTYMODEL | HA_EMPTYMP))) {
        row->flags |= HA_NOQUADS;
    }
    snprintf(row->bad_tex, sizeof(row->bad_tex), "%s", bs->bad_tex);
}

/* Audits the states in list[0..n); NULL means every state of the table. */
static HAuditRow *hm_audit(HMesher *m, const int *list, int n)
{
    HAuditRow *rows;
    Cache *c = malloc(sizeof(*c));
    HMesh mesh;
    int i;

    if (list == NULL) n = hb_state_count(m->blocks);
    rows = calloc((size_t)(n > 0 ? n : 1), sizeof(*rows));
    memset(&mesh, 0, sizeof(mesh));
    if (rows == NULL || c == NULL) { free(rows); free(c); return NULL; }
    for (i = 0; i < n; i++) hm_audit_state(m, list != NULL ? list[i] : i, c, &mesh, &rows[i]);
    hm_mesh_free(&mesh);
    free(c);
    return rows;
}

/* The distinct states in the loaded chunks around chunk (cx, cz), with how many
 * cells hold each. Returns the number of distinct states; *list and *counts are
 * allocated (free them). Columns that are not loaded are skipped. */
static int hm_world_states(const McWorld *world, int cx, int cz, int radius, int nstates,
    int **list, long **counts)
{
    long *tally = calloc((size_t)nstates + 1U, sizeof(long));
    int x, y, z, i, n = 0, chunks = 0;

    *list = NULL;
    *counts = NULL;
    if (tally == NULL) return -1;
    for (z = cz - radius; z <= cz + radius; z++) {
        for (x = cx - radius; x <= cx + radius; x++) {
            int bx, bz;

            if (mc_world_get_block(world, x * 16, 0, z * 16) < 0) continue;
            chunks++;
            for (y = WORLD_MIN_Y; y < WORLD_MAX_Y; y++) {
                for (bz = 0; bz < 16; bz++) {
                    for (bx = 0; bx < 16; bx++) {
                        int32_t st = mc_world_get_block(world, x * 16 + bx, y, z * 16 + bz);

                        if (st >= 0 && st < nstates) tally[st]++;
                    }
                }
            }
        }
    }
    for (i = 0; i < nstates; i++) if (tally[i] > 0) n++;
    *list = malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    *counts = malloc((size_t)(n > 0 ? n : 1) * sizeof(long));
    if (*list == NULL || *counts == NULL) { free(*list); free(*counts); free(tally); return -1; }
    n = 0;
    for (i = 0; i < nstates; i++) {
        if (tally[i] > 0) { (*list)[n] = i; (*counts)[n] = tally[i]; n++; }
    }
    free(tally);
    (void)chunks;
    return n;
}

static int hm_audit_problems(const HAuditRow *rows, int n)
{
    int i, bad = 0;

    for (i = 0; i < n; i++) if (rows[i].flags & HA_PROBLEM_MASK) bad++;
    return bad;
}

static void hm_state_props(const HBlocks *hb, int state, char *out, size_t cap)
{
    int i, n = hb_prop_count(hb, state);
    size_t len = 0;

    out[0] = '\0';
    for (i = 0; i < n && len + 2U < cap; i++) {
        const char *k, *v;

        if (!hb_prop_at(hb, state, i, &k, &v)) break;
        len += (size_t)snprintf(out + len, cap - len, "%s%s=%s", i > 0 ? "," : "", k, v);
        if (len >= cap) { len = cap - 1U; break; }
    }
}

typedef struct {
    int block;
    int states;
    unsigned flags;       /* union over the states */
    unsigned all;         /* intersection over the states */
    int qmin, qmax;
    long cells;           /* occurrences in the scanned world */
    int example;          /* first state with a problem (or the first state) */
    unsigned example_flags;
    char bad_tex[80];
    int severity;
} HAuditBlock;

static int audit_severity(unsigned f)
{
    if (f & HA_NOMODEL) return 0;
    if (f & HA_MISSTEX) return 1;
    if (f & HA_UNRESOLVED) return 2;
    if (f & HA_NOQUADS) return 3;
    if (f & HA_NOTINT) return 3;
    if (f & HA_BADPARENT) return 4;
    if (f & HA_STANDIN) return 5;
    if (f & (HA_HIDDEN | HA_EMPTYMODEL | HA_EMPTYMP)) return 6;
    if (f & HA_ANIMATED) return 7;
    return 8;
}

static int cmp_audit_block(const void *a, const void *b)
{
    const HAuditBlock *x = a, *y = b;

    if (x->severity != y->severity) return x->severity - y->severity;
    return x->block - y->block;
}

static void audit_flag_names(unsigned f, char *out, size_t cap)
{
    static const struct { unsigned bit; const char *name; } names[] = {
        {HA_NOMODEL, "NO-MODEL"}, {HA_MISSTEX, "MISSING-TEXTURE"}, {HA_UNRESOLVED, "UNRESOLVED-#VAR"},
        {HA_NOQUADS, "NO-QUADS"}, {HA_NOTINT, "NO-TINT-RULE"}, {HA_BADPARENT, "BAD-PARENT"}, {HA_BUILTIN, "builtin"},
        {HA_STANDIN, "stand-in"}, {HA_HIDDEN, "hidden"}, {HA_EMPTYMODEL, "empty-model"}, {HA_EMPTYMP, "multipart-none"}, {HA_FLUID, "fluid"},
        {HA_ANIMATED, "animated"}
    };
    size_t i, len = 0;

    out[0] = '\0';
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (f & names[i].bit) {
            len += (size_t)snprintf(out + len, cap - len, "%s%s", len > 0 ? " " : "", names[i].name);
            if (len >= cap) { out[cap - 1U] = '\0'; return; }
        }
    }
}

/* The report: a summary by class, then the blocks sorted by problem. Returns the
 * number of states with a real problem (NO-MODEL, MISSING-TEXTURE, ...). */
static int hm_audit_report(HMesher *m, const HAuditRow *rows, int n, FILE *out, int full)
{
    const HBlocks *hb = m->blocks;
    HAuditBlock *bl = calloc((size_t)(hb->nblocks + 1), sizeof(*bl));
    int nb = 0, i, k, problems = hm_audit_problems(rows, n);
    int cls[12] = {0};
    char props[200], names[160];

    if (bl == NULL) return -1;
    for (i = 0; i < n; i++) {
        const HAuditRow *r = &rows[i];
        HAuditBlock *b = NULL;
        int sev;

        for (k = 0; k < nb; k++) if (bl[k].block == r->block) { b = &bl[k]; break; }
        if (b == NULL) {
            b = &bl[nb++];
            b->block = r->block;
            b->all = ~0U;
            b->qmin = 1 << 30;
            b->qmax = -1;
            b->example = r->state;
            b->example_flags = r->flags;
        }
        b->states++;
        b->cells += r->count;
        b->flags |= r->flags;
        b->all &= r->flags;
        if (r->quads < b->qmin) b->qmin = r->quads;
        if (r->quads > b->qmax) b->qmax = r->quads;
        sev = audit_severity(r->flags);
        if (sev < audit_severity(b->example_flags)) {
            b->example = r->state;
            b->example_flags = r->flags;
        }
        if (b->bad_tex[0] == '\0') snprintf(b->bad_tex, sizeof(b->bad_tex), "%s", r->bad_tex);
        cls[sev]++;
    }
    for (k = 0; k < nb; k++) bl[k].severity = audit_severity(bl[k].example_flags);
    qsort(bl, (size_t)nb, sizeof(*bl), cmp_audit_block);
    fprintf(out, "HIGH block audit: %d states, %d blocks\n", n, nb);
    fprintf(out, "  NO-MODEL %d, MISSING-TEXTURE %d, UNRESOLVED %d, NO-QUADS %d, BAD-PARENT %d\n",
        cls[0], cls[1], cls[2], cls[3], cls[4]);
    fprintf(out, "  stand-in %d, nothing to draw on purpose %d, animated %d, ok %d\n",
        cls[5], cls[6], cls[7], cls[8]);
    fprintf(out, "  states with a problem: %d\n\n", problems);
    fprintf(out, "%-5s %-34s %6s %9s  %s\n", "class", "block", "states", "quads", "flags / example");
    for (k = 0; k < nb; k++) {
        const HAuditBlock *b = &bl[k];
        const char *nm = hb->blocks[b->block].name;

        if (b->severity >= 7 || (!full && b->severity >= 5)) continue;
        audit_flag_names(b->flags & ~(unsigned)HA_ANIMATED, names, sizeof(names));
        hm_state_props(hb, b->example, props, sizeof(props));
        fprintf(out, "%-5d %-34s %6d %4d-%-4d  %s  e.g. [%s]%s%s", b->severity, strip_ns(nm),
            b->states, b->qmin, b->qmax, names, props, b->bad_tex[0] != '\0' ? "  bad: " : "",
            b->bad_tex);
        if (b->cells > 0) fprintf(out, "  (%ld cells in the world)", b->cells);
        fprintf(out, "\n");
    }
    if (!full) {
        static const char *const title[2] = {"stand-ins (block entity in vanilla)",
            "nothing to draw on purpose (hidden, empty model, multipart without a part)"};
        int sev, col;

        for (sev = 5; sev <= 6; sev++) {
            col = 0;
            fprintf(out, "\n%s:", title[sev - 5]);
            for (k = 0; k < nb; k++) {
                const char *nm;

                if (bl[k].severity != sev) continue;
                nm = strip_ns(hb->blocks[bl[k].block].name);
                if (col == 0 || col + (int)strlen(nm) > 96) { fprintf(out, "\n  "); col = 2; }
                col += fprintf(out, "%s ", nm);
            }
            fprintf(out, "\n");
        }
    }
    if (full) {
        long total = 0;

        for (k = 0; k < nb; k++) total += bl[k].cells;
        if (total > 0) {
            fprintf(out, "\nblocks that draw normally (cells in the world):\n");
            for (k = 0; k < nb; k++) {
                if (bl[k].severity < 7) continue;
                fprintf(out, "  %-34s %9ld  %d state(s), %d-%d quads%s\n",
                    strip_ns(hb->blocks[bl[k].block].name), bl[k].cells, bl[k].states, bl[k].qmin,
                    bl[k].qmax, bl[k].severity == 7 ? ", animated texture" : "");
            }
        }
    }
    fprintf(out, "\nanimated textures (first frame in the atlas, cropped to the frame size):\n");
    for (i = 0; i < m->nsprites; i++) {
        if (m->sprites[i].animated) fprintf(out, "  %s (%dx%d)\n", m->sprites[i].name, m->sprites[i].w, m->sprites[i].h);
    }
    fprintf(out, "\nmissing textures replaced by the checkerboard:\n");
    for (i = 0; i < m->nsprites; i++) {
        if (m->sprites[i].missing) fprintf(out, "  %s\n", m->sprites[i].name);
    }
    free(bl);
    return problems;
}

static uint32_t hm_grass_color(const HMesher *m) { return m->grass; }
static uint32_t hm_foliage_color(const HMesher *m) { return m->foliage; }

/* Entity boxes. The renderer has no entity models: it draws the bounding box of
 * the entities a player would see and skips the ones vanilla draws nothing for.
 * The ids are BuiltInRegistries.ENTITY_TYPE of 26.3 (schema/derived/777-entity.json). */
enum {
    HM_ET_AREA_EFFECT_CLOUD = 3, HM_ET_BLOCK_DISPLAY = 15, HM_ET_EXPERIENCE_ORB = 50,
    HM_ET_INTERACTION = 70, HM_ET_ITEM = 72, HM_ET_ITEM_DISPLAY = 73,
    HM_ET_LIGHTNING_BOLT = 78, HM_ET_MARKER = 85, HM_ET_OMINOUS_ITEM_SPAWNER = 93,
    HM_ET_TEXT_DISPLAY = 135, HM_ET_PLAYER = 159
};

/* Whether an entity type gets a box: markers, interaction boxes, displays,
 * clouds, lightning and spawners have no body of their own. */
static int hm_entity_boxed(int type_id)
{
    switch (type_id) {
    case HM_ET_AREA_EFFECT_CLOUD: case HM_ET_BLOCK_DISPLAY: case HM_ET_INTERACTION:
    case HM_ET_ITEM_DISPLAY: case HM_ET_LIGHTNING_BOLT: case HM_ET_MARKER:
    case HM_ET_OMINOUS_ITEM_SPAWNER: case HM_ET_TEXT_DISPLAY:
        return 0;
    default:
        return 1;
    }
}

/* Box of an entity from its bounding box (min xyz, max xyz), except that an
 * experience orb (half a block) is a small cube. */
static void hm_entity_box(int type_id, const double bb[6], double out[6])
{
    int i;

    for (i = 0; i < 6; i++) out[i] = bb[i];
    if (type_id == HM_ET_EXPERIENCE_ORB) {
        double h = 0.125;

        for (i = 0; i < 3; i++) {
            double mid = (bb[i] + bb[i + 3]) * 0.5;

            out[i] = mid - h;
            out[i + 3] = mid + h;
        }
    }
}

static void hm_entity_color(int type_id, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint32_t h = (uint32_t)type_id * 2654435761U;

    if (type_id == HM_ET_ITEM) { *r = 232; *g = 196; *b = 84; return; }
    if (type_id == HM_ET_EXPERIENCE_ORB) { *r = 130; *g = 230; *b = 50; return; }
    if (type_id == HM_ET_PLAYER) { *r = 70; *g = 120; *b = 220; return; }
    *r = (uint8_t)(110U + ((h >> 16) & 95U));
    *g = (uint8_t)(90U + ((h >> 8) & 95U));
    *b = (uint8_t)(70U + (h & 95U));
}

/* sky and block light are 0..15 */
static void hm_emit_box(HMesher *m, HVertexBuf *buf, double x0, double y0, double z0,
    double x1, double y1, double z1, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int sky,
    int blk)
{
    float u, v;
    int d, i, c;
    const double lo[3] = {x0, y0, z0}, hi[3] = {x1, y1, z1};

    hm_white_uv(m, &u, &v);
    for (d = 0; d < 6; d++) {
        HVertex vt[4];
        float shade = DIR_SHADE[d];

        for (i = 0; i < 4; i++) {
            double pc[3];

            for (c = 0; c < 3; c++) pc[c] = FACE_CORNER[d][i][c] ? hi[c] : lo[c];
            hv_set(buf, &vt[i], pc[0], pc[1], pc[2], u, v, (float)r * shade,
                (float)g * shade, (float)b * shade, a, (float)sky * 17.0f, (float)blk * 17.0f);
        }
        vbuf_push(buf, vt);
    }
}

static void hm_emit_outline(HMesher *m, HVertexBuf *buf, double x0, double y0, double z0,
    double x1, double y1, double z1, double t)
{
    int ax, i, j;

    x0 -= t; y0 -= t; z0 -= t;
    x1 += t; y1 += t; z1 += t;
    for (ax = 0; ax < 3; ax++) {
        for (i = 0; i < 2; i++) {
            for (j = 0; j < 2; j++) {
                double lo[3] = {x0, y0, z0}, hi[3] = {x1, y1, z1};
                int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3;
                double b[3], e[3];

                b[ax] = lo[ax]; e[ax] = hi[ax];
                b[a1] = i ? hi[a1] - 2.0 * t : lo[a1];
                e[a1] = i ? hi[a1] : lo[a1] + 2.0 * t;
                b[a2] = j ? hi[a2] - 2.0 * t : lo[a2];
                e[a2] = j ? hi[a2] : lo[a2] + 2.0 * t;
                hm_emit_box(m, buf, b[0], b[1], b[2], e[0], e[1], e[2], 0, 0, 0, 255, 15, 15);
            }
        }
    }
}

/* ------------------------------------------------------------------------
 * The lines of the F3 debug screen. Pure C; they are drawn by hf3_draw in the
 * HUD pass (HUD region below), with the HUD font.
 * ---------------------------------------------------------------------- */

/* ---- the F3 screen ---- */

#define HF3_MAX_LINES 64
#define HF3_LINE_LEN 160
#define HF3_TEXT_COLOR 0xFFE0E0E0U
#define HF3_BACKGROUND 0x90505050U

typedef struct {
    int n;
    char text[HF3_MAX_LINES][HF3_LINE_LEN];
} HF3Lines;

typedef struct {
    int fps;
    int sectionsDrawn, sectionsMeshed;
    int entitiesDrawn, entitiesTotal;
    double x, y, z;               /* the player's feet */
    float yaw, pitch;
    bool haveLight;
    int sky, block;
    bool haveBlock;               /* the targeted block */
    int blockX, blockY, blockZ, blockState;
    const HBlocks *blocks;
    bool haveEntity;
    int entityId, entityType;
    const char *gpu, *cpu;
    int displayW, displayH, guiScale;
    bool haveFrameTimes;
    double cpuMs, gpuMs;
    double residentMB, physicalMB;   /* 0 when unknown */
    size_t vertices;
    int draws, queued;
} HF3Info;

static void hf3_add(HF3Lines *l, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

static void hf3_add(HF3Lines *l, const char *fmt, ...)
{
    va_list ap;

    if (l->n >= HF3_MAX_LINES) return;
    va_start(ap, fmt);
    vsnprintf(l->text[l->n], HF3_LINE_LEN, fmt, ap);
    va_end(ap);
    l->n++;
}

/* Mth.wrapDegrees */
static float hf3_wrap_degrees(float d)
{
    d = fmodf(d, 360.0f);
    if (d >= 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}

/* Direction.fromYRot(yaw) as a name and the axis it looks along. */
static const char *hf3_facing(float yaw, const char **towards)
{
    static const char *const names[4] = {"south", "west", "north", "east"};
    static const char *const axes[4] = {"positive Z", "negative X", "negative Z", "positive X"};
    int i = (int)floor((double)yaw / 90.0 + 0.5) & 3;

    *towards = axes[i];
    return names[i];
}

static void hf3_left(HF3Lines *l, const HF3Info *in)
{
    int bx = (int)floor(in->x), by = (int)floor(in->y), bz = (int)floor(in->z);
    const char *towards;
    const char *facing = hf3_facing(in->yaw, &towards);

    memset(l, 0, sizeof(*l));
    hf3_add(l, "Minecraft 26.3 (mcprotocol render prototype)");
    hf3_add(l, "%d fps", in->fps);
    hf3_add(l, "C: %d/%d sections", in->sectionsDrawn, in->sectionsMeshed);
    hf3_add(l, "E: %d/%d", in->entitiesDrawn, in->entitiesTotal);
    hf3_add(l, "");
    hf3_add(l, "XYZ: %.3f / %.5f / %.3f", in->x, in->y, in->z);
    hf3_add(l, "Block: %d %d %d", bx, by, bz);
    hf3_add(l, "Chunk: %d %d %d in %d %d %d", bx & 15, by & 15, bz & 15, bx >> 4, by >> 4,
        bz >> 4);
    hf3_add(l, "Facing: %s (Towards %s) (%.1f / %.1f)", facing, towards,
        (double)hf3_wrap_degrees(in->yaw), (double)hf3_wrap_degrees(in->pitch));
    if (in->haveLight) {
        hf3_add(l, "Client Light: %d (%d sky, %d block)",
            in->sky > in->block ? in->sky : in->block, in->sky, in->block);
    }
    if (in->haveBlock) {
        int k, np = hb_prop_count(in->blocks, in->blockState);
        const char *name = hb_name(in->blocks, in->blockState);

        hf3_add(l, "");
        hf3_add(l, "Targeted Block: %d, %d, %d", in->blockX, in->blockY, in->blockZ);
        hf3_add(l, "%s", name != NULL ? name : "unknown block");
        for (k = 0; k < np; k++) {
            const char *key, *value;

            if (hb_prop_at(in->blocks, in->blockState, k, &key, &value)) {
                hf3_add(l, "%s: %s", key, value);
            }
        }
    }
    if (in->haveEntity) {
        if (!in->haveBlock) hf3_add(l, "");
        hf3_add(l, "Targeted Entity: type %d, id %d", in->entityType, in->entityId);
    }
}

static void hf3_right(HF3Lines *l, const HF3Info *in)
{
    memset(l, 0, sizeof(*l));
    if (in->gpu != NULL && in->gpu[0] != '\0') hf3_add(l, "Metal: %s", in->gpu);
    if (in->cpu != NULL && in->cpu[0] != '\0') hf3_add(l, "CPU: %s", in->cpu);
    if (in->residentMB > 0.0 && in->physicalMB > 0.0) {
        hf3_add(l, "Memory: %.0f MB resident of %.0f MB", in->residentMB, in->physicalMB);
    }
    hf3_add(l, "");
    hf3_add(l, "Display: %dx%d (GUI scale %d)", in->displayW, in->displayH, in->guiScale);
    hf3_add(l, "");
    if (in->haveFrameTimes) {
        hf3_add(l, "Frame: CPU %.2f ms / GPU %.2f ms", in->cpuMs, in->gpuMs);
    }
    hf3_add(l, "Sections: %d drawn of %d meshed", in->sectionsDrawn, in->sectionsMeshed);
    hf3_add(l, "Vertices: %zu (%.1f MB)", in->vertices,
        (double)in->vertices * (double)sizeof(HVertex) / 1048576.0);
    hf3_add(l, "Draws: %d", in->draws);
    hf3_add(l, "Mesh queue: %d", in->queued);
}


/* ===== HUD BEGIN ===== */
/* The in-game HUD and GUI: vanilla layout maths, a 2D draw list (sprites, text,
 * item icons) built from the MEDIUM state, item model resolution from
 * items/NAME.json and models/item/NAME.json, and the container screens. Pure C so
 * tests/high_hud_test.c can exercise it without Metal. The draw list uses the
 * mesher atlas for every texture (GUI sprites, the font and item textures are
 * loaded on demand like block textures). Callers hold the mesher lock. */

typedef struct {
    float x, y, z, u, v;
    uint8_t r, g, b, a;
} HudVert;

typedef struct {
    HudVert *v;
    size_t n, cap;
} HudBatch;

static HudBatch *hud_batch;      /* where the draw helpers write */
static HMesher *hud_mesher;      /* the atlas the sprites come from */

static void hud_vert(float x, float y, float z, float u, float v, uint32_t argb)
{
    HudBatch *b = hud_batch;
    HudVert *p;

    if (b == NULL) return;
    if (b->n == b->cap) {
        size_t cap = b->cap == 0U ? 4096U : b->cap * 2U;
        HudVert *g = realloc(b->v, cap * sizeof(HudVert));

        if (g == NULL) return;
        b->v = g;
        b->cap = cap;
    }
    p = &b->v[b->n++];
    p->x = x; p->y = y; p->z = z; p->u = u; p->v = v;
    p->a = (uint8_t)(argb >> 24); p->r = (uint8_t)(argb >> 16);
    p->g = (uint8_t)(argb >> 8); p->b = (uint8_t)argb;
}

/* Corners in the order of the shared quad index buffer: TL, BL, BR, TR. */
static void hud_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1,
    float v1, uint32_t argb)
{
    hud_vert(x0, y0, 0.0f, u0, v0, argb);
    hud_vert(x0, y1, 0.0f, u0, v1, argb);
    hud_vert(x1, y1, 0.0f, u1, v1, argb);
    hud_vert(x1, y0, 0.0f, u1, v0, argb);
}

static void hud_fill(float x0, float y0, float x1, float y1, uint32_t argb)
{
    float u, v;

    hm_white_uv(hud_mesher, &u, &v);
    hud_quad(x0, y0, x1, y1, u, v, u, v, argb);
}

static void hud_fill_gradient(float x0, float y0, float x1, float y1, uint32_t top, uint32_t bottom)
{
    float u, v;

    hm_white_uv(hud_mesher, &u, &v);
    hud_vert(x0, y0, 0.0f, u, v, top);
    hud_vert(x0, y1, 0.0f, u, v, bottom);
    hud_vert(x1, y1, 0.0f, u, v, bottom);
    hud_vert(x1, y0, 0.0f, u, v, top);
}

/* A texture of textures/ (name without ".png"), cut to the sub-rectangle
 * (sx, sy, sw, sh) in texels and drawn at (x, y) with size (dw, dh). */
static void hud_blit_sub(const char *name, float x, float y, float dw, float dh, float sx,
    float sy, float sw, float sh, uint32_t argb)
{
    Sprite *s = get_sprite(hud_mesher, name);
    float w, h, du, dv;

    if (s == NULL) return;
    w = (float)s->w; h = (float)s->h;
    du = s->u1 - s->u0; dv = s->v1 - s->v0;
    hud_quad(x, y, x + dw, y + dh, s->u0 + sx / w * du, s->v0 + sy / h * dv,
        s->u0 + (sx + sw) / w * du, s->v0 + (sy + sh) / h * dv, argb);
}

/* A GUI sprite at its own size. */
static void hud_sprite_at(const char *name, float x, float y)
{
    Sprite *s = get_sprite(hud_mesher, name);

    if (s == NULL) return;
    hud_quad(x, y, x + (float)s->w, y + (float)s->h, s->u0, s->v0, s->u1, s->v1, 0xFFFFFFFFU);
}

/* ---- GUI scale and layout (Gui.java, Window.calculateScale) ---- */

static int hud_gui_scale(int w, int h)
{
    int sx = w / 320, sy = h / 240, s = sx < sy ? sx : sy;

    return s < 1 ? 1 : s;
}

static int hud_gui_dim(int pixels, int scale)
{
    return (pixels + scale - 1) / scale;
}

#define HUD_HOTBAR_SLOTS 9

/* Top-left of the item of hotbar slot i (Gui.renderItemHotbar). */
static void hud_hotbar_item_pos(int gw, int gh, int i, int *x, int *y)
{
    *x = gw / 2 - 90 + i * 20 + 2;
    *y = gh - 16 - 3;
}

/* Top-left of the hotbar sprite and of the selection sprite. */
static void hud_hotbar_pos(int gw, int gh, int *x, int *y)
{
    *x = gw / 2 - 91;
    *y = gh - 22;
}

static void hud_selection_pos(int gw, int gh, int selected, int *x, int *y)
{
    *x = gw / 2 - 91 - 1 + selected * 20;
    *y = gh - 22 - 1;
}

static void hud_offhand_pos(int gw, int gh, int *sprite_x, int *sprite_y, int *item_x, int *item_y)
{
    *sprite_x = gw / 2 - 91 - 29;
    *sprite_y = gh - 23;
    *item_x = gw / 2 - 91 - 26;
    *item_y = gh - 16 - 3;
}

typedef struct {
    int left_x;          /* x of the first heart and armor icon */
    int right_x;         /* x of the right edge of the food bar */
    int health_y;        /* y of the bottom heart row */
    int row_height;      /* distance between heart rows */
    int rows;            /* heart rows */
    int armor_y;
    int food_y;
    int air_y;
    int xp_x, xp_y;      /* top-left of the experience bar */
    int level_y;         /* y of the experience level text */
} HudBars;

static HudBars hud_bars(int gw, int gh, float max_health, float health, float absorption)
{
    HudBars b;
    float total = max_health > health ? max_health : health;
    int absorb = (int)ceilf(absorption);
    int rows = (int)ceilf((total + (float)absorb) / 2.0f / 10.0f);
    int row_h;

    if (rows < 1) rows = 1;
    row_h = 10 - (rows - 2);
    if (row_h < 3) row_h = 3;
    b.left_x = gw / 2 - 91;
    b.right_x = gw / 2 + 91;
    b.health_y = gh - 39;
    b.row_height = row_h;
    b.rows = rows;
    b.armor_y = b.health_y - (rows - 1) * row_h - 10;
    b.food_y = gh - 39;
    b.air_y = gh - 39 - 10;
    b.xp_x = gw / 2 - 91;
    b.xp_y = gh - 32 + 3;
    b.level_y = gh - 31 - 4;
    return b;
}

/* Heart index 0..: x/y of the sprite (before the low-health shake). */
static void hud_heart_pos(const HudBars *b, int index, int *x, int *y)
{
    *x = b->left_x + (index % 10) * 8;
    *y = b->health_y - (index / 10) * b->row_height;
}

static void hud_food_pos(const HudBars *b, int index, int *x, int *y)
{
    *x = b->right_x - index * 8 - 9;
    *y = b->food_y;
}

static void hud_air_pos(const HudBars *b, int index, int *x, int *y)
{
    *x = b->right_x - index * 8 - 9;
    *y = b->air_y;
}

static void hud_armor_pos(const HudBars *b, int index, int *x, int *y)
{
    *x = b->left_x + index * 8;
    *y = b->armor_y;
}

/* ---- text: the ascii.png bitmap font with vanilla glyph widths ---- */

static uint8_t hud_glyph_w[128];     /* pixel width of each glyph, 0 for none */
static int hud_font_ready;

static void hud_font_init(void)
{
    Sprite *s;
    int c, x, y;

    if (hud_font_ready) return;
    s = get_sprite(hud_mesher, "font/ascii");
    if (s == NULL || s->w < 128 || s->h < 128) return;
    for (c = 0; c < 128; c++) {
        int cx = (c & 15) * 8, cy = (c >> 4) * 8, last = -1;

        for (x = 0; x < 8; x++) {
            for (y = 0; y < 8; y++) {
                const uint8_t *p = hud_mesher->atlas +
                    ((size_t)(s->y + cy + y) * ATLAS_SIZE + (size_t)(s->x + cx + x)) * 4U;

                if (p[3] > 0U) last = x;
            }
        }
        hud_glyph_w[c] = (uint8_t)(last + 1);
    }
    hud_font_ready = 1;
}

static int hud_glyph_advance(int c)
{
    if (c == ' ') return 4;
    if (c < 32 || c > 126) c = '?';
    return (int)hud_glyph_w[c] + 1;
}

static int hud_next_char(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p;

    if (c == 0) return 0;
    *s += 1;
    if (c < 0x80) return c;
    while ((*(const unsigned char *)*s & 0xC0U) == 0x80U) *s += 1;
    return '?';
}

static int hud_text_width(const char *s)
{
    int w = 0, c;

    hud_font_init();
    while ((c = hud_next_char(&s)) != 0) w += hud_glyph_advance(c);
    return w;
}

static uint32_t hud_scale_rgb(uint32_t argb, float f)
{
    uint32_t r = (uint32_t)((float)((argb >> 16) & 255U) * f);
    uint32_t g = (uint32_t)((float)((argb >> 8) & 255U) * f);
    uint32_t b = (uint32_t)((float)(argb & 255U) * f);

    return (argb & 0xFF000000U) | (r << 16) | (g << 8) | b;
}

/* The one text entry point of the HUD: draws string at (x, y) in GUI pixels,
 * top-left of the line. color is ARGB (alpha 0 is taken as opaque); shadow
 * draws the vanilla drop shadow (one pixel, a quarter of the brightness). */
static void hud_draw_text(int x, int y, const char *string, uint32_t color, int shadow)
{
    const char *p;
    int pass, c;

    hud_font_init();
    if ((color & 0xFF000000U) == 0U) color |= 0xFF000000U;
    for (pass = shadow ? 0 : 1; pass < 2; pass++) {
        int cx = x + (pass == 0 ? 1 : 0), cy = y + (pass == 0 ? 1 : 0);
        uint32_t col = pass == 0 ? hud_scale_rgb(color, 0.25f) : color;

        p = string;
        while ((c = hud_next_char(&p)) != 0) {
            int g = (c < 32 || c > 126) ? '?' : c;

            if (c != ' ' && hud_glyph_w[g] > 0U) {
                hud_blit_sub("font/ascii", (float)cx, (float)cy, (float)hud_glyph_w[g], 8.0f,
                    (float)((g & 15) * 8), (float)((g >> 4) * 8), (float)hud_glyph_w[g], 8.0f, col);
            }
            cx += hud_glyph_advance(c);
        }
    }
}

/* The F3 screen in the HUD pass: the vanilla layout of DebugScreenOverlay.renderLines,
 * lines 9 pixels apart from y = 2, the text at x = 2 (right column: 2 from the right
 * edge), a translucent grey strip one pixel around each non-empty line. All strips go
 * first so that a strip never covers the shadow of a neighbouring line. Coordinates
 * are GUI pixels; hudWidth is the GUI width. Writes into the current hud_batch. */
static void hf3_draw(const HF3Lines *left, const HF3Lines *right, int hudWidth, int shadow)
{
    int pass, i;

    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < left->n; i++) {
            int y = 2 + 9 * i, w;

            if (left->text[i][0] == '\0') continue;
            w = hud_text_width(left->text[i]);
            if (pass == 0) {
                hud_fill(1.0f, (float)(y - 1), (float)(2 + w + 1), (float)(y + 8), HF3_BACKGROUND);
            } else {
                hud_draw_text(2, y, left->text[i], HF3_TEXT_COLOR, shadow);
            }
        }
        for (i = 0; i < right->n; i++) {
            int y = 2 + 9 * i, w, x;

            if (right->text[i][0] == '\0') continue;
            w = hud_text_width(right->text[i]);
            x = hudWidth - 2 - w;
            if (pass == 0) {
                hud_fill((float)(x - 1), (float)(y - 1), (float)(x + w + 1), (float)(y + 8),
                    HF3_BACKGROUND);
            } else {
                hud_draw_text(x, y, right->text[i], HF3_TEXT_COLOR, shadow);
            }
        }
    }
}

/* ---- language file ---- */

static HJson *hud_lang;
static int hud_lang_tried;

static const char *hud_lang_get(const char *key)
{
    if (!hud_lang_tried) {
        hud_lang_tried = 1;
        hud_lang = load_json(hud_mesher, "lang/en_us.json");
    }
    return hud_lang != NULL ? hjson_str(hjson_get(hud_lang, key), NULL) : NULL;
}

/* "diamond_pickaxe" -> "Diamond Pickaxe" when the language file has no entry. */
static void hud_item_display_name(const char *item_key, char *out, size_t size)
{
    char key[160];
    const char *name = strip_ns(item_key), *t;
    size_t i, n = 0;

    snprintf(key, sizeof(key), "item.minecraft.%s", name);
    t = hud_lang_get(key);
    if (t == NULL) {
        snprintf(key, sizeof(key), "block.minecraft.%s", name);
        t = hud_lang_get(key);
    }
    if (t != NULL) { snprintf(out, size, "%s", t); return; }
    for (i = 0; name[i] != '\0' && n + 1U < size; i++) {
        char ch = name[i];

        if (ch == '_') ch = ' ';
        else if (i == 0U || name[i - 1U] == '_') ch = (char)toupper((unsigned char)ch);
        out[n++] = ch;
    }
    out[n] = '\0';
}

/* ---- item models ---- */

typedef struct {
    Quad *q;
    int nq;
    uint32_t tint[4];    /* 0xRRGGBB by tint index, white when absent */
    int gui_front;
    HDisp disp[HD_COUNT];
} HItemPart;

#define HUD_MAX_PARTS 4

typedef struct {
    HItemPart part[HUD_MAX_PARTS];
    int np;
} HItemMesh;

enum { HC_GUI = 0, HC_GROUND, HC_FIXED, HC_FP_RIGHT, HC_FP_LEFT, HC_TP_RIGHT, HC_TP_LEFT, HC_COUNT };

typedef struct {
    Model *model[HUD_MAX_PARTS];
    uint32_t tint[HUD_MAX_PARTS][4];
    int n;
} HItemRes;

static uint32_t hud_json_color(const HJson *v, uint32_t fallback)
{
    if (v == NULL) return fallback;
    if (v->type == HJ_NUM) return (uint32_t)(int32_t)v->num & 0xFFFFFFU;
    if (v->type == HJ_ARR && v->count >= 3U) {
        uint32_t r = (uint32_t)(hjson_num(hjson_at(v, 0), 1.0) * 255.0 + 0.5);
        uint32_t g = (uint32_t)(hjson_num(hjson_at(v, 1), 1.0) * 255.0 + 0.5);
        uint32_t b = (uint32_t)(hjson_num(hjson_at(v, 2), 1.0) * 255.0 + 0.5);

        return (r << 16) | (g << 8) | b;
    }
    return fallback;
}

static void hud_res_add_model(HItemRes *res, Model *md)
{
    int k;

    if (md == NULL || res->n >= HUD_MAX_PARTS) return;
    res->model[res->n] = md;
    for (k = 0; k < 4; k++) res->tint[res->n][k] = 0xFFFFFFU;
    res->n++;
}

static void hud_res_add(HItemRes *res, HMesher *m, const HJson *node)
{
    const HJson *tints;
    int k;
    Model *md = model_get(m, hjson_str(hjson_get(node, "model"), "missing"), 0);

    if (md == NULL || res->n >= HUD_MAX_PARTS) return;
    hud_res_add_model(res, md);
    tints = hjson_get(node, "tints");
    for (k = 0; tints != NULL && k < 4 && k < (int)tints->count; k++) {
        const HJson *t = hjson_at(tints, (size_t)k);
        const char *type = strip_ns(hjson_str(hjson_get(t, "type"), ""));
        uint32_t c;

        if (strcmp(type, "constant") == 0) {
            c = hud_json_color(hjson_get(t, "value"), 0xFFFFFFU);
        } else if (strcmp(type, "grass") == 0) {
            double temp = hjson_num(hjson_get(t, "temperature"), 0.5);
            double down = hjson_num(hjson_get(t, "downfall"), 1.0);
            int cx = (int)((1.0 - temp) * 255.0), cy = (int)((1.0 - temp * down) * 255.0);

            c = colormap_pixel(m, "textures/colormap/grass.png", cx, cy, 0x91bd59U) & 0xFFFFFFU;
        } else {
            c = hud_json_color(hjson_get(t, "default"), 0xFFFFFFU);
        }
        res->tint[res->n - 1][k] = c;
    }
}

static int hud_when_has(const HJson *when, const char *want)
{
    size_t i;

    if (when == NULL) return 0;
    if (when->type == HJ_STR) return strcmp(strip_ns(when->str), want) == 0;
    for (i = 0; i < when->count; i++) {
        if (hud_when_has(hjson_at(when, i), want)) return 1;
    }
    return 0;
}

static const char *const HC_NAME[HC_COUNT] = {
    "gui", "ground", "fixed", "firstperson_righthand", "firstperson_lefthand", "thirdperson_righthand", "thirdperson_lefthand"
};

/* Evaluates one node of an items/NAME.json model tree for the default stack:
 * conditions are false, range dispatches read 0, selects match the display
 * context and otherwise take their fallback. */
static void hud_resolve_node(HMesher *m, const HJson *node, int ctx, HItemRes *res, int depth)
{
    const char *type;

    if (node == NULL || depth > 8) return;
    type = strip_ns(hjson_str(hjson_get(node, "type"), ""));
    if (strcmp(type, "model") == 0) {
        hud_res_add(res, m, node);
    } else if (strcmp(type, "composite") == 0) {
        const HJson *list = hjson_get(node, "models");
        size_t i;

        for (i = 0; list != NULL && i < list->count; i++) {
            hud_resolve_node(m, hjson_at(list, i), ctx, res, depth + 1);
        }
    } else if (strcmp(type, "condition") == 0) {
        hud_resolve_node(m, hjson_get(node, "on_false"), ctx, res, depth + 1);
    } else if (strcmp(type, "select") == 0) {
        const HJson *cases = hjson_get(node, "cases");
        const char *prop = strip_ns(hjson_str(hjson_get(node, "property"), ""));
        size_t i;

        if (strcmp(prop, "display_context") == 0) {
            for (i = 0; cases != NULL && i < cases->count; i++) {
                const HJson *c = hjson_at(cases, i);

                if (hud_when_has(hjson_get(c, "when"), HC_NAME[ctx])) {
                    hud_resolve_node(m, hjson_get(c, "model"), ctx, res, depth + 1);
                    return;
                }
            }
        }
        if (hjson_get(node, "fallback") != NULL) {
            hud_resolve_node(m, hjson_get(node, "fallback"), ctx, res, depth + 1);
        } else if (cases != NULL && cases->count > 0U) {
            hud_resolve_node(m, hjson_get(hjson_at(cases, 0), "model"), ctx, res, depth + 1);
        }
    } else if (strcmp(type, "range_dispatch") == 0) {
        const HJson *entries = hjson_get(node, "entries");
        const HJson *pick = NULL;
        double best = -1e30;
        size_t i;

        for (i = 0; entries != NULL && i < entries->count; i++) {
            const HJson *e = hjson_at(entries, i);
            double th = hjson_num(hjson_get(e, "threshold"), 0.0);

            if (th <= 0.0 && th > best) { best = th; pick = e; }
        }
        if (pick != NULL) hud_resolve_node(m, hjson_get(pick, "model"), ctx, res, depth + 1);
        else hud_resolve_node(m, hjson_get(node, "fallback"), ctx, res, depth + 1);
    } else if (strcmp(type, "special") == 0) {
        /* a special renderer (chest, banner, shield, head, bed): its base model */
        const HJson *base = hjson_get(node, "base");

        if (base != NULL && base->type == HJ_STR) hud_res_add_model(res, model_get(m, base->str, 0));
    }
    /* "empty" and bundle/selected_item draw nothing */
}

static int hud_resolve_item(HMesher *m, const char *name, int ctx, HItemRes *res)
{
    char rel[200];
    HJson *j;

    memset(res, 0, sizeof(*res));
    snprintf(rel, sizeof(rel), "items/%s.json", strip_ns(name));
    j = load_json(m, rel);
    if (j == NULL) return 0;
    hud_resolve_node(m, hjson_get(j, "model"), ctx, res, 0);
    hjson_free(j);
    return res->n > 0;
}

/* Quad in block space with the corners in FACE_CORNER order for direction dir. */
static void hud_flat_quad(Quad *q, int dir, float x0, float y0, float z0, float x1, float y1,
    float z1, float u0, float v0, float u1, float v1, int tint, int layer)
{
    int i, c;
    const float lo[3] = {x0, y0, z0}, hi[3] = {x1, y1, z1};

    for (i = 0; i < 4; i++) {
        for (c = 0; c < 3; c++) q->p[i][c] = FACE_CORNER[dir][i][c] ? hi[c] : lo[c];
    }
    if (dir == D_SOUTH) {
        /* corners: (0,1) (0,0) (1,0) (1,1): top-left first */
        q->uv[0][0] = u0; q->uv[0][1] = v0; q->uv[1][0] = u0; q->uv[1][1] = v1;
        q->uv[2][0] = u1; q->uv[2][1] = v1; q->uv[3][0] = u1; q->uv[3][1] = v0;
    } else if (dir == D_NORTH) {
        /* corners: (1,1) (1,0) (0,0) (0,1): x = 1 first */
        q->uv[0][0] = u0; q->uv[0][1] = v0; q->uv[1][0] = u0; q->uv[1][1] = v1;
        q->uv[2][0] = u1; q->uv[2][1] = v1; q->uv[3][0] = u1; q->uv[3][1] = v0;
    } else {
        for (i = 0; i < 4; i++) { q->uv[i][0] = u0; q->uv[i][1] = v0; }
    }
    q->cull = -1;
    q->dir = (int8_t)dir;
    q->tint = (int8_t)tint;
    q->layer = (uint8_t)layer;
}

/* ItemModelGenerator: every layerN texture becomes a front and a back face one
 * pixel thick (z 7.5/16..8.5/16) plus an edge face for each opaque pixel next to
 * a transparent one. */
static int hud_generated_quads(HMesher *m, const Model *md, Quad **out)
{
    int total = 0, cap = 0, layer;
    Quad *q = NULL;

    for (layer = 0; layer < 4; layer++) {
        char key[16];
        const char *tn;
        Sprite *sp;
        int px, py, w, h;

        snprintf(key, sizeof(key), "layer%d", layer);
        tn = resolve_tex(md, model_tex(md, key));
        if (tn == NULL) break;
        if (tn[0] == '!') tn++;
        sp = get_sprite(m, tn);
        if (sp == NULL) break;
        w = sp->w; h = sp->h;
        if (total + 2 + 4 * w * h > cap) {
            Quad *g;

            cap = total + 2 + 4 * w * h + 64;
            g = realloc(q, (size_t)cap * sizeof(Quad));
            if (g == NULL) { free(q); *out = NULL; return 0; }
            q = g;
        }
        {
            float du = sp->u1 - sp->u0, dv = sp->v1 - sp->v0;
            float t0 = 7.5f / 16.0f, t1 = 8.5f / 16.0f;

            hud_flat_quad(&q[total++], D_SOUTH, 0, 0, t1, 1, 1, t1, sp->u0, sp->v0, sp->u1, sp->v1,
                layer, sp->layer);
            /* seen from behind x = 1 is on the left: it carries u0 */
            hud_flat_quad(&q[total++], D_NORTH, 0, 0, t0, 1, 1, t0, sp->u0, sp->v0, sp->u1, sp->v1,
                layer, sp->layer);
            for (py = 0; py < h; py++) {
                for (px = 0; px < w; px++) {
                    const uint8_t *a = m->atlas +
                        ((size_t)(sp->y + py) * ATLAS_SIZE + (size_t)(sp->x + px)) * 4U;
                    float fx0 = (float)px / (float)w, fx1 = (float)(px + 1) / (float)w;
                    float fy1 = 1.0f - (float)py / (float)h, fy0 = 1.0f - (float)(py + 1) / (float)h;
                    float tu = sp->u0 + ((float)px + 0.5f) / (float)w * du;
                    float tv = sp->v0 + ((float)py + 0.5f) / (float)h * dv;
                    int d;

                    if (a[3] == 0U) continue;
                    for (d = 0; d < 4; d++) {
                        int nx = px + (d == 0 ? -1 : (d == 1 ? 1 : 0));
                        int ny = py + (d == 2 ? -1 : (d == 3 ? 1 : 0));
                        int open = 1;

                        if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                            open = m->atlas[((size_t)(sp->y + ny) * ATLAS_SIZE +
                                (size_t)(sp->x + nx)) * 4U + 3U] == 0U;
                        }
                        if (!open) continue;
                        switch (d) {
                        case 0: hud_flat_quad(&q[total++], D_WEST, fx0, fy0, t0, fx0, fy1, t1, tu, tv, tu, tv, layer, sp->layer); break;
                        case 1: hud_flat_quad(&q[total++], D_EAST, fx1, fy0, t0, fx1, fy1, t1, tu, tv, tu, tv, layer, sp->layer); break;
                        case 2: hud_flat_quad(&q[total++], D_UP, fx0, fy1, t0, fx1, fy1, t1, tu, tv, tu, tv, layer, sp->layer); break;
                        default: hud_flat_quad(&q[total++], D_DOWN, fx0, fy0, t0, fx1, fy0, t1, tu, tv, tu, tv, layer, sp->layer); break;
                        }
                    }
                }
            }
        }
    }
    *out = q;
    return total;
}

static int hud_bake_part(HMesher *m, Model *md, const uint32_t tint[4], HItemPart *part)
{
    int i, f;

    memset(part, 0, sizeof(*part));
    memcpy(part->tint, tint, sizeof(part->tint));
    part->gui_front = md->gui_front;
    memcpy(part->disp, md->disp, sizeof(part->disp));
    if (md->generated) {
        part->nq = hud_generated_quads(m, md, &part->q);
        return part->nq > 0;
    }
    if (md->nel > 0) {
        part->q = calloc((size_t)md->nel * 6U, sizeof(Quad));
        if (part->q == NULL) return 0;
        for (i = 0; i < md->nel; i++) {
            for (f = 0; f < 6; f++) {
                if (bake_face(m, md, &md->el[i], f, 0, 0, 0, &part->q[part->nq])) part->nq++;
            }
        }
        return part->nq > 0;
    }
    {
        /* builtin/entity models (chest, shield, bed, banner...): the particle texture on a cube */
        const char *tn = resolve_tex(md, model_tex(md, "particle"));
        Sprite *sp;

        if (tn == NULL) return 0;
        if (tn[0] == '!') tn++;
        sp = get_sprite(m, tn);
        part->q = calloc(6U, sizeof(Quad));
        if (part->q == NULL || sp == NULL) return 0;
        for (f = 0; f < 6; f++) {
            Quad *q = &part->q[part->nq++];
            int c;

            for (i = 0; i < 4; i++) {
                for (c = 0; c < 3; c++) q->p[i][c] = (float)FACE_CORNER[f][i][c];
            }
            q->uv[0][0] = sp->u0; q->uv[0][1] = sp->v0; q->uv[1][0] = sp->u0; q->uv[1][1] = sp->v1;
            q->uv[2][0] = sp->u1; q->uv[2][1] = sp->v1; q->uv[3][0] = sp->u1; q->uv[3][1] = sp->v0;
            q->cull = -1; q->dir = (int8_t)f; q->tint = -1; q->layer = (uint8_t)sp->layer;
        }
        return 1;
    }
}

static void hud_mesh_free(HItemMesh *mesh)
{
    int i;

    for (i = 0; i < mesh->np; i++) free(mesh->part[i].q);
    memset(mesh, 0, sizeof(*mesh));
}

/* Resolves and bakes the item model for a display context. */
static int hud_item_mesh(HMesher *m, const char *name, int ctx, HItemMesh *mesh)
{
    HItemRes res;
    int i;

    memset(mesh, 0, sizeof(*mesh));
    if (!hud_resolve_item(m, name, ctx, &res)) return 0;
    for (i = 0; i < res.n; i++) {
        if (hud_bake_part(m, res.model[i], res.tint[i], &mesh->part[mesh->np])) mesh->np++;
    }
    return mesh->np > 0;
}

/* ---- display transforms (ItemTransform + JOML rotationXYZ) ---- */

static void hud_rotate_xyz(const float rot_deg[3], const float in[3], float out[3])
{
    const float d2r = 3.14159265358979f / 180.0f;
    float v[3] = {in[0], in[1], in[2]}, t;
    float cx = cosf(rot_deg[0] * d2r), sx = sinf(rot_deg[0] * d2r);
    float cy = cosf(rot_deg[1] * d2r), sy = sinf(rot_deg[1] * d2r);
    float cz = cosf(rot_deg[2] * d2r), sz = sinf(rot_deg[2] * d2r);

    /* q = qx * qy * qz applied to a vector: z first, then y, then x */
    t = v[0] * cz - v[1] * sz; v[1] = v[0] * sz + v[1] * cz; v[0] = t;
    t = v[0] * cy + v[2] * sy; v[2] = -v[0] * sy + v[2] * cy; v[0] = t;
    t = v[1] * cx - v[2] * sx; v[2] = v[1] * sx + v[2] * cx; v[1] = t;
    out[0] = v[0]; out[1] = v[1]; out[2] = v[2];
}

/* p in block space (0..1) to the space after the display transform, in blocks. */
static void hud_display_point(const HDisp *d, const float p[3], float out[3])
{
    float v[3];
    int c;

    for (c = 0; c < 3; c++) v[c] = (p[c] - 0.5f) * (d->present ? d->sc[c] : 1.0f);
    if (d->present) hud_rotate_xyz(d->rot, v, v);
    for (c = 0; c < 3; c++) out[c] = v[c] + (d->present ? d->tr[c] / 16.0f : 0.0f);
}

/* Lighting.java: two directional lights plus ambient (light.glsl). */
static float hud_diffuse(const float n[3], const float l0[3], const float l1[3])
{
    float la = sqrtf(l0[0] * l0[0] + l0[1] * l0[1] + l0[2] * l0[2]);
    float lb = sqrtf(l1[0] * l1[0] + l1[1] * l1[1] + l1[2] * l1[2]);
    float a = (l0[0] * n[0] + l0[1] * n[1] + l0[2] * n[2]) / la;
    float b = (l1[0] * n[0] + l1[1] * n[1] + l1[2] * n[2]) / lb;
    float s;

    if (a < 0.0f) a = 0.0f;
    if (b < 0.0f) b = 0.0f;
    s = (a + b) * 0.6f + 0.4f;
    return s > 1.0f ? 1.0f : s;
}

static const float HUD_LIGHT_ITEMS_3D[2][3] = {{0.2f, 1.0f, -0.7f}, {-0.2f, 1.0f, 0.7f}};

static uint32_t hud_mul_color(uint32_t tint_rgb, float shade, uint32_t alpha)
{
    float r = (float)((tint_rgb >> 16) & 255U) * shade, g = (float)((tint_rgb >> 8) & 255U) * shade;
    float b = (float)(tint_rgb & 255U) * shade;

    return (alpha << 24) | ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) |
        (uint32_t)(b + 0.5f);
}

typedef struct {
    float depth;
    int part, quad;
} HudSortQuad;

static int hud_cmp_depth(const void *a, const void *b)
{
    float x = ((const HudSortQuad *)a)->depth, y = ((const HudSortQuad *)b)->depth;

    return x < y ? -1 : (x > y ? 1 : 0);
}

/* The GUI item icon: GuiGraphics.renderItem at (x, y), size 16 GUI pixels. The
 * display "gui" transform positions the model, the y axis is flipped and the
 * quads are drawn far to near. */
static void hud_draw_item_mesh(const HItemMesh *mesh, float x, float y, float size)
{
    HudSortQuad order[512];
    int n = 0, pi, qi, i, c;

    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];

        for (qi = 0; qi < part->nq && n < 512; qi++) {
            const Quad *q = &part->q[qi];
            float zc = 0.0f, t[3];

            for (i = 0; i < 4; i++) {
                hud_display_point(&part->disp[HD_GUI], q->p[i], t);
                zc += t[2];
            }
            order[n].depth = zc * 0.25f + (float)pi * 1e-4f;
            order[n].part = pi;
            order[n].quad = qi;
            n++;
        }
    }
    qsort(order, (size_t)n, sizeof(order[0]), hud_cmp_depth);
    for (i = 0; i < n; i++) {
        const HItemPart *part = &mesh->part[order[i].part];
        const Quad *q = &part->q[order[i].quad];
        float v[4][3], e1[3], e2[3], nrm[3], shade = 1.0f, len;
        uint32_t tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
        int k;

        for (k = 0; k < 4; k++) hud_display_point(&part->disp[HD_GUI], q->p[k], v[k]);
        for (c = 0; c < 3; c++) { e1[c] = v[1][c] - v[0][c]; e2[c] = v[2][c] - v[1][c]; }
        nrm[0] = e1[1] * e2[2] - e1[2] * e2[1];
        nrm[1] = e1[2] * e2[0] - e1[0] * e2[2];
        nrm[2] = e1[0] * e2[1] - e1[1] * e2[0];
        len = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
        if (len < 1e-8f) continue;
        for (c = 0; c < 3; c++) nrm[c] /= len;
        if (nrm[2] <= 0.0f) continue;   /* faces away from the viewer */
        if (!part->gui_front) shade = hud_diffuse(nrm, HUD_LIGHT_ITEMS_3D[0], HUD_LIGHT_ITEMS_3D[1]);
        for (k = 0; k < 4; k++) {
            hud_vert(x + size * 0.5f + size * v[k][0], y + size * 0.5f - size * v[k][1], 0.0f,
                q->uv[k][0], q->uv[k][1], hud_mul_color(tint, shade, 255U));
        }
    }
}

/* ---- item mesh cache: baked once per (item id, context) ---- */

#define HUD_ITEM_CACHE 4096

typedef struct {
    HItemMesh mesh;
    int state;           /* 0 unknown, 1 ready, 2 missing */
} HudCacheEntry;

static HudCacheEntry *hud_cache[HC_COUNT];

static const HItemMesh *hud_item_cached(HMesher *m, int item_id, int ctx)
{
    const char *key;
    HudCacheEntry *e;

    if (item_id <= 0 || item_id >= HUD_ITEM_CACHE || ctx < 0 || ctx >= HC_COUNT) return NULL;
    if (hud_cache[ctx] == NULL) hud_cache[ctx] = calloc(HUD_ITEM_CACHE, sizeof(HudCacheEntry));
    if (hud_cache[ctx] == NULL) return NULL;
    e = &hud_cache[ctx][item_id];
    if (e->state == 0) {
        key = mc_item_key(item_id);
        e->state = (key != NULL && hud_item_mesh(m, key, ctx, &e->mesh)) ? 1 : 2;
    }
    return e->state == 1 ? &e->mesh : NULL;
}

static void hud_cache_free(void)
{
    int c, i;

    for (c = 0; c < HC_COUNT; c++) {
        if (hud_cache[c] == NULL) continue;
        for (i = 0; i < HUD_ITEM_CACHE; i++) hud_mesh_free(&hud_cache[c][i].mesh);
        free(hud_cache[c]);
        hud_cache[c] = NULL;
    }
}

/* ---- container screens ---- */

typedef struct {
    int idx;             /* slot index in the menu */
    int x, y;            /* relative to the panel */
} HudSlotPos;

#define HUD_MAX_SLOTS 96

typedef struct {
    int valid;
    int menu_type;
    int w, h;                        /* panel size (the container texture region) */
    const char *tex;                 /* texture under textures/, 256x256 */
    int split_rows;                  /* generic container: rows of the top part, else 0 */
    const char *title;
    int title_x, title_y;
    int inv_label_y;                 /* "Inventory" label, or -1 */
    int nslots;
    HudSlotPos slot[HUD_MAX_SLOTS];
    int left, top;                   /* panel position in GUI pixels (hud_screen_place) */
    int armor_icons;                 /* inventory menu: empty armor slot icons */
} HudScreenLayout;

static void hud_layout_add(HudScreenLayout *l, int idx, int x, int y)
{
    if (l->nslots < HUD_MAX_SLOTS) {
        l->slot[l->nslots].idx = idx;
        l->slot[l->nslots].x = x;
        l->slot[l->nslots].y = y;
        l->nslots++;
    }
}

/* Player inventory (27 main + 9 hotbar) starting at menu slot first. */
static void hud_layout_player(HudScreenLayout *l, int first, int main_y, int hotbar_y)
{
    int r, c;

    for (r = 0; r < 3; r++) {
        for (c = 0; c < 9; c++) hud_layout_add(l, first + r * 9 + c, 8 + c * 18, main_y + r * 18);
    }
    for (c = 0; c < 9; c++) hud_layout_add(l, first + 27 + c, 8 + c * 18, hotbar_y);
}

/* Slot positions of the menus the HUD draws (the vanilla Menu constructors).
 * Returns 0 for a menu it does not draw. */
static int hud_screen_layout(int menu_type, int slot_count, HudScreenLayout *l)
{
    int r, c, rows;

    (void)slot_count;
    memset(l, 0, sizeof(*l));
    l->menu_type = menu_type;
    l->w = 176;
    l->inv_label_y = -1;
    l->title_x = 8; l->title_y = 6;
    if (menu_type == MC_MENU_INVENTORY) {
        l->valid = 1; l->h = 166; l->tex = "gui/container/inventory";
        l->title = "Crafting"; l->title_x = 97; l->title_y = 8;
        l->armor_icons = 1;
        hud_layout_add(l, 0, 154, 28);
        hud_layout_add(l, 1, 98, 18); hud_layout_add(l, 2, 116, 18);
        hud_layout_add(l, 3, 98, 36); hud_layout_add(l, 4, 116, 36);
        for (r = 0; r < 4; r++) hud_layout_add(l, 5 + r, 8, 8 + r * 18);
        hud_layout_player(l, 9, 84, 142);
        hud_layout_add(l, 45, 77, 62);
        return 1;
    }
    if (menu_type >= MC_MENU_GENERIC_9X1 && menu_type <= MC_MENU_GENERIC_9X6) {
        rows = menu_type + 1;
        l->valid = 1; l->h = 114 + rows * 18; l->tex = "gui/container/generic_54";
        l->split_rows = rows; l->title = "Chest"; l->inv_label_y = l->h - 94;
        for (r = 0; r < rows; r++) {
            for (c = 0; c < 9; c++) hud_layout_add(l, r * 9 + c, 8 + c * 18, 18 + r * 18);
        }
        hud_layout_player(l, rows * 9, 103 + (rows - 4) * 18, 161 + (rows - 4) * 18);
        return 1;
    }
    if (menu_type == MC_MENU_SHULKER_BOX) {
        l->valid = 1; l->h = 166; l->tex = "gui/container/shulker_box";
        l->title = "Shulker Box"; l->inv_label_y = 72;
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 9; c++) hud_layout_add(l, r * 9 + c, 8 + c * 18, 18 + r * 18);
        }
        hud_layout_player(l, 27, 84, 142);
        return 1;
    }
    if (menu_type == MC_MENU_GENERIC_3X3) {
        l->valid = 1; l->h = 166; l->tex = "gui/container/dispenser";
        l->title = "Dispenser"; l->inv_label_y = 72;
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 3; c++) hud_layout_add(l, r * 3 + c, 62 + c * 18, 17 + r * 18);
        }
        hud_layout_player(l, 9, 84, 142);
        return 1;
    }
    if (menu_type == MC_MENU_HOPPER) {
        l->valid = 1; l->h = 133; l->tex = "gui/container/hopper";
        l->title = "Item Hopper"; l->inv_label_y = 39;
        for (c = 0; c < 5; c++) hud_layout_add(l, c, 44 + c * 18, 20);
        hud_layout_player(l, 5, 51, 109);
        return 1;
    }
    if (menu_type == MC_MENU_CRAFTING) {
        l->valid = 1; l->h = 166; l->tex = "gui/container/crafting_table";
        l->title = "Crafting"; l->title_x = 28; l->inv_label_y = 72;
        hud_layout_add(l, 0, 124, 35);
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 3; c++) hud_layout_add(l, 1 + r * 3 + c, 30 + c * 18, 17 + r * 18);
        }
        hud_layout_player(l, 10, 84, 142);
        return 1;
    }
    if (menu_type == MC_MENU_FURNACE || menu_type == MC_MENU_BLAST_FURNACE ||
            menu_type == MC_MENU_SMOKER) {
        l->valid = 1; l->h = 166;
        l->tex = menu_type == MC_MENU_FURNACE ? "gui/container/furnace" :
            (menu_type == MC_MENU_BLAST_FURNACE ? "gui/container/blast_furnace" :
            "gui/container/smoker");
        l->title = menu_type == MC_MENU_FURNACE ? "Furnace" :
            (menu_type == MC_MENU_BLAST_FURNACE ? "Blast Furnace" : "Smoker");
        l->title_x = 60; l->inv_label_y = 72;
        hud_layout_add(l, 0, 56, 17); hud_layout_add(l, 1, 56, 53); hud_layout_add(l, 2, 116, 35);
        hud_layout_player(l, 3, 84, 142);
        return 1;
    }
    return 0;
}

static void hud_screen_place(HudScreenLayout *l, int gw, int gh)
{
    l->left = (gw - l->w) / 2;
    l->top = (gh - l->h) / 2;
}

/* AbstractContainerScreen.isHovering: the 16x16 slot grown by one pixel. Returns the
 * menu slot index under the GUI point, MC_SLOT_CLICKED_OUTSIDE (-999) outside the
 * panel, or -1 over the panel but off any slot. */
static int hud_screen_hit(const HudScreenLayout *l, float gx, float gy)
{
    int i;
    float rx = gx - (float)l->left, ry = gy - (float)l->top;

    for (i = 0; i < l->nslots; i++) {
        if (rx >= (float)(l->slot[i].x - 1) && rx < (float)(l->slot[i].x + 17) &&
                ry >= (float)(l->slot[i].y - 1) && ry < (float)(l->slot[i].y + 17)) {
            return l->slot[i].idx;
        }
    }
    if (rx < 0.0f || ry < 0.0f || rx >= (float)l->w || ry >= (float)l->h) return MC_SLOT_CLICKED_OUTSIDE;
    return -1;
}

/* ---- armor points of the worn pieces (the armor attribute is not tracked) ---- */

static int hud_armor_points(const char *item_key)
{
    static const struct { const char *prefix; int pts[4]; } mat[] = {
        {"leather_", {1, 3, 2, 1}}, {"golden_", {2, 5, 3, 1}}, {"chainmail_", {2, 5, 4, 1}},
        {"iron_", {2, 6, 5, 2}}, {"diamond_", {3, 8, 6, 3}}, {"netherite_", {3, 8, 6, 3}},
        {"turtle_", {2, 0, 0, 0}}
    };
    static const char *const piece[4] = {"helmet", "chestplate", "leggings", "boots"};
    const char *n;
    size_t i;
    int k;

    if (item_key == NULL) return 0;
    n = strip_ns(item_key);
    for (i = 0; i < sizeof(mat) / sizeof(mat[0]); i++) {
        size_t pl = strlen(mat[i].prefix);

        if (strncmp(n, mat[i].prefix, pl) != 0) continue;
        for (k = 0; k < 4; k++) if (strcmp(n + pl, piece[k]) == 0) return mat[i].pts[k];
    }
    return 0;
}


/* ===== HUD HANDS BEGIN ===== */

/* First person hands: a port of FirstPersonHandsAndItems (the 20 Hz animation state) and of
 * FirstPersonHandsAndItemsRenderer (the transforms) of 26.3. The numbers are checked against
 * the real code by tools/hands_oracle (tests/fixtures/hands/hands.txt, tests/high_hud_test.c).
 * Matrices are column major like JOML. */

typedef struct { float m[16]; } HMat;

static float hh_sin_tab[65536];
static int hh_sin_ready;

/* Mth.sin / Mth.cos: the 65536 entry table of the game, not libm. */
static float hh_sin(float x)
{
    if (!hh_sin_ready) {
        int i;

        for (i = 0; i < 65536; i++) hh_sin_tab[i] = (float)sin((double)i / 10430.378350470453);
        hh_sin_ready = 1;
    }
    return hh_sin_tab[(int)((long long)((double)x * 10430.378350470453) & 65535LL)];
}

static float hh_cos(float x)
{
    (void)hh_sin(0.0f);
    return hh_sin_tab[(int)((long long)((double)x * 10430.378350470453 + 16384.0) & 65535LL)];
}

#define HH_PI 3.14159274f
#define HH_TWO_PI 6.28318548f

static float hh_clamp(float v, float lo, float hi) { return v < lo ? lo : (v < hi ? v : hi); }

static void hm_ident(HMat *a)
{
    memset(a, 0, sizeof(*a));
    a->m[0] = a->m[5] = a->m[10] = a->m[15] = 1.0f;
}

/* PoseStack.translate: M = M * T */
static void hm_translate(HMat *a, float x, float y, float z)
{
    int r;

    for (r = 0; r < 4; r++) a->m[12 + r] += a->m[r] * x + a->m[4 + r] * y + a->m[8 + r] * z;
}

static void hm_scale(HMat *a, float x, float y, float z)
{
    int r;

    for (r = 0; r < 4; r++) { a->m[r] *= x; a->m[4 + r] *= y; a->m[8 + r] *= z; }
}

/* M = M * R for a rotation given as a 3x3 (row major) */
static void hm_mul3(HMat *a, const float r[9])
{
    float c[12];
    int i, j, k;

    for (j = 0; j < 3; j++) {
        for (i = 0; i < 4; i++) {
            float s = 0.0f;

            for (k = 0; k < 3; k++) s += a->m[k * 4 + i] * r[k * 3 + j];
            c[j * 4 + i] = s;
        }
    }
    memcpy(a->m, c, sizeof(c));
}

/* PoseStack.rotateDegrees(Axis.XP/YP/ZP, deg); a negative angle is Axis.XN etc. */
static void hm_rot(HMat *a, int axis, float deg)
{
    float rad = deg * 0.017453292f, c = cosf(rad), s = sinf(rad), r[9];

    memset(r, 0, sizeof(r));
    if (axis == 0) { r[0] = 1; r[4] = c; r[5] = -s; r[7] = s; r[8] = c; }
    else if (axis == 1) { r[0] = c; r[2] = s; r[4] = 1; r[6] = -s; r[8] = c; }
    else { r[0] = c; r[1] = -s; r[3] = s; r[4] = c; r[8] = 1; }
    hm_mul3(a, r);
}

static void hm_apply(const HMat *a, const float p[3], float out[3])
{
    out[0] = a->m[0] * p[0] + a->m[4] * p[1] + a->m[8] * p[2] + a->m[12];
    out[1] = a->m[1] * p[0] + a->m[5] * p[1] + a->m[9] * p[2] + a->m[13];
    out[2] = a->m[2] * p[0] + a->m[6] * p[1] + a->m[10] * p[2] + a->m[14];
}

/* ItemUseAnimation ids */
enum { HUA_NONE, HUA_EAT, HUA_DRINK, HUA_BLOCK, HUA_BOW, HUA_TRIDENT, HUA_CROSSBOW, HUA_SPYGLASS,
    HUA_TOOT_HORN, HUA_BRUSH, HUA_BUNDLE, HUA_SPEAR };
enum { HK_EMPTY, HK_ITEM, HK_CROSSBOW };

typedef struct {
    int right_main;              /* the main arm is the right one */
    float partial;
    float attack;                /* avatarRenderState.swingAnimation */
    int attack_hand;             /* 0 main, 1 off */
    float h[2], oh[2];           /* mainHandHeight, oldMainHandHeight, off hand */
    float swap_scale[2];         /* swapAnimationScale of the item (1.0 for all) */
    float view_x, view_y, x_bob, y_bob;
    int using_item, use_hand, use_remaining;
    int use_dur[2], charge_dur[2];
    int spin;                    /* isAutoSpinAttack */
    int kind[2];                 /* HK_ */
    int anim[2];                 /* HUA_ of the item in the hand */
    int shield[2];               /* the item is a shield (BLOCK without the sword pose) */
    int sel[2];                  /* HandRenderSelection: hand drawn */
} HHandIn;

static float hh_lerp(float a, float p0, float p1) { return p0 + a * (p1 - p0); }

static void hh_item_arm_transform(HMat *m, int invert, float inv_h)
{
    hm_translate(m, (float)invert * 0.56f, -0.52f + inv_h * -0.6f, -0.72f);
}

static void hh_attack_transform(HMat *m, int invert, float attack)
{
    float y = hh_sin(attack * attack * HH_PI);
    float xz = hh_sin((float)sqrt((double)attack) * HH_PI);

    hm_rot(m, 1, (float)invert * (45.0f + y * -20.0f));
    hm_rot(m, 2, (float)invert * xz * -20.0f);
    hm_rot(m, 0, xz * -80.0f);
    hm_rot(m, 1, (float)invert * -45.0f);
}

static void hh_swing_arm(HMat *m, float anim, int invert)
{
    float sq = (float)sqrt((double)anim);
    float xs = -0.4f * hh_sin(sq * HH_PI);
    float ys = 0.2f * hh_sin(sq * HH_TWO_PI);
    float zs = -0.2f * hh_sin(anim * HH_PI);

    hm_translate(m, (float)invert * xs, ys, zs);
    hh_attack_transform(m, invert, anim);
}

static void hh_eat_transform(HMat *m, float partial, int invert, int remaining, int use_dur)
{
    float cur = (float)remaining - partial + 1.0f;
    float scaled = cur / (float)use_dur;
    float jiggle;

    if (scaled < 0.8f) hm_translate(m, 0.0f, fabsf(hh_cos(cur / 4.0f * HH_PI) * 0.1f), 0.0f);
    jiggle = 1.0f - (float)pow((double)scaled, 27.0);
    hm_translate(m, jiggle * 0.6f * (float)invert, jiggle * -0.5f, jiggle * 0.0f);
    hm_rot(m, 1, (float)invert * jiggle * 90.0f);
    hm_rot(m, 0, jiggle * 10.0f);
    hm_rot(m, 2, (float)invert * jiggle * 30.0f);
}

static void hh_brush_transform(HMat *m, float partial, int right, int remaining)
{
    float rem = fmodf((float)remaining, 10.0f);
    float delta = rem - partial + 1.0f;
    float scaled = 1.0f - delta / 10.0f;
    float angle = -15.0f + 75.0f * hh_cos(scaled * 2.0f * HH_PI);

    if (!right) {
        hm_translate(m, 0.1f, 0.83f, 0.35f);
        hm_rot(m, 0, -80.0f);
        hm_rot(m, 1, -90.0f);
        hm_rot(m, 0, angle);
        hm_translate(m, -0.3f, 0.22f, 0.35f);
    } else {
        hm_translate(m, -0.25f, 0.22f, 0.35f);
        hm_rot(m, 0, -80.0f);
        hm_rot(m, 1, 90.0f);
        hm_rot(m, 2, 0.0f);
        hm_rot(m, 0, angle);
    }
}

/* the shake and push shared by the bow, the crossbow and the trident */
static void hh_charge_shake(HMat *m, float held, float power, float push)
{
    if (power > 0.1f) {
        float shake = hh_sin((held - 0.1f) * 1.3f) * (power - 0.1f);

        hm_translate(m, shake * 0.0f, shake * 0.004f, shake * 0.0f);
    }
    hm_translate(m, 0.0f, 0.0f, power * push);
    hm_scale(m, 1.0f, 1.0f, 1.0f + power * 0.2f);
}

/* renderPlayerArm: the pose of the arm model (the origin of the model part tree) */
static void hh_player_arm(HMat *m, int right, float inv_h, float attack)
{
    float invert = right ? 1.0f : -1.0f;
    float sq = (float)sqrt((double)attack);
    float xs = -0.3f * hh_sin(sq * HH_PI);
    float ys = 0.4f * hh_sin(sq * HH_TWO_PI);
    float zs = -0.4f * hh_sin(attack * HH_PI);
    float zr = hh_sin(attack * attack * HH_PI);
    float yr = hh_sin(sq * HH_PI);

    hm_translate(m, invert * (xs + 0.64000005f), ys + -0.6f + inv_h * -0.6f, zs + -0.71999997f);
    hm_rot(m, 1, invert * 45.0f);
    hm_rot(m, 1, invert * yr * 70.0f);
    hm_rot(m, 2, invert * zr * -20.0f);
    hm_translate(m, invert * -1.0f, 3.6f, 3.5f);
    hm_rot(m, 2, invert * 120.0f);
    hm_rot(m, 0, 200.0f);
    hm_rot(m, 1, invert * -135.0f);
    hm_translate(m, invert * 5.6f, 0.0f, 0.0f);
}

/* submitHandsWithItems + submitArmWithItem for one hand: the pose at which the item (or the
 * arm model, is_arm = 1) is submitted. Returns 0 when the hand draws nothing. Not ported:
 * maps (drawn as plain items), the spear use and stab animations (SpearAnimations), the
 * spyglass scope and the charged crossbow of a loaded bolt (see the README). */
static int hh_hand_pose(const HHandIn *in, int hand, HMat *out, int *is_arm)
{
    HMat m;
    int main = hand == 0, right = main ? in->right_main : !in->right_main, invert = right ? 1 : -1;
    float attack = in->attack_hand == hand ? in->attack : 0.0f;
    float inv_h = in->swap_scale[hand] * (1.0f - hh_lerp(in->partial, in->oh[hand], in->h[hand]));
    int using_hand = in->using_item && in->use_remaining > 0 && in->use_hand == hand;

    *is_arm = 0;
    if (!in->sel[hand]) return 0;
    hm_ident(&m);
    hm_rot(&m, 0, (in->view_x - in->x_bob) * 0.1f);
    hm_rot(&m, 1, (in->view_y - in->y_bob) * 0.1f);
    if (in->kind[hand] == HK_EMPTY) {
        if (!main) return 0;
        hh_player_arm(&m, right, inv_h, attack);
        *is_arm = 1;
    } else if (in->kind[hand] == HK_CROSSBOW) {
        hh_item_arm_transform(&m, invert, inv_h);
        if (using_hand) {
            float held = (float)in->use_dur[hand] - ((float)in->use_remaining - in->partial + 1.0f);
            float power = held / (float)in->charge_dur[hand];

            hm_translate(&m, (float)invert * -0.4785682f, -0.094387f, 0.05731531f);
            hm_rot(&m, 0, -11.935f);
            hm_rot(&m, 1, (float)invert * 65.3f);
            hm_rot(&m, 2, (float)invert * -9.785f);
            if (power > 1.0f) power = 1.0f;
            hh_charge_shake(&m, held, power, 0.04f);
            hm_rot(&m, 1, -(float)invert * 45.0f);
        } else {
            hh_swing_arm(&m, attack, invert);
        }
    } else if (using_hand) {
        int a = in->anim[hand];
        float held = (float)in->use_dur[hand] - ((float)in->use_remaining - in->partial + 1.0f);

        if (a != HUA_EAT && a != HUA_DRINK && a != HUA_SPEAR) hh_item_arm_transform(&m, invert, inv_h);
        switch (a) {
        case HUA_EAT:
        case HUA_DRINK:
            hh_eat_transform(&m, in->partial, invert, in->use_remaining, in->use_dur[hand]);
            hh_item_arm_transform(&m, invert, inv_h);
            break;
        case HUA_BLOCK:
            if (!in->shield[hand]) {
                hm_translate(&m, (float)invert * -0.14142136f, 0.08f, 0.14142136f);
                hm_rot(&m, 0, -102.25f);
                hm_rot(&m, 1, (float)invert * 13.365f);
                hm_rot(&m, 2, (float)invert * 78.05f);
            }
            break;
        case HUA_BOW: {
            float power = held / 20.0f;

            hm_translate(&m, (float)invert * -0.2785682f, 0.18344387f, 0.15731531f);
            hm_rot(&m, 0, -13.935f);
            hm_rot(&m, 1, (float)invert * 35.3f);
            hm_rot(&m, 2, (float)invert * -9.785f);
            power = (power * power + power * 2.0f) / 3.0f;
            if (power > 1.0f) power = 1.0f;
            hh_charge_shake(&m, held, power, 0.04f);
            hm_rot(&m, 1, -(float)invert * 45.0f);
            break;
        }
        case HUA_TRIDENT: {
            float power = held / 10.0f;

            hm_translate(&m, (float)invert * -0.5f, 0.7f, 0.1f);
            hm_rot(&m, 0, -55.0f);
            hm_rot(&m, 1, (float)invert * 35.3f);
            hm_rot(&m, 2, (float)invert * -9.785f);
            if (power > 1.0f) power = 1.0f;
            hh_charge_shake(&m, held, power, 0.2f);
            hm_rot(&m, 1, -(float)invert * 45.0f);
            break;
        }
        case HUA_BRUSH:
            hh_brush_transform(&m, in->partial, right, in->use_remaining);
            break;
        case HUA_BUNDLE:
            hh_swing_arm(&m, attack, invert);
            break;
        case HUA_SPEAR:
            hm_translate(&m, (float)invert * 0.56f, -0.52f, -0.72f);   /* SpearAnimations.firstPersonUse not ported */
            break;
        default: break;
        }
    } else if (in->spin) {
        hh_item_arm_transform(&m, invert, inv_h);
        hm_translate(&m, (float)invert * -0.4f, 0.8f, 0.3f);
        hm_rot(&m, 1, (float)invert * 65.0f);
        hm_rot(&m, 2, (float)invert * -85.0f);
    } else {
        hh_item_arm_transform(&m, invert, inv_h);
        if (in->attack_hand == hand) hh_swing_arm(&m, attack, invert);
    }
    *out = m;
    return 1;
}

/* ---- the animation state (FirstPersonHandsAndItems.tick, LivingEntity.SwingState) ---- */

typedef struct {
    int vis[2];                  /* item ids shown (0 empty) */
    float h[2], oh[2];           /* mainHandHeight / offHandHeight and their old values */
    int sw_active, sw_hand, sw_ticks, sw_dur;
    float sw_anim, sw_old;
    int swing_seen;
    int use_on, use_remaining, use_dur, use_item, use_anim;
    int use_cool;
    int force_attack;            /* dev: a pinned swing/use frame */
} HHands;

typedef struct {
    int item[2];                 /* the items the player holds now (0 empty) */
    float swap_scale;            /* Player.getItemSwapScale(1) */
    int swing_count;             /* mc_local_player_swing_count */
    int use_key;                 /* the use key is held and the use is possible */
    int use_anim, use_dur;       /* of the main hand item, from hh_classify_item */
} HHandsTick;

static void hh_swing_start(HHands *s, int hand)
{
    /* SwingState.startIfAble(hand, WHACK, 6) */
    if (s->sw_active && s->sw_ticks <= s->sw_dur / 2 && s->sw_ticks > 0) return;
    if (!s->sw_active || s->sw_hand != hand) { s->sw_old = 0.0f; s->sw_anim = 0.0f; }
    s->sw_active = 1;
    s->sw_hand = hand;
    s->sw_dur = 6;
    s->sw_ticks = 0;
}

/* SwingState.tick */
static void hh_swing_tick(HHands *s)
{
    s->sw_old = s->sw_anim;
    if (s->sw_active) {
        float a = (float)s->sw_ticks / (float)s->sw_dur;

        s->sw_anim = a < 1.0f ? a : 1.0f;
        if (s->sw_ticks++ > s->sw_dur) { s->sw_active = 0; s->sw_anim = 0.0f; }
    } else {
        s->sw_anim = 0.0f;
    }
}

static float hh_swing_value(const HHands *s, float partial)
{
    return s->sw_anim >= s->sw_old ? hh_lerp(partial, s->sw_old, s->sw_anim)
                                   : hh_lerp(partial, s->sw_old, s->sw_anim + 1.0f);
}

static void hh_tick(HHands *s, const HHandsTick *t)
{
    float target[2];
    int hand;

    if (s->swing_seen == -1) s->swing_seen = t->swing_count;
    if (t->swing_count != s->swing_seen) {
        s->swing_seen = t->swing_count;
        hh_swing_start(s, 0);
    }
    hh_swing_tick(s);
    s->oh[0] = s->h[0];
    s->oh[1] = s->h[1];
    target[0] = s->vis[0] != t->item[0] ? 0.0f : t->swap_scale * t->swap_scale * t->swap_scale;
    target[1] = s->vis[1] != t->item[1] ? 0.0f : 1.0f;
    for (hand = 0; hand < 2; hand++) {
        s->h[hand] += hh_clamp(target[hand] - s->h[hand], -0.4f, 0.4f);
        if (s->h[hand] < 0.1f) s->vis[hand] = t->item[hand];
    }
    /* the use of the main hand item: Minecraft.startUseItem, then LivingEntity.tickUsingItem */
    if (s->use_cool > 0) s->use_cool--;
    if (s->use_on) {
        if (!t->use_key || s->use_item != t->item[0]) {
            s->use_on = 0;
        } else if (--s->use_remaining <= 0) {
            s->use_on = 0;
            s->use_cool = 4;
        }
    } else if (t->use_key && t->use_anim != HUA_NONE && s->use_cool == 0 && s->vis[0] == t->item[0]) {
        s->use_on = 1;
        s->use_item = t->item[0];
        s->use_anim = t->use_anim;
        s->use_dur = t->use_dur;
        s->use_remaining = t->use_dur;
    }
}

/* ItemUseAnimation and use duration of an item by its registry name: the stack components
 * that carry them are not decoded by MEDIUM, so this is a table of the vanilla items. */
static int hh_classify_item(const char *key, int food, int *dur, int *shield, int *crossbow)
{
    static const char *const eat[] = {"apple", "bread", "beef", "porkchop", "chicken", "mutton",
        "rabbit", "cod", "salmon", "potato", "carrot", "beetroot", "melon_slice", "sweet_berries",
        "glow_berries", "cookie", "pumpkin_pie", "stew", "soup", "rotten_flesh", "spider_eye",
        "tropical_fish", "pufferfish", "chorus_fruit", "dried_kelp"};
    static const char *const always[] = {"golden_apple", "chorus_fruit", "suspicious_stew"};
    size_t i;

    *dur = 0; *shield = 0; *crossbow = 0;
    if (key == NULL) return HUA_NONE;
    if (strncmp(key, "minecraft:", 10) == 0) key += 10;
    if (strcmp(key, "shield") == 0) { *dur = 72000; *shield = 1; return HUA_BLOCK; }
    if (strcmp(key, "bow") == 0) { *dur = 72000; return HUA_BOW; }
    if (strcmp(key, "trident") == 0) { *dur = 72000; return HUA_TRIDENT; }
    if (strcmp(key, "brush") == 0) { *dur = 200; return HUA_BRUSH; }
    if (strcmp(key, "crossbow") == 0) { *dur = 72000; *crossbow = 1; return HUA_CROSSBOW; }
    if (strcmp(key, "potion") == 0 || strcmp(key, "milk_bucket") == 0) { *dur = 32; return HUA_DRINK; }
    if (strcmp(key, "honey_bottle") == 0) { *dur = 40; return HUA_DRINK; }
    if (strcmp(key, "dried_kelp") == 0 && food < 20) { *dur = 16; return HUA_EAT; }
    for (i = 0; i < sizeof(eat) / sizeof(eat[0]); i++) {
        if (strstr(key, eat[i]) != NULL && strstr(key, "seeds") == NULL && strstr(key, "block") == NULL &&
            strstr(key, "sword") == NULL && strstr(key, "bucket") == NULL && strstr(key, "bowl") == NULL) {
            size_t k;
            int ok = food < 20;

            for (k = 0; k < sizeof(always) / sizeof(always[0]); k++) {
                if (strstr(key, always[k]) != NULL) ok = 1;
            }
            if (!ok) return HUA_NONE;
            *dur = 32;
            return HUA_EAT;
        }
    }
    return HUA_NONE;
}

/* ---- the arm model (PlayerModel arm and sleeve cubes) ---- */

typedef struct {
    float p[4][3];
    float uv[4][2];
    float n[3];
    uint32_t tint;
    float depth;
} HhQuad;

#define HH_MAX_QUADS 600

/* ModelPart.Cube: six polygons from the texture offset, the corner and the size in model
 * pixels, grown on each side; fills the vertices in the order of the game. */
static int hh_cube(HhQuad *out, int n, int tu, int tv, float x, float y, float z, float w, float h,
    float d, float grow)
{
    float minx = x - grow, miny = y - grow, minz = z - grow, maxx = x + w + grow, maxy = y + h + grow,
        maxz = z + d + grow;
    float v[8][3] = {{minx, miny, minz}, {maxx, miny, minz}, {maxx, maxy, minz}, {minx, maxy, minz},
        {minx, miny, maxz}, {maxx, miny, maxz}, {maxx, maxy, maxz}, {minx, maxy, maxz}};
    float u1 = (float)tu + d, u2 = u1 + w, u22 = u2 + w, u3 = u2 + d, u4 = u3 + w;
    float v1 = (float)tv + d, v2 = v1 + h;
    /* polygon: vertex indices, U0 V0 U1 V1, normal */
    static const int idx[6][4] = {{5, 4, 0, 1}, {2, 3, 7, 6}, {0, 4, 7, 3}, {1, 0, 3, 2}, {5, 1, 2, 6},
        {4, 5, 6, 7}};
    static const float nrm[6][3] = {{0, -1, 0}, {0, 1, 0}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}, {0, 0, 1}};
    float tex[6][4];
    int f, k, c;

    tex[0][0] = u1; tex[0][1] = (float)tv; tex[0][2] = u2; tex[0][3] = v1;
    tex[1][0] = u2; tex[1][1] = v1; tex[1][2] = u22; tex[1][3] = (float)tv;
    tex[2][0] = (float)tu; tex[2][1] = v1; tex[2][2] = u1; tex[2][3] = v2;
    tex[3][0] = u1; tex[3][1] = v1; tex[3][2] = u2; tex[3][3] = v2;
    tex[4][0] = u2; tex[4][1] = v1; tex[4][2] = u3; tex[4][3] = v2;
    tex[5][0] = u3; tex[5][1] = v1; tex[5][2] = u4; tex[5][3] = v2;
    for (f = 0; f < 6 && n < HH_MAX_QUADS; f++) {
        HhQuad *q = &out[n++];

        for (k = 0; k < 4; k++) {
            for (c = 0; c < 3; c++) q->p[k][c] = v[idx[f][k]][c] / 16.0f;
        }
        q->uv[0][0] = tex[f][2] / 64.0f; q->uv[0][1] = tex[f][1] / 64.0f;
        q->uv[1][0] = tex[f][0] / 64.0f; q->uv[1][1] = tex[f][1] / 64.0f;
        q->uv[2][0] = tex[f][0] / 64.0f; q->uv[2][1] = tex[f][3] / 64.0f;
        q->uv[3][0] = tex[f][2] / 64.0f; q->uv[3][1] = tex[f][3] / 64.0f;
        for (c = 0; c < 3; c++) q->n[c] = nrm[f][c];
        q->tint = 0xFFFFFFU;
    }
    return n;
}

/* The arm and its sleeve as the model part tree: pivot (-5 2 0) / (5 2 0), zRot +-0.1 */
static int hh_arm_cubes(HhQuad *out, int right, int slim)
{
    int n = 0, first;
    float w = slim ? 3.0f : 4.0f;
    float x = right ? (slim ? -2.0f : -3.0f) : -1.0f;
    HMat m;
    float zr = right ? 0.1f : -0.1f, c = cosf(zr), s = sinf(zr);
    int i, k;

    n = hh_cube(out, n, right ? 40 : 32, right ? 16 : 48, x, -2.0f, -2.0f, w, 12.0f, 4.0f, 0.0f);
    n = hh_cube(out, n, right ? 40 : 48, right ? 32 : 48, x, -2.0f, -2.0f, w, 12.0f, 4.0f, 0.25f);
    first = 0;
    /* ModelPart.translateAndRotate: translate(pivot / 16), then rotationZYX */
    hm_ident(&m);
    hm_translate(&m, (right ? -5.0f : 5.0f) / 16.0f, 2.0f / 16.0f, 0.0f);
    m.m[0] = c; m.m[1] = s; m.m[4] = -s; m.m[5] = c;
    for (i = first; i < n; i++) {
        float nn[3];

        for (k = 0; k < 4; k++) {
            float t[3];

            hm_apply(&m, out[i].p[k], t);
            memcpy(out[i].p[k], t, sizeof(t));
        }
        nn[0] = c * out[i].n[0] - s * out[i].n[1];
        nn[1] = s * out[i].n[0] + c * out[i].n[1];
        nn[2] = out[i].n[2];
        memcpy(out[i].n, nn, sizeof(nn));
    }
    return n;
}

typedef struct {
    int gw, gh;                  /* GUI size the vertices are written in */
    float aspect;
    float light;                 /* lightmap brightness 0..1 */
    float warm;                  /* block light warmth 0..1 */
    float rgb[3];                /* the lightmap colour (the sky region); used when has_rgb */
    int has_rgb;
    float dir[2][3];             /* the two diffuse lights in camera space */
    const char *skin;            /* textures/entity/player/{wide,slim}/NAME */
    int slim;
} HHandsView;

/* Projects the quads (camera space, the hand projection: fov 70, near 0.05), culls the back
 * faces, lights them like entities (Lighting.java two lights + the lightmap) and emits them
 * far to near into the HUD batch. Painter order replaces the depth buffer the game clears
 * for the hand pass. */
static void hh_emit(HhQuad *q, int n, const HHandsView *v)
{
    int idx[HH_MAX_QUADS], i, k, c;
    float th = tanf(35.0f * 0.017453292f);

    for (i = 0; i < n; i++) {
        float cen[3] = {0, 0, 0}, nn[3], len;

        idx[i] = i;
        for (k = 0; k < 4; k++) for (c = 0; c < 3; c++) cen[c] += q[i].p[k][c] * 0.25f;
        len = sqrtf(q[i].n[0] * q[i].n[0] + q[i].n[1] * q[i].n[1] + q[i].n[2] * q[i].n[2]);
        for (c = 0; c < 3; c++) nn[c] = len > 0.0f ? q[i].n[c] / len : 0.0f;
        /* facing: normal against the direction to the eye (the origin) */
        if (nn[0] * -cen[0] + nn[1] * -cen[1] + nn[2] * -cen[2] <= 0.0f) { q[i].depth = 1e9f; continue; }
        q[i].depth = -cen[2];
        for (c = 0; c < 3; c++) q[i].n[c] = nn[c];
    }
    for (;;) {                   /* insertion sort, farthest first (n is small) */
        int swapped = 0;

        for (i = 0; i + 1 < n; i++) {
            if (q[idx[i]].depth < q[idx[i + 1]].depth) {
                int t = idx[i]; idx[i] = idx[i + 1]; idx[i + 1] = t; swapped = 1;
            }
        }
        if (!swapped) break;
    }
    for (i = 0; i < n; i++) {
        const HhQuad *a = &q[idx[i]];
        float shade, tint[3], ext = 0.0f;
        int ok = a->depth < 1e8f, div, si, ti, behind = 0;
        uint32_t col;

        if (!ok) continue;
        for (k = 0; k < 4; k++) {
            float z = -a->p[k][2], x, y;

            if (z < 0.05f) { behind = 1; continue; }
            x = a->p[k][0] / (z * th * v->aspect) * 0.5f * (float)v->gw;
            y = a->p[k][1] / (z * th) * 0.5f * (float)v->gh;
            if (fabsf(x) > ext) ext = fabsf(x);
            if (fabsf(y) > ext) ext = fabsf(y);
        }
        shade = hud_diffuse(a->n, v->dir[0], v->dir[1]) * v->light;
        for (c = 0; c < 3; c++) tint[c] = (float)((a->tint >> (16 - 8 * c)) & 255U) * shade;
        if (v->has_rgb) {
            for (c = 0; c < 3; c++) tint[c] *= v->rgb[c];
        } else {
            tint[1] *= 1.0f - 0.15f * v->warm; tint[2] *= 1.0f - 0.35f * v->warm;
        }
        col = 0xFF000000U | ((uint32_t)(tint[0] > 255.0f ? 255.0f : tint[0]) << 16) |
            ((uint32_t)(tint[1] > 255.0f ? 255.0f : tint[1]) << 8) |
            (uint32_t)(tint[2] > 255.0f ? 255.0f : tint[2]);
        /* the batch interpolates texture coordinates in screen space: a large quad is cut
         * into cells so that the perspective error stays below a texel */
        div = behind ? 8 : (int)ceilf(ext / 12.0f);
        if (div < 1) div = 1;
        if (div > 12) div = 12;
        for (ti = 0; ti < div; ti++) {
            for (si = 0; si < div; si++) {
                float cell[8][5], out[8][5];
                int m = 0, j, nin = 4;
                float s0 = (float)si / (float)div, s1 = (float)(si + 1) / (float)div;
                float t0 = (float)ti / (float)div, t1 = (float)(ti + 1) / (float)div;
                const float ss[4] = {s0, s1, s1, s0}, tt[4] = {t0, t0, t1, t1};

                for (j = 0; j < 4; j++) {
                    float u = ss[j], w = tt[j];

                    for (c = 0; c < 3; c++) {
                        float lo = a->p[0][c] + (a->p[1][c] - a->p[0][c]) * u;
                        float hi = a->p[3][c] + (a->p[2][c] - a->p[3][c]) * u;

                        cell[j][c] = lo + (hi - lo) * w;
                    }
                    for (c = 0; c < 2; c++) {
                        float lo = a->uv[0][c] + (a->uv[1][c] - a->uv[0][c]) * u;
                        float hi = a->uv[3][c] + (a->uv[2][c] - a->uv[3][c]) * u;

                        cell[j][3 + c] = lo + (hi - lo) * w;
                    }
                }
                /* clip against the near plane z = -0.05 (Sutherland-Hodgman) */
                for (j = 0; j < nin; j++) {
                    const float *p0 = cell[j], *p1 = cell[(j + 1) % nin];
                    int in0 = -p0[2] >= 0.05f, in1 = -p1[2] >= 0.05f;

                    if (in0) { memcpy(out[m++], p0, sizeof(out[0])); }
                    if (in0 != in1) {
                        float t = (-0.05f - p0[2]) / (p1[2] - p0[2]);

                        for (c = 0; c < 5; c++) out[m][c] = p0[c] + (p1[c] - p0[c]) * t;
                        m++;
                    }
                }
                if (m < 3) continue;
                for (j = 0; j < m; j++) {
                    float z = -out[j][2];

                    out[j][0] = (out[j][0] / (z * th * v->aspect) * 0.5f + 0.5f) * (float)v->gw;
                    out[j][1] = (0.5f - out[j][1] / (z * th) * 0.5f) * (float)v->gh;
                }
                {
                    int first = 1, kk = 1;

                    /* a fan of quads: (0 1 2 3), (0 3 4 5), ...; a short last quad repeats its corner */
                    while (kk + 1 < m) {
                        int q2 = kk + 1, q3 = kk + 2 < m ? kk + 2 : kk + 1, vi[4], e;

                        vi[0] = 0; vi[1] = kk; vi[2] = q2; vi[3] = q3;
                        for (e = 0; e < 4; e++) {
                            hud_vert(out[vi[e]][0], out[vi[e]][1], 0.0f, out[vi[e]][3], out[vi[e]][4], col);
                        }
                        kk += 2;
                        first = 0;
                    }
                    (void)first;
                }
            }
        }
    }
}

/* the camera-space light directions of the world lights (yaw, pitch in degrees) */
static void hh_light_dirs(float yaw_deg, float pitch_deg, float out[2][3])
{
    static const float L[2][3] = {{0.2f, 1.0f, -0.7f}, {-0.2f, 1.0f, 0.7f}};
    float y = yaw_deg * 0.017453292f, p = pitch_deg * 0.017453292f;
    float f[3] = {-sinf(y) * cosf(p), -sinf(p), cosf(y) * cosf(p)};
    float r[3] = {-cosf(y), 0.0f, -sinf(y)};
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    int i;

    for (i = 0; i < 2; i++) {
        out[i][0] = L[i][0] * r[0] + L[i][1] * r[1] + L[i][2] * r[2];
        out[i][1] = L[i][0] * u[0] + L[i][1] * u[1] + L[i][2] * u[2];
        out[i][2] = -(L[i][0] * f[0] + L[i][1] * f[1] + L[i][2] * f[2]);
    }
}

/* The textured quads of the held item in camera space for a hand pose */
static int hh_item_quads(HhQuad *out, const HItemMesh *mesh, const HMat *pose, int left)
{
    int n = 0, pi, qi, k, c;

    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];
        HDisp d = part->disp[left && part->disp[HD_FP_LEFT].present ? HD_FP_LEFT : HD_FP_RIGHT];

        if (left) { d.tr[0] = -d.tr[0]; d.rot[1] = -d.rot[1]; d.rot[2] = -d.rot[2]; }
        for (qi = 0; qi < part->nq && n < HH_MAX_QUADS; qi++) {
            const Quad *q = &part->q[qi];
            HhQuad *o = &out[n++];
            float e1[3], e2[3];

            for (k = 0; k < 4; k++) {
                float t[3];

                hud_display_point(&d, q->p[k], t);
                hm_apply(pose, t, o->p[k]);
                o->uv[k][0] = q->uv[k][0];
                o->uv[k][1] = q->uv[k][1];
            }
            for (c = 0; c < 3; c++) { e1[c] = o->p[1][c] - o->p[0][c]; e2[c] = o->p[2][c] - o->p[1][c]; }
            o->n[0] = e1[1] * e2[2] - e1[2] * e2[1];
            o->n[1] = e1[2] * e2[0] - e1[0] * e2[2];
            o->n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            o->tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
        }
    }
    return n;
}


/* Draws the hands (the item or the arm model of each) into the HUD batch. */
static void hh_draw(const HHandIn *in, const int item_id[2], const HHandsView *v)
{
    static HhQuad quads[HH_MAX_QUADS];
    int hand;

    for (hand = 0; hand < 2; hand++) {
        HMat pose;
        int is_arm, n = 0, left = hand == 0 ? !in->right_main : in->right_main, i, k, c;

        if (!hh_hand_pose(in, hand, &pose, &is_arm)) continue;
        if (is_arm) {
            char name[96];
            Sprite *sp;

            n = hh_arm_cubes(quads, !left, v->slim);
            snprintf(name, sizeof(name), "entity/player/%s/%s", v->slim ? "slim" : "wide", v->skin);
            sp = get_sprite(hud_mesher, name);
            for (i = 0; i < n; i++) {
                float nn[3];

                for (k = 0; k < 4; k++) {
                    float t[3];

                    hm_apply(&pose, quads[i].p[k], t);
                    memcpy(quads[i].p[k], t, sizeof(t));
                    quads[i].uv[k][0] = sp->u0 + quads[i].uv[k][0] * (sp->u1 - sp->u0);
                    quads[i].uv[k][1] = sp->v0 + quads[i].uv[k][1] * (sp->v1 - sp->v0);
                }
                for (c = 0; c < 3; c++) {
                    nn[c] = pose.m[c] * quads[i].n[0] + pose.m[4 + c] * quads[i].n[1] + pose.m[8 + c] * quads[i].n[2];
                }
                memcpy(quads[i].n, nn, sizeof(nn));
            }
        } else {
            const HItemMesh *mesh = item_id[hand] > 0 ?
                hud_item_cached(hud_mesher, item_id[hand], left ? HC_FP_LEFT : HC_FP_RIGHT) : NULL;

            if (mesh == NULL) continue;
            n = hh_item_quads(quads, mesh, &pose, left);
        }
        hh_emit(quads, n, v);
    }
}

/* ===== HUD HANDS END ===== */

/* ===== HUD CHAT BEGIN ===== */
/* Chat, pause menu and player list: the text component decoder (network NBT),
 * styled text with vanilla widths, word wrapping, ChatComponent (the log, the
 * ten second fade, scrolling), the chat edit box, PauseScreen buttons and
 * PlayerTabOverlay. Pure C like the HUD region so tests/high_chat_test.c runs
 * without Metal. Everything is in GUI pixels and writes into the current
 * hud_batch. Ports of ChatComponent, ChatScreen, EditBox, PauseScreen,
 * PlayerTabOverlay, Hud.extractOverlayMessage and StringSplitter.splitLines. */

#define HC_BOLD 1U
#define HC_ITALIC 2U
#define HC_UNDERLINE 4U
#define HC_STRIKE 8U
#define HC_OBFUSCATED 16U
#define HC_ALLFLAGS 31U
#define HC_NOCOLOR 0xFFFFFFFFU
#define HC_UNUSED __attribute__((unused))

typedef struct { int start, len; uint32_t color; uint8_t fl; } HcSpan;
typedef struct { char *s; int len, cap; HcSpan *sp; int nsp, capsp; } HcText;
typedef struct { uint32_t color; uint8_t set, val; } HcStyle;   /* Style: colour and tri-state flags */

static const uint32_t HC_COLORS[16] = {
    0x000000U, 0x0000AAU, 0x00AA00U, 0x00AAAAU, 0xAA0000U, 0xAA00AAU, 0xFFAA00U, 0xAAAAAAU,
    0x555555U, 0x5555FFU, 0x55FF55U, 0x55FFFFU, 0xFF5555U, 0xFF55FFU, 0xFFFF55U, 0xFFFFFFU
};
static const char *const HC_COLOR_NAMES[16] = {
    "black", "dark_blue", "dark_green", "dark_aqua", "dark_red", "dark_purple", "gold", "gray",
    "dark_gray", "blue", "green", "aqua", "red", "light_purple", "yellow", "white"
};

static const char *(*hc_lang_override)(const char *key);

static const char *hc_lang(const char *key)
{
    return hc_lang_override != NULL ? hc_lang_override(key) : hud_lang_get(key);
}

static HcStyle hc_style_none(void)
{
    HcStyle s;

    s.color = HC_NOCOLOR; s.set = 0; s.val = 0;
    return s;
}

/* Style.applyTo: the child's own fields win over the parent's. */
static HcStyle hc_style_merge(HcStyle p, HcStyle c)
{
    HcStyle r;

    r.color = c.color != HC_NOCOLOR ? c.color : p.color;
    r.set = (uint8_t)(p.set | c.set);
    r.val = (uint8_t)((p.val & (uint8_t)~c.set) | (c.val & c.set));
    return r;
}

static void hc_text_free(HcText *t)
{
    free(t->s);
    free(t->sp);
    memset(t, 0, sizeof(*t));
}

static void hc_text_put(HcText *t, const char *s, int n, uint32_t color, uint8_t fl)
{
    if (n <= 0) return;
    if (t->len + n + 1 > t->cap) {
        int cap = t->cap > 0 ? t->cap : 64;
        char *g;

        while (cap < t->len + n + 1) cap *= 2;
        g = realloc(t->s, (size_t)cap);
        if (g == NULL) return;
        t->s = g;
        t->cap = cap;
    }
    if (t->nsp > 0 && t->sp[t->nsp - 1].color == color && t->sp[t->nsp - 1].fl == fl &&
            t->sp[t->nsp - 1].start + t->sp[t->nsp - 1].len == t->len) {
        t->sp[t->nsp - 1].len += n;
    } else {
        if (t->nsp == t->capsp) {
            int cap = t->capsp > 0 ? t->capsp * 2 : 8;
            HcSpan *g = realloc(t->sp, (size_t)cap * sizeof(HcSpan));

            if (g == NULL) return;
            t->sp = g;
            t->capsp = cap;
        }
        t->sp[t->nsp].start = t->len;
        t->sp[t->nsp].len = n;
        t->sp[t->nsp].color = color;
        t->sp[t->nsp].fl = fl;
        t->nsp++;
    }
    memcpy(t->s + t->len, s, (size_t)n);
    t->len += n;
    t->s[t->len] = '\0';
}

/* A literal run in a style; "section sign + code" sequences change the style as
 * StringDecomposer.iterateFormatted does (a colour resets the flags, r resets all). */
static void hc_add_literal(HcText *t, const char *s, int n, HcStyle st)
{
    int i = 0, from = 0;
    HcStyle cur = st;

    while (i < n) {
        if ((unsigned char)s[i] == 0xC2U && i + 1 < n && (unsigned char)s[i + 1] == 0xA7U) {
            int code, k;

            hc_text_put(t, s + from, i - from, cur.color, (uint8_t)(cur.val & cur.set));
            if (i + 2 >= n) { from = n; i = n; break; }
            code = tolower((unsigned char)s[i + 2]);
            for (k = 0; k < 16; k++) {
                if (code == "0123456789abcdef"[k]) {
                    cur.color = HC_COLORS[k]; cur.set = HC_ALLFLAGS; cur.val = 0;
                }
            }
            if (code == 'r') { cur.color = HC_NOCOLOR; cur.set = HC_ALLFLAGS; cur.val = 0; }
            else if (code == 'k') { cur.set |= HC_OBFUSCATED; cur.val |= HC_OBFUSCATED; }
            else if (code == 'l') { cur.set |= HC_BOLD; cur.val |= HC_BOLD; }
            else if (code == 'm') { cur.set |= HC_STRIKE; cur.val |= HC_STRIKE; }
            else if (code == 'n') { cur.set |= HC_UNDERLINE; cur.val |= HC_UNDERLINE; }
            else if (code == 'o') { cur.set |= HC_ITALIC; cur.val |= HC_ITALIC; }
            i += 3;
            from = i;
            continue;
        }
        i++;
    }
    hc_text_put(t, s + from, n - from, cur.color, (uint8_t)(cur.val & cur.set));
}

/* ---- network NBT ---- */

typedef struct HcNbt {
    int type;
    char *name;
    char *str;
    double num;
    struct HcNbt *kid;
    int nkid;
} HcNbt;

typedef struct { const uint8_t *p, *end; int bad; } HcRd;

static uint32_t hc_rd(HcRd *r, int n)
{
    uint32_t v = 0;
    int i;

    if (r->end - r->p < n) { r->bad = 1; r->p = r->end; return 0; }
    for (i = 0; i < n; i++) v = (v << 8) | r->p[i];
    r->p += n;
    return v;
}

static uint64_t hc_rd64(HcRd *r)
{
    uint64_t hi = hc_rd(r, 4), lo = hc_rd(r, 4);

    return (hi << 32) | lo;
}

static void hc_nbt_free(HcNbt *n)
{
    int i;

    for (i = 0; i < n->nkid; i++) hc_nbt_free(&n->kid[i]);
    free(n->kid);
    free(n->name);
    free(n->str);
    memset(n, 0, sizeof(*n));
}

static char *hc_rd_string(HcRd *r)
{
    uint32_t len = hc_rd(r, 2);
    char *s;

    if (r->bad || (size_t)(r->end - r->p) < len) { r->bad = 1; return NULL; }
    s = malloc((size_t)len + 1U);
    if (s == NULL) { r->bad = 1; return NULL; }
    memcpy(s, r->p, len);
    s[len] = '\0';
    r->p += len;
    return s;
}

static int hc_nbt_payload(HcRd *r, int type, HcNbt *n, int depth)
{
    n->type = type;
    if (depth > 48 || r->bad) return 0;
    switch (type) {
    case 1: n->num = (double)(int8_t)hc_rd(r, 1); break;
    case 2: n->num = (double)(int16_t)hc_rd(r, 2); break;
    case 3: n->num = (double)(int32_t)hc_rd(r, 4); break;
    case 4: n->num = (double)(int64_t)hc_rd64(r); break;
    case 5: {
        uint32_t u = hc_rd(r, 4);
        float f;

        memcpy(&f, &u, sizeof(f));
        n->num = (double)f;
        break;
    }
    case 6: {
        uint64_t u = hc_rd64(r);
        double d;

        memcpy(&d, &u, sizeof(d));
        n->num = d;
        break;
    }
    case 7: case 11: case 12: {
        uint32_t cnt = hc_rd(r, 4);
        size_t bytes = (size_t)cnt * (type == 7 ? 1U : type == 11 ? 4U : 8U);

        if (r->bad || (size_t)(r->end - r->p) < bytes) { r->bad = 1; return 0; }
        r->p += bytes;
        break;
    }
    case 8:
        n->str = hc_rd_string(r);
        break;
    case 9: {
        int et = (int)hc_rd(r, 1);
        uint32_t cnt = hc_rd(r, 4);
        uint32_t i;

        if (r->bad || cnt > (uint32_t)(r->end - r->p) + 1U) { r->bad = 1; return 0; }
        if (cnt == 0U) break;
        if (et == 0) { r->bad = 1; return 0; }
        n->kid = calloc(cnt, sizeof(HcNbt));
        if (n->kid == NULL) { r->bad = 1; return 0; }
        for (i = 0; i < cnt; i++) {
            n->nkid = (int)i + 1;
            if (!hc_nbt_payload(r, et, &n->kid[i], depth + 1)) return 0;
        }
        break;
    }
    case 10: {
        int cap = 0;

        for (;;) {
            int kt = (int)hc_rd(r, 1);
            char *name;

            if (r->bad) return 0;
            if (kt == 0) break;
            name = hc_rd_string(r);
            if (name == NULL) return 0;
            if (n->nkid == cap) {
                int ncap = cap > 0 ? cap * 2 : 8;
                HcNbt *g = realloc(n->kid, (size_t)ncap * sizeof(HcNbt));

                if (g == NULL) { free(name); r->bad = 1; return 0; }
                n->kid = g;
                cap = ncap;
            }
            memset(&n->kid[n->nkid], 0, sizeof(HcNbt));
            n->kid[n->nkid].name = name;
            n->nkid++;
            if (!hc_nbt_payload(r, kt, &n->kid[n->nkid - 1], depth + 1)) return 0;
        }
        break;
    }
    default:
        r->bad = 1;
        return 0;
    }
    return !r->bad;
}

/* An anonymous network NBT value (type byte, no name), as the 26.x text components
 * are sent. 1 on success; on failure the partial tree is freed. */
static int hc_nbt_parse(const uint8_t *p, size_t size, HcNbt *out, size_t *used)
{
    HcRd r;
    int type;

    memset(out, 0, sizeof(*out));
    r.p = p; r.end = p + size; r.bad = 0;
    type = (int)hc_rd(&r, 1);
    if (r.bad || type == 0 || !hc_nbt_payload(&r, type, out, 0)) {
        hc_nbt_free(out);
        return 0;
    }
    if (used != NULL) *used = (size_t)(r.p - p);
    return 1;
}

static const HcNbt *hc_nbt_get(const HcNbt *c, const char *key)
{
    int i;

    if (c == NULL || c->type != 10) return NULL;
    for (i = 0; i < c->nkid; i++) {
        if (c->kid[i].name != NULL && strcmp(c->kid[i].name, key) == 0) return &c->kid[i];
    }
    return NULL;
}

/* ---- text components ---- */

static uint32_t hc_color_by_name(const char *s)
{
    int i;

    if (s == NULL) return HC_NOCOLOR;
    if (s[0] == '#' && strlen(s) == 7U) {
        char *end = NULL;
        unsigned long v = strtoul(s + 1, &end, 16);

        return end != NULL && *end == '\0' ? (uint32_t)v & 0xFFFFFFU : HC_NOCOLOR;
    }
    for (i = 0; i < 16; i++) if (strcmp(s, HC_COLOR_NAMES[i]) == 0) return HC_COLORS[i];
    return HC_NOCOLOR;
}

static HcStyle hc_comp_style(const HcNbt *c)
{
    static const char *const keys[5] = {"bold", "italic", "underlined", "strikethrough", "obfuscated"};
    HcStyle s = hc_style_none();
    const HcNbt *col;
    int i;

    if (c == NULL || c->type != 10) return s;
    col = hc_nbt_get(c, "color");
    if (col != NULL && col->type == 8) s.color = hc_color_by_name(col->str);
    for (i = 0; i < 5; i++) {
        const HcNbt *f = hc_nbt_get(c, keys[i]);

        if (f != NULL && f->type == 1) {
            s.set |= (uint8_t)(1U << i);
            if (f->num != 0.0) s.val |= (uint8_t)(1U << i);
        }
    }
    return s;
}

static void hc_comp_append(HcText *t, const HcNbt *c, HcStyle inh, int depth);

static void hc_add_number(HcText *t, const HcNbt *c, HcStyle st)
{
    char buf[48];

    if (c->type >= 5) snprintf(buf, sizeof(buf), "%g", c->num);
    else snprintf(buf, sizeof(buf), "%lld", (long long)c->num);
    hc_add_literal(t, buf, (int)strlen(buf), st);
}

/* TranslatableContents: the language string with %s, %d, %1$s and %% filled from "with". */
static void hc_translate(HcText *t, const char *key, const char *fallback, const HcNbt *with,
    HcStyle st, int depth)
{
    const char *fmt = hc_lang(key), *p, *lit;
    int next = 0, nargs = with != NULL && with->type == 9 ? with->nkid : 0;

    if (fmt == NULL) fmt = fallback != NULL ? fallback : key;
    p = lit = fmt;
    while (*p != '\0') {
        int idx;
        const char *q;

        if (*p != '%') { p++; continue; }
        hc_add_literal(t, lit, (int)(p - lit), st);
        p++;
        if (*p == '%') { hc_add_literal(t, "%", 1, st); p++; lit = p; continue; }
        idx = next;
        q = p;
        if (*q >= '0' && *q <= '9') {
            int v = 0;

            while (*q >= '0' && *q <= '9') { v = v * 10 + (*q - '0'); q++; }
            if (*q == '$') { idx = v - 1; p = q + 1; } else { lit = p - 1; continue; }
        } else {
            next++;
        }
        if (*p == 's' || *p == 'd') {
            if (idx >= 0 && idx < nargs) hc_comp_append(t, &with->kid[idx], st, depth + 1);
            p++;
        } else if (*p != '\0') {
            p++;
        }
        lit = p;
    }
    hc_add_literal(t, lit, (int)(p - lit), st);
}

/* Appends one component (a string tag, a compound or a list) with the style it inherits. */
static void hc_comp_append(HcText *t, const HcNbt *c, HcStyle inh, int depth)
{
    HcStyle st;
    const HcNbt *v, *extra;
    int i;

    if (c == NULL || depth > 40) return;
    if (c->type == 8) { if (c->str != NULL) hc_add_literal(t, c->str, (int)strlen(c->str), inh); return; }
    if (c->type >= 1 && c->type <= 6) { hc_add_number(t, c, inh); return; }
    if (c->type == 9) {
        /* a list: the first element with the others appended as its siblings */
        HcStyle first;

        if (c->nkid == 0) return;
        first = hc_style_merge(inh, hc_comp_style(&c->kid[0]));
        hc_comp_append(t, &c->kid[0], inh, depth + 1);
        for (i = 1; i < c->nkid; i++) hc_comp_append(t, &c->kid[i], first, depth + 1);
        return;
    }
    if (c->type != 10) return;
    st = hc_style_merge(inh, hc_comp_style(c));
    v = hc_nbt_get(c, "");
    if (v != NULL && c->nkid == 1) {
        /* a primitive inside a mixed list is wrapped as { "": value } (ComponentSerialization) */
        hc_comp_append(t, v, inh, depth + 1);
        return;
    }
    v = hc_nbt_get(c, "text");
    if (v != NULL) {
        if (v->type == 8) { if (v->str != NULL) hc_add_literal(t, v->str, (int)strlen(v->str), st); }
        else if (v->type >= 1 && v->type <= 6) hc_add_number(t, v, st);
    } else if ((v = hc_nbt_get(c, "translate")) != NULL && v->type == 8 && v->str != NULL) {
        const HcNbt *fb = hc_nbt_get(c, "fallback");

        hc_translate(t, v->str, fb != NULL && fb->type == 8 ? fb->str : NULL, hc_nbt_get(c, "with"), st, depth);
    } else if ((v = hc_nbt_get(c, "keybind")) != NULL && v->type == 8 && v->str != NULL) {
        const char *name = hc_lang(v->str);

        hc_add_literal(t, name != NULL ? name : v->str, (int)strlen(name != NULL ? name : v->str), st);
    } else if ((v = hc_nbt_get(c, "selector")) != NULL && v->type == 8 && v->str != NULL) {
        hc_add_literal(t, v->str, (int)strlen(v->str), st);
    }
    extra = hc_nbt_get(c, "extra");
    if (extra != NULL && extra->type == 9) {
        for (i = 0; i < extra->nkid; i++) hc_comp_append(t, &extra->kid[i], st, depth + 1);
    }
}

/* Decodes a network NBT text component; used (optional) gets the bytes it took, so that two
 * components in a row (header and footer of the player list) can be read. 0 when the bytes
 * are not a component. */
static int hc_component_decode(const uint8_t *p, size_t size, HcText *out, size_t *used)
{
    HcNbt n;

    memset(out, 0, sizeof(*out));
    if (!hc_nbt_parse(p, size, &n, used)) return 0;
    hc_comp_append(out, &n, hc_style_none(), 0);
    hc_nbt_free(&n);
    return 1;
}

/* A plain string (with legacy section sign codes) as a text. */
static void hc_text_plain_set(HcText *t, const char *s, HcStyle st)
{
    memset(t, 0, sizeof(*t));
    hc_add_literal(t, s, (int)strlen(s), st);
}

/* ---- widths and wrapping ---- */

static int hc_char_adv(int c, uint8_t fl)
{
    return hud_glyph_advance(c) + ((fl & HC_BOLD) != 0U ? 1 : 0);
}

static const HcSpan *hc_span_at(const HcText *t, int byte)
{
    int i;

    for (i = 0; i < t->nsp; i++) {
        if (byte >= t->sp[i].start && byte < t->sp[i].start + t->sp[i].len) return &t->sp[i];
    }
    return NULL;
}

static int hc_text_width_range(const HcText *t, int from, int to)
{
    int w = 0, i = from;

    hud_font_init();
    while (i < to) {
        const char *p = t->s + i;
        const HcSpan *sp = hc_span_at(t, i);
        int c = hud_next_char(&p);

        w += hc_char_adv(c, sp != NULL ? sp->fl : 0U);
        i = (int)(p - t->s);
    }
    return w;
}

/* Font.width(Component) */
static int hc_text_width(const HcText *t)
{
    return t->s != NULL ? hc_text_width_range(t, 0, t->len) : 0;
}

/* The bytes [a, b) of t as a new text, with an optional leading plain space. */
static void hc_text_sub(const HcText *t, int a, int b, int indent, HcText *out)
{
    int i;

    memset(out, 0, sizeof(*out));
    if (indent) hc_text_put(out, " ", 1, HC_NOCOLOR, 0U);
    for (i = 0; i < t->nsp; i++) {
        int s0 = t->sp[i].start > a ? t->sp[i].start : a;
        int s1 = t->sp[i].start + t->sp[i].len < b ? t->sp[i].start + t->sp[i].len : b;

        if (s1 > s0) hc_text_put(out, t->s + s0, s1 - s0, t->sp[i].color, t->sp[i].fl);
    }
}

typedef struct { HcText *line; int n, cap; } HcLines;

static void hc_lines_free(HcLines *l)
{
    int i;

    for (i = 0; i < l->n; i++) hc_text_free(&l->line[i]);
    free(l->line);
    memset(l, 0, sizeof(*l));
}

static void hc_lines_add(HcLines *l, HcText line)
{
    if (l->n == l->cap) {
        int cap = l->cap > 0 ? l->cap * 2 : 8;
        HcText *g = realloc(l->line, (size_t)cap * sizeof(HcText));

        if (g == NULL) { hc_text_free(&line); return; }
        l->line = g;
        l->cap = cap;
    }
    l->line[l->n++] = line;
}

/* StringSplitter.splitLines: breaks at the last space before the width is exceeded (or
 * in the word when there is none) and at newlines. indent adds the space that
 * ComponentRenderUtils.wrapComponents puts before a wrapped line (chat). A text with no
 * lines gives one empty line. */
static void hc_wrap(const HcText *t, int maxw, int indent, HcLines *out)
{
    int start = 0, wrapped = 0, force_nl = 0, len = t->s != NULL ? t->len : 0;
    HcText line;

    memset(out, 0, sizeof(*out));
    if (maxw < 1) maxw = 1;
    hud_font_init();
    while (start < len) {
        int i = start, w = 0, last_space = -1, had_nz = 0, brk = -1;

        while (i < len) {
            const char *p = t->s + i;
            const HcSpan *sp = hc_span_at(t, i);
            int c = hud_next_char(&p), adv, next = (int)(p - t->s);

            if (c == '\n') { brk = i; break; }
            if (c == ' ') last_space = i;
            adv = hc_char_adv(c, sp != NULL ? sp->fl : 0U);
            w += adv;
            if (!had_nz || !(w > maxw)) {
                if (adv != 0) had_nz = 1;
                i = next;
                continue;
            }
            brk = last_space != -1 ? last_space : i;
            break;
        }
        if (brk < 0) break;
        {
            char tail = t->s[brk];
            int skip = (tail == '\n' || tail == ' ') ? 1 : 0;

            hc_text_sub(t, start, brk, wrapped && indent, &line);
            hc_lines_add(out, line);
            wrapped = tail != '\n';
            force_nl = tail == '\n';
            start = brk + skip;
        }
    }
    if (start < len) {
        hc_text_sub(t, start, len, wrapped && indent, &line);
        hc_lines_add(out, line);
    } else if (force_nl) {
        memset(&line, 0, sizeof(line));
        hc_lines_add(out, line);
    }
    if (out->n == 0) {
        memset(&line, 0, sizeof(line));
        hc_lines_add(out, line);
    }
}

/* ---- drawing styled text ---- */

static uint32_t hc_obf_seed;     /* changes every frame: ObfuscatedFont picks a new glyph each time */

static void hc_glyph(int g, float x, float y, uint32_t argb, int italic)
{
    Sprite *s = get_sprite(hud_mesher, "font/ascii");
    float w, h, du, dv, u0, u1, v0, v1, gw = (float)hud_glyph_w[g];
    float st = italic ? 1.0f : 0.0f, sb = italic ? -1.0f : 0.0f;   /* BakedSheetGlyph.shearTop/Bottom for a glyph 0..8 */

    if (s == NULL) return;
    w = (float)s->w; h = (float)s->h;
    du = s->u1 - s->u0; dv = s->v1 - s->v0;
    u0 = s->u0 + (float)((g & 15) * 8) / w * du;
    u1 = s->u0 + ((float)((g & 15) * 8) + gw) / w * du;
    v0 = s->v0 + (float)((g >> 4) * 8) / h * dv;
    v1 = s->v0 + (float)((g >> 4) * 8 + 8) / h * dv;
    hud_vert(x + st, y, 0.0f, u0, v0, argb);
    hud_vert(x + sb, y + 8.0f, 0.0f, u0, v1, argb);
    hud_vert(x + gw + sb, y + 8.0f, 0.0f, u1, v1, argb);
    hud_vert(x + gw + st, y, 0.0f, u1, v0, argb);
}

/* A glyph of the same advance as c, picked from the frame seed and the position. */
static int hc_obfuscated(int c, int pos)
{
    int cand[96], n = 0, g, adv = hud_glyph_advance(c);

    for (g = 33; g < 127; g++) if (hud_glyph_w[g] > 0U && hud_glyph_advance(g) == adv) cand[n++] = g;
    if (n == 0) return c;
    {
        uint32_t h = hc_obf_seed + (uint32_t)pos * 2654435761U;

        h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16;
        return cand[h % (uint32_t)n];
    }
}

/* Font.drawInBatch of a styled text at (x, y), the top-left of the line, in GUI pixels.
 * alpha 0..255 multiplies the text; the shadow is a quarter of the brightness one pixel
 * down and right. Bold draws a glyph twice one pixel apart, italic shears the glyph,
 * underline and strikethrough are bars (Font.StringRenderOutput). */
static void hc_draw_text(int x, int y, const HcText *t, int alpha, int shadow)
{
    int pass;

    hud_font_init();
    if (t->s == NULL || alpha < 4) return;
    for (pass = shadow ? 0 : 1; pass < 2; pass++) {
        float off = pass == 0 ? 1.0f : 0.0f, cx = (float)x;
        int i = 0;

        while (i < t->len) {
            const char *p = t->s + i;
            const HcSpan *sp = hc_span_at(t, i);
            uint8_t fl = sp != NULL ? sp->fl : 0U;
            uint32_t rgb = sp != NULL && sp->color != HC_NOCOLOR ? sp->color : 0xFFFFFFU;
            uint32_t col = ((uint32_t)alpha << 24) | rgb;
            int c = hud_next_char(&p), adv = hc_char_adv(c, fl), g = (c < 32 || c > 126) ? '?' : c;
            float x0 = i == 0 ? cx - 1.0f : cx;

            if (pass == 0) col = hud_scale_rgb(col, 0.25f);
            if ((fl & HC_OBFUSCATED) != 0U && c != ' ') g = hc_obfuscated(g, i);
            if (c != ' ' && hud_glyph_w[g] > 0U) {
                hc_glyph(g, cx + off, (float)y + off, col, (fl & HC_ITALIC) != 0U);
                if ((fl & HC_BOLD) != 0U) hc_glyph(g, cx + off + 1.0f, (float)y + off, col, (fl & HC_ITALIC) != 0U);
            }
            if ((fl & HC_STRIKE) != 0U) {
                hud_fill(x0 + off, (float)y + 3.5f + off, cx + (float)adv + off, (float)y + 4.5f + off, col);
            }
            if ((fl & HC_UNDERLINE) != 0U) {
                hud_fill(x0 + off, (float)y + 8.0f + off, cx + (float)adv + off, (float)y + 9.0f + off, col);
            }
            cx += (float)adv;
            i = (int)(p - t->s);
        }
    }
}

/* ---- ChatComponent: the log ---- */

#define HC_CHAT_WIDTH 320       /* ChatComponent.getWidth(1.0) */
#define HC_CHAT_MAX_LINES 100
#define HC_CHAT_HISTORY 100

typedef struct { HcText t; int added; int end; } HcLine;

typedef struct {
    HcLine *line;               /* trimmedMessages: index 0 is the newest line */
    int n, cap;
    int scroll, new_since_scroll;
    char *recent[HC_CHAT_HISTORY];
    int nrecent;
    uint64_t serial;            /* the next MEDIUM chat line serial to take */
} HcChat;

/* ChatComponent.getLinesPerPage: 180 px high with the chat open, 90 px otherwise. */
static int hc_lines_per_page(int focused)
{
    return (focused ? 180 : 90) / 9;
}

static void hc_chat_free(HcChat *c)
{
    int i;

    for (i = 0; i < c->n; i++) hc_text_free(&c->line[i].t);
    free(c->line);
    for (i = 0; i < c->nrecent; i++) free(c->recent[i]);
    memset(c, 0, sizeof(*c));
}

/* ChatComponent.scrollChat */
static void hc_chat_scroll(HcChat *c, int dir, int per_page)
{
    c->scroll += dir;
    if (c->scroll > c->n - per_page) c->scroll = c->n - per_page;
    if (c->scroll <= 0) { c->scroll = 0; c->new_since_scroll = 0; }
}

/* ChatComponent.addMessage: the message is wrapped to the chat width and its lines go to the
 * front of the log (the last line of a message ends up newest); at most 100 lines are kept.
 * With the chat screen open and scrolled up the view stays on what it showed. */
static void hc_chat_add(HcChat *c, const HcText *msg, int tick, int focused)
{
    HcLines w;
    int i;

    hc_wrap(msg, HC_CHAT_WIDTH, 1, &w);
    for (i = 0; i < w.n; i++) {
        if (focused && c->scroll > 0) {
            c->new_since_scroll = 1;
            hc_chat_scroll(c, 1, hc_lines_per_page(1));
        }
        if (c->n == c->cap) {
            int cap = c->cap > 0 ? c->cap * 2 : 128;
            HcLine *g = realloc(c->line, (size_t)cap * sizeof(HcLine));

            if (g == NULL) break;
            c->line = g;
            c->cap = cap;
        }
        memmove(c->line + 1, c->line, (size_t)c->n * sizeof(HcLine));
        c->line[0].t = w.line[i];
        memset(&w.line[i], 0, sizeof(HcText));
        c->line[0].added = tick;
        c->line[0].end = i == w.n - 1;
        c->n++;
        while (c->n > HC_CHAT_MAX_LINES) hc_text_free(&c->line[--c->n].t);
    }
    hc_lines_free(&w);
}

/* ChatComponent.addRecentChat: the sent-message history of the Up and Down keys. */
static void hc_chat_recent_add(HcChat *c, const char *msg)
{
    if (c->nrecent > 0 && strcmp(c->recent[c->nrecent - 1], msg) == 0) return;
    if (c->nrecent >= HC_CHAT_HISTORY) {
        free(c->recent[0]);
        memmove(c->recent, c->recent + 1, (size_t)(HC_CHAT_HISTORY - 1) * sizeof(char *));
        c->nrecent--;
    }
    c->recent[c->nrecent] = strdup(msg);
    if (c->recent[c->nrecent] != NULL) c->nrecent++;
}

/* AlphaCalculator.timeBased: opaque for 9 seconds, then gone after 10 (200 ticks). */
static float hc_chat_alpha(int tick, int added)
{
    double t = (double)(tick - added) / 200.0;

    t = 1.0 - t;
    t *= 10.0;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    t *= t;
    return (float)t;
}

static int hc_chan(float v)
{
    return (int)floorf(v * 255.0f);          /* ARGB.as8BitChannel */
}

/* ChatComponent.extractRenderState: the lines above the hotbar (chat bottom 40 px up), a
 * black strip per line with half of the line's opacity, the text, and a scroll bar when
 * more lines exist than fit. focused is the chat screen: every line fully visible. */
static void hc_chat_draw(const HcChat *c, int gw, int gh, int tick, int focused)
{
    const int per_page = hc_lines_per_page(focused), bottom = gh - 40, max_w = HC_CHAT_WIDTH;
    int pass, i, count = 0, n = c->n - c->scroll < per_page ? c->n - c->scroll : per_page;

    (void)gw;
    for (pass = 0; pass < 2; pass++) {
        count = 0;
        for (i = n - 1; i >= 0; i--) {
            const HcLine *l = &c->line[i + c->scroll];
            float a = focused ? 1.0f : hc_chat_alpha(tick, l->added);
            int eb, et;

            if (!(a > 1.0e-5f)) continue;
            count++;
            eb = bottom - i * 9;
            et = eb - 9;
            if (pass == 0) {
                hud_fill(0.0f, (float)et, (float)(max_w + 12), (float)eb,
                    (uint32_t)hc_chan(a * 0.5f) << 24);
            } else {
                hc_draw_text(4, eb - 8, &l->t, hc_chan(a), 1);
            }
        }
    }
    if (c->n > 0 && focused) {
        int chat_h = count * 9, virt = c->n * 9, y = c->scroll * chat_h / c->n - bottom;

        if (virt != chat_h) {
            int h = chat_h * chat_h / virt, alpha = y > 0 ? 170 : 96;
            uint32_t col = c->new_since_scroll ? 13382451U : 3355562U;
            int x = max_w + 4 + 4;

            hud_fill((float)x, (float)(-y - h), (float)(x + 2), (float)(-y), ((uint32_t)alpha << 24) | col);
            hud_fill((float)(x + 1), (float)(-y - h), (float)(x + 2), (float)(-y), ((uint32_t)alpha << 24) | 13421772U);
        }
    }
}

/* ---- EditBox and the ChatScreen input ---- */

#define HC_EDIT_MAX 256          /* EditBox.setMaxLength(256) */

typedef struct {
    char v[4 * HC_EDIT_MAX + 4];
    int len, cur, hi;            /* byte offsets: cursor and the other end of the selection */
} HcEdit;

static int hc_u8_prev(const char *s, int i)
{
    if (i <= 0) return 0;
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0U) == 0x80U) i--;
    return i;
}

static int hc_u8_next(const char *s, int len, int i)
{
    if (i >= len) return len;
    i++;
    while (i < len && ((unsigned char)s[i] & 0xC0U) == 0x80U) i++;
    return i;
}

static int hc_u8_count(const char *s, int from, int to)
{
    int n = 0, i;

    for (i = from; i < to; i++) if (((unsigned char)s[i] & 0xC0U) != 0x80U) n++;
    return n;
}

static void hc_edit_sel(const HcEdit *e, int *lo, int *hi)
{
    *lo = e->cur < e->hi ? e->cur : e->hi;
    *hi = e->cur < e->hi ? e->hi : e->cur;
}

/* EditBox.insertText: replaces the selection; characters the chat refuses (controls, DEL, the
 * section sign) are dropped as StringUtil.isAllowedChatCharacter says; the box keeps at most 256. */
static void hc_edit_insert(HcEdit *e, const char *text)
{
    char tmp[4 * HC_EDIT_MAX + 4];
    int lo, hi, n = 0, i, room, kept = 0, tl = (int)strlen(text);

    for (i = 0; i < tl && n < (int)sizeof(tmp) - 4; i++) {
        unsigned char c = (unsigned char)text[i];

        if (c == 0xC2U && i + 1 < tl && (unsigned char)text[i + 1] == 0xA7U) { i++; continue; }
        if (c < 32U || c == 127U) continue;
        tmp[n++] = (char)c;
    }
    hc_edit_sel(e, &lo, &hi);
    room = HC_EDIT_MAX - (hc_u8_count(e->v, 0, e->len) - hc_u8_count(e->v, lo, hi));
    if (room < 0) room = 0;
    for (i = 0; i < n; i = hc_u8_next(tmp, n, i)) {
        if (kept == room) { n = i; break; }
        kept++;
    }
    if (e->len - (hi - lo) + n > (int)sizeof(e->v) - 1) return;
    memmove(e->v + lo + n, e->v + hi, (size_t)(e->len - hi));
    memcpy(e->v + lo, tmp, (size_t)n);
    e->len = e->len - (hi - lo) + n;
    e->v[e->len] = '\0';
    e->cur = e->hi = lo + n;
}

static void hc_edit_set(HcEdit *e, const char *text)
{
    memset(e, 0, sizeof(*e));
    hc_edit_insert(e, text);
}

static void hc_edit_cursor(HcEdit *e, int pos, int shift)
{
    e->cur = pos < 0 ? 0 : pos > e->len ? e->len : pos;
    if (!shift) e->hi = e->cur;
}

/* StringSplitter.getWordPosition with stripSpaces. */
static int hc_word_pos(const char *s, int len, int dir, int from)
{
    int r = from;

    if (dir < 0) {
        while (r > 0 && (s[r - 1] == ' ' || s[r - 1] == '\n')) r--;
        while (r > 0 && s[r - 1] != ' ' && s[r - 1] != '\n') r--;
    } else {
        while (r < len && s[r] != ' ' && s[r] != '\n') r++;
        while (r < len && (s[r] == ' ' || s[r] == '\n')) r++;
    }
    return r;
}

/* EditBox.deleteText: the selection, or one character (a word with word set) either side. */
static void hc_edit_delete(HcEdit *e, int dir, int word)
{
    int lo, hi;

    hc_edit_sel(e, &lo, &hi);
    if (lo == hi) {
        if (dir < 0) {
            lo = word ? hc_word_pos(e->v, e->len, -1, e->cur) : hc_u8_prev(e->v, e->cur);
            hi = e->cur;
        } else {
            lo = e->cur;
            hi = word ? hc_word_pos(e->v, e->len, 1, e->cur) : hc_u8_next(e->v, e->len, e->cur);
        }
    }
    if (lo == hi) return;
    memmove(e->v + lo, e->v + hi, (size_t)(e->len - hi));
    e->len -= hi - lo;
    e->v[e->len] = '\0';
    e->cur = e->hi = lo;
}

static int hc_plain_width(const char *s, int n)
{
    int w = 0, i = 0;

    hud_font_init();
    while (i < n) {
        const char *p = s + i;
        int c = hud_next_char(&p);

        w += hud_glyph_advance(c);
        i = (int)(p - s);
    }
    return w;
}

#define HC_EDIT_COLOR 0xFFE0E0E0U       /* EditBox.textColor */

/* EditBox.extractWidgetRenderState for the unbordered chat input at (x, y), width wide: the text
 * scrolled to keep the cursor visible, the selection, and the cursor: a bar between characters
 * or an underscore at the end (blinking: blink is the phase). */
static void hc_edit_draw(const HcEdit *e, int x, int y, int width, int blink)
{
    int disp = 0, dlen, lo, hi, draw_x = x, cursor_x, insert;
    HcText tmp;

    while (disp < e->cur && hc_plain_width(e->v + disp, e->cur - disp) > width) disp = hc_u8_next(e->v, e->len, disp);
    dlen = 0;
    while (disp + dlen < e->len) {
        int nx = hc_u8_next(e->v, e->len, disp + dlen);

        if (hc_plain_width(e->v + disp, nx - disp) > width) break;
        dlen = nx - disp;
    }
    if (e->cur > disp) {
        int half = e->cur - disp < dlen ? e->cur - disp : dlen;

        hc_text_plain_set(&tmp, "", hc_style_none());
        hc_text_put(&tmp, e->v + disp, half, 0xE0E0E0U, 0U);
        hc_draw_text(x, y, &tmp, 255, 1);
        draw_x += hc_plain_width(e->v + disp, half) + 1;
        hc_text_free(&tmp);
    }
    insert = e->cur < e->len || hc_u8_count(e->v, 0, e->len) >= HC_EDIT_MAX;
    cursor_x = draw_x;
    if (insert) { cursor_x = draw_x - 1; draw_x--; }
    if (e->cur < disp + dlen) {
        memset(&tmp, 0, sizeof(tmp));
        hc_text_put(&tmp, e->v + e->cur, disp + dlen - e->cur, 0xE0E0E0U, 0U);
        hc_draw_text(draw_x, y, &tmp, 255, 1);
        hc_text_free(&tmp);
    }
    hc_edit_sel(e, &lo, &hi);
    if (lo != hi) {
        int hl = e->hi < disp ? disp : e->hi > disp + dlen ? disp + dlen : e->hi;
        int hx = x + hc_plain_width(e->v + disp, hl - disp) - 1;
        int a = cursor_x < x + width ? cursor_x : x + width, b = hx < x + width ? hx : x + width;

        hud_fill((float)(a < b ? a : b), (float)(y - 1), (float)(a < b ? b : a), (float)(y + 10), 0xA00000FFU);
    }
    if (blink) {
        if (insert) {
            hud_fill((float)cursor_x, (float)(y - 1), (float)(cursor_x + 1), (float)(y + 10), HC_EDIT_COLOR);
        } else {
            memset(&tmp, 0, sizeof(tmp));
            hc_text_put(&tmp, "_", 1, 0xE0E0E0U, 0U);
            hc_draw_text(cursor_x, y, &tmp, 255, 1);
            hc_text_free(&tmp);
        }
    }
}

typedef struct {
    HcEdit edit;
    int history_pos;
    char history_buf[4 * HC_EDIT_MAX + 4];
} HcChatUi;

/* ChatScreen.init: the history position is past the newest entry. */
static void hc_ui_open(HcChatUi *ui, const HcChat *chat, const char *initial)
{
    memset(ui, 0, sizeof(*ui));
    ui->history_pos = chat->nrecent;
    hc_edit_set(&ui->edit, initial);
}

/* ChatScreen.moveInHistory */
static void hc_ui_history(HcChatUi *ui, const HcChat *chat, int dir)
{
    int np = ui->history_pos + dir, max = chat->nrecent;

    if (np < 0) np = 0;
    if (np > max) np = max;
    if (np == ui->history_pos) return;
    if (np == max) {
        ui->history_pos = max;
        hc_edit_set(&ui->edit, ui->history_buf);
    } else {
        if (ui->history_pos == max) snprintf(ui->history_buf, sizeof(ui->history_buf), "%s", ui->edit.v);
        hc_edit_set(&ui->edit, chat->recent[np]);
        ui->history_pos = np;
    }
}

/* StringUtils.normalizeSpace(message.trim()) and the 256 limit of ChatScreen.normalizeChatMessage. */
static void hc_normalize(const char *in, char *out, size_t size)
{
    size_t n = 0;
    int pending = 0;

    for (; *in != '\0' && n + 2U < size; in++) {
        if (*in == ' ' || *in == '\t' || *in == '\n') { pending = n > 0U; continue; }
        if (pending) { out[n++] = ' '; pending = 0; }
        out[n++] = *in;
    }
    out[n] = '\0';
}

enum { HC_K_NONE, HC_K_LEFT, HC_K_RIGHT, HC_K_UP, HC_K_DOWN, HC_K_HOME, HC_K_END, HC_K_BACKSPACE,
    HC_K_DELETE, HC_K_ENTER, HC_K_PGUP, HC_K_PGDN, HC_K_ESC, HC_K_SELECT_ALL, HC_K_COPY, HC_K_CUT };
enum { HC_ACT_NONE, HC_ACT_CLOSE, HC_ACT_SEND };

/* ChatScreen.keyPressed with EditBox.keyPressed: Enter normalizes the box, remembers a non-empty
 * message in the history and closes the screen (send_out is empty when nothing is to be sent);
 * Esc closes; Up and Down walk the history; Page Up and Down scroll the log. Copy and cut put the
 * selection in clip (empty when nothing was selected). shift extends the selection, word is the
 * word-wise modifier (Ctrl, or Option on macOS). */
static int hc_chat_key(HcChatUi *ui, HcChat *chat, int key, int shift, int word, char *send_out,
    size_t send_size, char *clip, size_t clip_size)
{
    HcEdit *e = &ui->edit;
    int lo, hi;

    send_out[0] = '\0';
    clip[0] = '\0';
    switch (key) {
    case HC_K_ESC: return HC_ACT_CLOSE;
    case HC_K_ENTER:
        hc_normalize(e->v, send_out, send_size);
        if (send_out[0] != '\0') hc_chat_recent_add(chat, send_out);
        return HC_ACT_CLOSE;
    case HC_K_UP: hc_ui_history(ui, chat, -1); break;
    case HC_K_DOWN: hc_ui_history(ui, chat, 1); break;
    case HC_K_PGUP: hc_chat_scroll(chat, hc_lines_per_page(1) - 1, hc_lines_per_page(1)); break;
    case HC_K_PGDN: hc_chat_scroll(chat, -hc_lines_per_page(1) + 1, hc_lines_per_page(1)); break;
    case HC_K_LEFT:
        hc_edit_cursor(e, word ? hc_word_pos(e->v, e->len, -1, e->cur) : hc_u8_prev(e->v, e->cur), shift);
        break;
    case HC_K_RIGHT:
        hc_edit_cursor(e, word ? hc_word_pos(e->v, e->len, 1, e->cur) : hc_u8_next(e->v, e->len, e->cur), shift);
        break;
    case HC_K_HOME: hc_edit_cursor(e, 0, shift); break;
    case HC_K_END: hc_edit_cursor(e, e->len, shift); break;
    case HC_K_BACKSPACE: hc_edit_delete(e, -1, word); break;
    case HC_K_DELETE: hc_edit_delete(e, 1, word); break;
    case HC_K_SELECT_ALL: e->cur = e->len; e->hi = 0; break;
    case HC_K_COPY: case HC_K_CUT:
        hc_edit_sel(e, &lo, &hi);
        if (hi > lo && (size_t)(hi - lo) < clip_size) {
            memcpy(clip, e->v + lo, (size_t)(hi - lo));
            clip[hi - lo] = '\0';
        }
        if (key == HC_K_CUT) hc_edit_delete(e, 1, 0);
        break;
    default: break;
    }
    return HC_ACT_NONE;
}

/* ChatScreen.extractRenderState: the input strip (black, half opaque) and the box, over the log
 * drawn with every line visible. Called by the frame in the chat screen. */
static void hc_chat_screen_draw(const HcChat *chat, const HcEdit *e, int gw, int gh, int tick, int blink)
{
    hc_chat_draw(chat, gw, gh, tick, 1);
    hud_fill(2.0f, (float)(gh - 14), (float)(gw - 2), (float)(gh - 2), 0x80000000U);
    hc_edit_draw(e, 4, gh - 12, gw - 4, blink);
}

/* Hud.extractOverlayMessage: the action bar, centred 68 px above the bottom, fading out in
 * its last second (remaining is the time left in ticks including the partial tick). */
static void hc_overlay_draw(const HcText *t, float remaining, int gw, int gh)
{
    int alpha = (int)(remaining * 255.0f / 20.0f);

    if (t == NULL || t->s == NULL || remaining <= 0.0f) return;
    if (alpha > 255) alpha = 255;
    if (alpha <= 0) return;
    hc_draw_text(gw / 2 - hc_text_width(t) / 2, gh - 68 - 4, t, alpha, 1);
}

/* ---- PauseScreen ---- */

enum { HC_BTN_BACK = 1, HC_BTN_ADV, HC_BTN_STATS, HC_BTN_BUG, HC_BTN_FEEDBACK, HC_BTN_FRIENDS,
    HC_BTN_REPORT, HC_BTN_OPTIONS, HC_BTN_WORLD, HC_BTN_DISCONNECT };
#define HC_PAUSE_BUTTONS 10

typedef struct {
    int id, x, y, w, h;
    const char *label;          /* NULL for the icon buttons */
    const char *icon;           /* sprite of an icon button, else NULL */
    int active;
} HcButton;

static const char *hc_label(const char *key, const char *fallback)
{
    const char *s = hc_lang(key);

    return s != NULL ? s : fallback;
}

/* PauseScreen.createPauseMenu: a grid of two columns with 4 px padding (left, top, right) centred
 * horizontally and a quarter of the free height from the top (GridLayout, FrameLayout.alignInRectangle
 * with 0.5 and 0.25): Back to Game 204 wide 50 px below the grid top, Advancements and Statistics at
 * 98, a row of four 20 px icon buttons, Options and World Options, Disconnect. Only Back to Game and
 * Disconnect do something here; the rest is drawn disabled. */
static int hc_pause_layout(int gw, int gh, HcButton b[HC_PAUSE_BUTTONS])
{
    const int grid_w = 212, grid_h = 166;
    int x0 = (int)((float)(gw - grid_w) * 0.5f), y0 = (int)((float)(gh - grid_h) * 0.25f);
    int n = 0;

    memset(b, 0, sizeof(HcButton) * HC_PAUSE_BUTTONS);
#define HC_BTN(ID, X, Y, W, LABEL, ICON, ACTIVE) \
    do { b[n].id = (ID); b[n].x = (X); b[n].y = (Y); b[n].w = (W); b[n].h = 20; b[n].label = (LABEL); \
         b[n].icon = (ICON); b[n].active = (ACTIVE); n++; } while (0)
    HC_BTN(HC_BTN_BACK, x0 + 4, y0 + 50, 204, hc_label("menu.returnToGame", "Back to Game"), NULL, 1);
    HC_BTN(HC_BTN_ADV, x0 + 4, y0 + 74, 98, hc_label("gui.advancements", "Advancements"), NULL, 0);
    HC_BTN(HC_BTN_STATS, x0 + 110, y0 + 74, 98, hc_label("gui.stats", "Statistics"), NULL, 0);
    HC_BTN(HC_BTN_BUG, x0 + 60, y0 + 98, 20, NULL, "gui/sprites/pause_menu/bug", 0);
    HC_BTN(HC_BTN_FEEDBACK, x0 + 84, y0 + 98, 20, NULL, "gui/sprites/pause_menu/social_interactions", 0);
    HC_BTN(HC_BTN_FRIENDS, x0 + 108, y0 + 98, 20, NULL, "gui/sprites/friends/friends", 0);
    HC_BTN(HC_BTN_REPORT, x0 + 132, y0 + 98, 20, NULL, "gui/sprites/pause_menu/player_reporting", 0);
    HC_BTN(HC_BTN_OPTIONS, x0 + 4, y0 + 122, 98, hc_label("menu.options", "Options..."), NULL, 0);
    HC_BTN(HC_BTN_WORLD, x0 + 110, y0 + 122, 98, hc_label("options.worldOptions.button", "World Options..."), NULL, 0);
    HC_BTN(HC_BTN_DISCONNECT, x0 + 4, y0 + 146, 204, hc_label("menu.disconnect", "Disconnect"), NULL, 1);
#undef HC_BTN
    return n;
}

/* The button under the cursor (GUI pixels), 0 for none. */
static int hc_pause_hit(const HcButton *b, int n, float mx, float my)
{
    int i;

    for (i = 0; i < n; i++) {
        if (mx >= (float)b[i].x && my >= (float)b[i].y && mx < (float)(b[i].x + b[i].w) &&
                my < (float)(b[i].y + b[i].h)) return b[i].id;
    }
    return 0;
}

/* GuiGraphicsExtractor.blitSprite of a nine-slice sprite (the scaling of the .mcmeta: a border of
 * 3 around a 200 x 20 button), edges stretched. */
static void hc_nine(const char *name, int tw, int th, int border, float x, float y, float w, float h)
{
    float sx[4], sy[4], dx[4], dy[4];
    int i, j;

    sx[0] = 0.0f; sx[1] = (float)border; sx[2] = (float)(tw - border); sx[3] = (float)tw;
    sy[0] = 0.0f; sy[1] = (float)border; sy[2] = (float)(th - border); sy[3] = (float)th;
    dx[0] = x; dx[1] = x + (float)border; dx[2] = x + w - (float)border; dx[3] = x + w;
    dy[0] = y; dy[1] = y + (float)border; dy[2] = y + h - (float)border; dy[3] = y + h;
    for (j = 0; j < 3; j++) {
        for (i = 0; i < 3; i++) {
            hud_blit_sub(name, dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j], sx[i], sy[j],
                sx[i + 1] - sx[i], sy[j + 1] - sy[j], 0xFFFFFFFFU);
        }
    }
}

static void hc_button_draw(const HcButton *b, int hovered)
{
    const char *sprite = !b->active ? "gui/sprites/widget/button_disabled" :
        hovered ? "gui/sprites/widget/button_highlighted" : "gui/sprites/widget/button";

    hc_nine(sprite, 200, 20, 3, (float)b->x, (float)b->y, (float)b->w, (float)b->h);
    if (b->label != NULL) {
        HcText t;

        HcStyle ls = hc_style_none();

        if (!b->active) ls.color = 0xA0A0A0U;            /* a disabled widget's label */
        hc_text_plain_set(&t, b->label, ls);
        hc_draw_text(b->x + (b->w - hc_text_width(&t)) / 2, b->y + (b->h - 8) / 2, &t, 255, 1);
        hc_text_free(&t);
    } else if (b->icon != NULL) {
        hud_blit_sub(b->icon, (float)(b->x + (b->w - 15) / 2), (float)(b->y + (b->h - 15) / 2), 15.0f, 15.0f,
            0.0f, 0.0f, 15.0f, 15.0f, b->active ? 0xFFFFFFFFU : 0xFF808080U);
    }
}

/* PauseScreen.extractBackground and widgets: the in-world menu background (the 16 px tile drawn at
 * 32 px; the blur of the real client is not done) and the buttons with the title above. */
static void hc_pause_draw(int gw, int gh, float mx, float my)
{
    HcButton b[HC_PAUSE_BUTTONS];
    HcText title;
    int n, i, tx, ty, hover;

    for (ty = 0; ty < gh; ty += 32) {
        for (tx = 0; tx < gw; tx += 32) {
            hud_blit_sub("gui/inworld_menu_background", (float)tx, (float)ty, 32.0f, 32.0f, 0.0f, 0.0f, 16.0f, 16.0f,
                0xFFFFFFFFU);
        }
    }
    n = hc_pause_layout(gw, gh, b);
    hover = hc_pause_hit(b, n, mx, my);
    for (i = 0; i < n; i++) hc_button_draw(&b[i], b[i].id == hover);
    hc_text_plain_set(&title, hc_label("menu.game", "Game Menu"), hc_style_none());
    hc_draw_text(gw / 2 - hc_text_width(&title) / 2, 40, &title, 255, 1);
    hc_text_free(&title);
}

/* ---- PlayerTabOverlay ---- */

typedef struct {
    HcText name;
    int latency, game_mode;
    int has_score, score;
} HcTabEntry;

typedef struct {
    HcTabEntry *e;
    int n;
    int has_objective;
} HcTabList;

typedef struct { int rows, cols, name_w, score_w, slot_w, xxo, line_w; } HcTabGeom;

static void hc_tab_free(HcTabList *tl)
{
    int i;

    for (i = 0; i < tl->n; i++) hc_text_free(&tl->e[i].name);
    free(tl->e);
    memset(tl, 0, sizeof(*tl));
}

static int hc_tab_score_width(const HcTabEntry *e)
{
    char buf[16];

    snprintf(buf, sizeof(buf), "%d", e->score);
    return e->has_score ? hc_plain_width(buf, (int)strlen(buf)) : 0;
}

/* The numbers of PlayerTabOverlay.extractRenderState: rows (at most 20 per column), columns, the
 * slot width (limited to the screen width less 50) and the left edge. hdr and ftr are the wrapped
 * header and footer (they widen the box). */
static void hc_tab_geom(const HcTabList *tl, int gw, const HcLines *hdr, const HcLines *ftr, HcTabGeom *g)
{
    int i, spacer = hud_glyph_advance(' '), score_w = 0, name_w = 0, w;

    memset(g, 0, sizeof(*g));
    for (i = 0; i < tl->n; i++) {
        int nw = hc_text_width(&tl->e[i].name), sw = hc_tab_score_width(&tl->e[i]);

        if (nw > name_w) name_w = nw;
        if (sw > 0 && spacer + sw > score_w) score_w = spacer + sw;
    }
    g->rows = tl->n;
    for (g->cols = 1; g->rows > 20; g->rows = (tl->n + g->cols - 1) / g->cols) g->cols++;
    g->name_w = name_w;
    g->score_w = tl->has_objective ? score_w : 0;
    w = g->cols * (name_w + g->score_w + 13);
    if (w > gw - 50) w = gw - 50;
    g->slot_w = w / g->cols;
    g->xxo = gw / 2 - (g->slot_w * g->cols + (g->cols - 1) * 5) / 2;
    g->line_w = g->slot_w * g->cols + (g->cols - 1) * 5;
    for (i = 0; hdr != NULL && i < hdr->n; i++) {
        int lw = hc_text_width(&hdr->line[i]);

        if (lw > g->line_w) g->line_w = lw;
    }
    for (i = 0; ftr != NULL && i < ftr->n; i++) {
        int lw = hc_text_width(&ftr->line[i]);

        if (lw > g->line_w) g->line_w = lw;
    }
}

/* PlayerTabOverlay.extractPingIcon */
static const char *hc_ping_sprite(int latency)
{
    if (latency < 0) return "gui/sprites/icon/ping_unknown";
    if (latency < 150) return "gui/sprites/icon/ping_5";
    if (latency < 300) return "gui/sprites/icon/ping_4";
    if (latency < 600) return "gui/sprites/icon/ping_3";
    if (latency < 1000) return "gui/sprites/icon/ping_2";
    return "gui/sprites/icon/ping_1";
}

static void hc_tab_lines_draw(const HcLines *l, int gw, int *yyo, int line_w)
{
    int i;

    hud_fill((float)(gw / 2 - line_w / 2 - 1), (float)(*yyo - 1), (float)(gw / 2 + line_w / 2 + 1),
        (float)(*yyo + l->n * 9), 0x80000000U);
    for (i = 0; i < l->n; i++) {
        hc_draw_text(gw / 2 - hc_text_width(&l->line[i]) / 2, *yyo, &l->line[i], 255, 1);
        *yyo += 9;
    }
}

/* The player list: the header, the rows (a column per 20 players, 5 px apart), the footer, over a
 * translucent black box at the top centre. The head icons are drawn by the real client only in
 * online mode and are left out. */
static void hc_tab_draw(const HcTabList *tl, const HcText *header, const HcText *footer, int gw)
{
    HcLines hdr, ftr;
    HcTabGeom g;
    int yyo = 10, i, have_h = header != NULL && header->len > 0, have_f = footer != NULL && footer->len > 0;

    memset(&hdr, 0, sizeof(hdr));
    memset(&ftr, 0, sizeof(ftr));
    if (have_h) hc_wrap(header, gw - 50, 0, &hdr);
    if (have_f) hc_wrap(footer, gw - 50, 0, &ftr);
    hc_tab_geom(tl, gw, have_h ? &hdr : NULL, have_f ? &ftr : NULL, &g);
    if (have_h) { hc_tab_lines_draw(&hdr, gw, &yyo, g.line_w); yyo++; }
    hud_fill((float)(gw / 2 - g.line_w / 2 - 1), (float)(yyo - 1), (float)(gw / 2 + g.line_w / 2 + 1),
        (float)(yyo + g.rows * 9), 0x80000000U);
    for (i = 0; i < tl->n; i++) {
        int col = i / g.rows, row = i % g.rows;
        int xo = g.xxo + col * g.slot_w + col * 5, yo = yyo + row * 9;
        const HcTabEntry *e = &tl->e[i];

        hud_fill((float)xo, (float)yo, (float)(xo + g.slot_w), (float)(yo + 8), 0x20FFFFFFU);
        hc_draw_text(xo, yo, &e->name, e->game_mode == MC_GAME_MODE_SPECTATOR ? 0x90 : 255, 1);
        if (tl->has_objective && e->has_score && e->game_mode != MC_GAME_MODE_SPECTATOR) {
            char buf[16];
            HcText st;
            int left = xo + g.name_w + 1, right = left + g.score_w;

            snprintf(buf, sizeof(buf), "%d", e->score);
            hc_text_plain_set(&st, buf, hc_style_none());
            if (st.nsp > 0) st.sp[0].color = 0xFFFF55U;
            if (right - left > 5) hc_draw_text(right - hc_text_width(&st), yo, &st, 255, 1);
            hc_text_free(&st);
        }
        hud_blit_sub(hc_ping_sprite(e->latency), (float)(xo + g.slot_w - 11), (float)yo, 10.0f, 8.0f, 0.0f, 0.0f,
            10.0f, 8.0f, 0xFFFFFFFFU);
    }
    if (have_f) {
        yyo += g.rows * 9 + 1;
        hc_tab_lines_draw(&ftr, gw, &yyo, g.line_w);
    }
    hc_lines_free(&hdr);
    hc_lines_free(&ftr);
}

#if MC_MEDIUM_AVAILABLE
/* The rows of the player list from the MEDIUM state: listed players sorted as PlayerTabOverlay
 * does (MEDIUM), at most 80, with the team prefix and suffix in the name (plain, the colours of
 * the team are not kept) and the scores of the list objective. */
static void hc_tab_collect(const McClientState *st, HcTabList *tl)
{
    McUuid ids[80];
    size_t n, i;
    const char *objective;

    memset(tl, 0, sizeof(*tl));
    if (st == NULL) return;
    n = mc_client_state_tab_list(st, ids, 80U);
    tl->e = calloc(n > 0U ? n : 1U, sizeof(HcTabEntry));
    if (tl->e == NULL) return;
    objective = mc_client_state_display_slot(st, 0);
    tl->has_objective = objective != NULL;
    for (i = 0; i < n; i++) {
        McPlayerEntry pe;
        McScoreInfo si;
        char name[256];
        HcStyle style = hc_style_none();
        HcTabEntry *e = &tl->e[tl->n];

        if (!mc_client_state_player_by_id(st, &ids[i], &pe) || !mc_client_state_tab_name(st, &ids[i], name, sizeof(name))) {
            continue;
        }
        if (pe.game_mode == MC_GAME_MODE_SPECTATOR) { style.set = HC_ITALIC; style.val = HC_ITALIC; }
        hc_text_plain_set(&e->name, name, style);
        e->latency = pe.latency;
        e->game_mode = pe.game_mode;
        if (objective != NULL && mc_client_state_score(st, pe.name, objective, &si)) {
            e->has_score = 1;
            e->score = si.value;
        }
        tl->n++;
    }
}
#endif

/* ---- the whole chat layer of a frame ---- */

enum { HC_SCREEN_NONE, HC_SCREEN_CHAT, HC_SCREEN_PAUSE };

typedef struct {
    int screen;
    HcChat *chat;
    const HcEdit *edit;          /* the chat input, with the chat screen */
    int tick, blink;
    const HcText *overlay;       /* the action bar */
    float overlay_left;          /* ticks left, with the partial tick */
    const HcTabList *tab;        /* the player list while Tab is held */
    const HcText *tab_header, *tab_footer;
    float mx, my;                /* the cursor in GUI pixels */
} HcView;

/* Draws the chat log (or the chat screen), the action bar, the player list and the pause menu in
 * the order of the vanilla layers. */
static void hc_draw_all(const HcView *v, int gw, int gh)
{
    hc_obf_seed += 0x9E3779B9U;
    if (v->chat != NULL) {
        if (v->screen == HC_SCREEN_CHAT && v->edit != NULL) hc_chat_screen_draw(v->chat, v->edit, gw, gh, v->tick, v->blink);
        else hc_chat_draw(v->chat, gw, gh, v->tick, 0);
    }
    if (v->overlay != NULL) hc_overlay_draw(v->overlay, v->overlay_left, gw, gh);
    if (v->tab != NULL && v->screen == HC_SCREEN_NONE) hc_tab_draw(v->tab, v->tab_header, v->tab_footer, gw);
    if (v->screen == HC_SCREEN_PAUSE) hc_pause_draw(gw, gh, v->mx, v->my);
}

/* ===== HUD CHAT END ===== */

/* ---- the frame: hotbar, status bars, container screens ---- */

/* InventoryScreen.extractEntityInInventoryFollowsMouse: draws the player into the HUD batch (GUI pixels) */
typedef void (*HudPreviewFn)(void *ctx, int x0, int y0, int x1, int y1, float size, float offsetY, float mouseX, float mouseY);

typedef struct {
    int w, h;                /* framebuffer pixels */
    float mx, my;            /* cursor in framebuffer pixels, top-left origin */
    int screen;              /* the player inventory screen is open (E) */
    int show_hud;
    long tick;
    McInventory *inv;
    McPlayerVitals vit;
    uint32_t flags;          /* McPlayerState.flags */
    int draw_hands;
    HHandIn hand_in;
    int hand_item[2];
    HHandsView hand_view;
    const HF3Lines *f3_left, *f3_right;   /* the F3 screen, NULL when off */
    float attack_scale;      /* Player.getAttackStrengthScale(0) */
    int attack_full;         /* the full indicator: a living target in reach and the charge complete */
    const HcView *chat;      /* chat log, action bar, player list, chat and pause screens */
    const int *drag_slots;   /* the slots of a quick craft in progress (AbstractContainerScreen.quickCraftSlots) */
    int drag_n, drag_type;   /* their number and the quickCraftingType (0 spread, 1 one each) */
    HudPreviewFn preview;    /* the player of the inventory screen, NULL when not drawn */
    void *preview_ctx;
    const McClientState *cstate;   /* the boss bars */
} HudFrame;

typedef struct {
    int scale, gw, gh;
    int screen_active;       /* a container screen is drawn */
    HudScreenLayout layout;
    int hover_slot;          /* menu slot under the cursor, -1 none */
    int container_id;
} HudResult;

static uint32_t hud_hash(uint32_t a)
{
    a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16;
    return a;
}

static void hud_draw_stack(const McItemStack *st, int x, int y, int counts)
{
    const HItemMesh *mesh;

    if (st == NULL || mc_item_stack_is_empty(st)) return;
    mesh = hud_item_cached(hud_mesher, st->item_id, HC_GUI);
    if (mesh != NULL) hud_draw_item_mesh(mesh, (float)x, (float)y, 16.0f);
    if (counts && st->count != 1) {
        char s[16];

        snprintf(s, sizeof(s), "%d", (int)st->count);
        hud_draw_text(x + 19 - 2 - hud_text_width(s), y + 6 + 3, s, 0xFFFFFFFFU, 1);
    }
}

static void hud_heart_sprite(char *out, size_t size, const char *kind, int hardcore, int half,
    int container)
{
    if (container) snprintf(out, size, "gui/sprites/hud/heart/container%s", hardcore ? "_hardcore" : "");
    else snprintf(out, size, "gui/sprites/hud/heart/%s%s%s", kind, hardcore ? "hardcore_" : "",
        half ? "half" : "full");
}

static void hud_draw_status(const HudFrame *f, int gw, int gh, const McInventory *inv)
{
    const McPlayerVitals *v = &f->vit;
    HudBars bars = hud_bars(gw, gh, v->max_health, v->health, v->absorption);
    float total = v->max_health > v->health ? v->max_health : v->health;
    int absorb_ceil = (int)ceilf(v->absorption), hearts = (int)ceilf((total + (float)absorb_ceil) / 2.0f);
    int health_ceil = (int)ceilf(v->health), absorb_left = absorb_ceil, i;
    int armor = 0, regen = (v->effects >> 9) & 1U, hunger = (v->effects >> 16) & 1U;
    const char *kind = "";
    char name[160];
    uint32_t rnd = hud_hash((uint32_t)f->tick);

    if ((v->effects >> 18) & 1U) kind = "poisoned_";
    else if ((v->effects >> 19) & 1U) kind = "withered_";
    else if (v->ticks_frozen >= 140) kind = "frozen_";
    for (i = 36; i < 40; i++) {
        const McItemStack *st = mc_inventory_item(inv, i);

        if (st != NULL && !mc_item_stack_is_empty(st)) armor += hud_armor_points(mc_item_key(st->item_id));
    }
    if (armor > 0) {
        for (i = 0; i < 10; i++) {
            int x, y, idx = i * 2 + 1;

            hud_armor_pos(&bars, i, &x, &y);
            hud_sprite_at(idx < armor ? "gui/sprites/hud/armor_full" :
                (idx == armor ? "gui/sprites/hud/armor_half" : "gui/sprites/hud/armor_empty"),
                (float)x, (float)y);
        }
    }
    /* hearts, from the last to the first so absorption takes the highest ones */
    for (i = hearts - 1; i >= 0; i--) {
        int x, y;
        int regen_index = regen ? (int)((uint32_t)f->tick % (uint32_t)ceilf(total + 5.0f)) : -1;

        hud_heart_pos(&bars, i, &x, &y);
        if (v->health + v->absorption <= 4.0f) y += (int)((rnd >> (i & 15)) & 1U);
        if (i == regen_index) y -= 2;
        hud_heart_sprite(name, sizeof(name), "", v->hardcore, 0, 1);
        hud_sprite_at(name, (float)x, (float)y);
        if (absorb_left > 0) {
            int half = absorb_left == absorb_ceil && (absorb_ceil % 2) == 1;

            hud_heart_sprite(name, sizeof(name), "absorbing_", v->hardcore, half, 0);
            hud_sprite_at(name, (float)x, (float)y);
            absorb_left -= half ? 1 : 2;
        } else if (i * 2 + 1 < health_ceil) {
            hud_heart_sprite(name, sizeof(name), kind, v->hardcore, 0, 0);
            hud_sprite_at(name, (float)x, (float)y);
        } else if (i * 2 + 1 == health_ceil) {
            hud_heart_sprite(name, sizeof(name), kind, v->hardcore, 1, 0);
            hud_sprite_at(name, (float)x, (float)y);
        }
    }
    /* food */
    for (i = 0; i < 10; i++) {
        int x, y, idx = i * 2 + 1;
        const char *sfx = hunger ? "_hunger" : "";

        hud_food_pos(&bars, i, &x, &y);
        if (v->saturation <= 0.0f && v->food > 0 && (uint32_t)f->tick % (uint32_t)(v->food * 3 + 1) == 0U) {
            y += (int)((rnd >> (i + 3)) % 3U) - 1;
        }
        snprintf(name, sizeof(name), "gui/sprites/hud/food_empty%s", sfx);
        hud_sprite_at(name, (float)x, (float)y);
        if (idx < v->food) snprintf(name, sizeof(name), "gui/sprites/hud/food_full%s", sfx);
        else if (idx == v->food) snprintf(name, sizeof(name), "gui/sprites/hud/food_half%s", sfx);
        else continue;
        hud_sprite_at(name, (float)x, (float)y);
    }
    /* air bubbles */
    if ((f->flags & MC_PLAYER_FLAG_UNDER_WATER) != 0U || v->air_supply < v->max_air) {
        int air = v->air_supply < 0 ? 0 : v->air_supply;
        int full = (int)ceilf((float)(air - 2) * 10.0f / (float)v->max_air);
        int part = (int)ceilf((float)air * 10.0f / (float)v->max_air) - full;

        if (full < 0) full = 0;
        for (i = 0; i < full + part; i++) {
            int x, y;

            hud_air_pos(&bars, i, &x, &y);
            hud_sprite_at(i < full ? "gui/sprites/hud/air" : "gui/sprites/hud/air_bursting",
                (float)x, (float)y);
        }
    }
    /* experience */
    hud_sprite_at("gui/sprites/hud/experience_bar_background", (float)bars.xp_x, (float)bars.xp_y);
    {
        int w = (int)(v->xp_progress * 183.0f);

        if (w > 182) w = 182;
        if (w > 0) {
            hud_blit_sub("gui/sprites/hud/experience_bar_progress", (float)bars.xp_x, (float)bars.xp_y,
                (float)w, 5.0f, 0.0f, 0.0f, (float)w, 5.0f, 0xFFFFFFFFU);
        }
    }
    if (v->xp_level > 0) {
        char s[16];
        int x, y = bars.level_y;

        snprintf(s, sizeof(s), "%d", v->xp_level);
        x = (gw - hud_text_width(s)) / 2;
        hud_draw_text(x + 1, y, s, 0xFF000000U, 0);
        hud_draw_text(x - 1, y, s, 0xFF000000U, 0);
        hud_draw_text(x, y + 1, s, 0xFF000000U, 0);
        hud_draw_text(x, y - 1, s, 0xFF000000U, 0);
        hud_draw_text(x, y, s, 0xFF80FF20U, 0);
    }
}

static const char *const HUD_EMPTY_ICON[46] = {
    [5] = "helmet", [6] = "chestplate", [7] = "leggings", [8] = "boots", [45] = "shield"
};

/* The inventory-menu slot of an inventory slot for the offhand/armor icon test is by index. */
static void hud_draw_container(const HudFrame *f, HudResult *r, McInventory *inv, int gw, int gh)
{
    HudScreenLayout *l = &r->layout;
    McMenuInfo info;
    float gx = f->mx / (float)r->scale, gy = f->my / (float)r->scale;
    int i;
    char name[160];
    const McItemStack *carried = mc_inventory_carried(inv);

    mc_inventory_menu(inv, &info);
    r->container_id = info.container_id;
    hud_fill_gradient(0.0f, 0.0f, (float)gw, (float)gh, 0xC0101010U, 0xD0101010U);
    if (!l->valid) {
        const char *msg = "This screen is not drawn by the HUD (Esc closes it)";

        hud_draw_text((gw - hud_text_width(msg)) / 2, gh / 2, msg, 0xFFFFFFFFU, 1);
        return;
    }
    if (l->split_rows > 0) {
        int top = l->split_rows * 18 + 17;

        hud_blit_sub(l->tex, (float)l->left, (float)l->top, 176.0f, (float)top, 0, 0, 176.0f,
            (float)top, 0xFFFFFFFFU);
        hud_blit_sub(l->tex, (float)l->left, (float)(l->top + top), 176.0f, 96.0f, 0, 126.0f,
            176.0f, 96.0f, 0xFFFFFFFFU);
    } else {
        hud_blit_sub(l->tex, (float)l->left, (float)l->top, (float)l->w, (float)l->h, 0, 0,
            (float)l->w, (float)l->h, 0xFFFFFFFFU);
    }
    if (l->title != NULL) hud_draw_text(l->left + l->title_x, l->top + l->title_y, l->title, 0xFF404040U, 0);
    if (l->inv_label_y >= 0 || l->menu_type == MC_MENU_INVENTORY) {
        if (l->inv_label_y >= 0) hud_draw_text(l->left + 8, l->top + l->inv_label_y, "Inventory", 0xFF404040U, 0);
    }
    if (l->menu_type == MC_MENU_FURNACE || l->menu_type == MC_MENU_BLAST_FURNACE ||
            l->menu_type == MC_MENU_SMOKER) {
        int lit = 0, lit_total = 0, cook = 0, cook_total = 0;

        (void)mc_inventory_data(inv, 0, &lit); (void)mc_inventory_data(inv, 1, &lit_total);
        (void)mc_inventory_data(inv, 2, &cook); (void)mc_inventory_data(inv, 3, &cook_total);
        if (lit > 0) {
            float p = lit_total == 0 ? 200.0f : (float)lit / (float)lit_total;
            int h = (int)ceilf(p * 13.0f) + 1;

            if (h > 14) h = 14;
            hud_blit_sub("gui/sprites/container/furnace/lit_progress", (float)(l->left + 56),
                (float)(l->top + 36 + 14 - h), 14.0f, (float)h, 0, (float)(14 - h), 14.0f, (float)h,
                0xFFFFFFFFU);
        }
        if (cook_total > 0 && cook > 0) {
            int w = (int)ceilf((float)cook / (float)cook_total * 24.0f);

            if (w > 24) w = 24;
            hud_blit_sub("gui/sprites/container/furnace/burn_progress", (float)(l->left + 79),
                (float)(l->top + 34), (float)w, 16.0f, 0, 0, (float)w, 16.0f, 0xFFFFFFFFU);
        }
    }
    if (l->armor_icons && f->preview != NULL) {   /* InventoryScreen.extractBackground: box 26,8 to 75,78, size 30 */
        f->preview(f->preview_ctx, l->left + 26, l->top + 8, l->left + 75, l->top + 78, 30.0f, 0.0625f, gx, gy);
    }
    r->hover_slot = hud_screen_hit(l, gx, gy);
    if (r->hover_slot < 0) r->hover_slot = -1;
    if (r->hover_slot == MC_SLOT_CLICKED_OUTSIDE) r->hover_slot = -1;
    for (i = 0; i < l->nslots; i++) {
        int sx = l->left + l->slot[i].x, sy = l->top + l->slot[i].y, idx = l->slot[i].idx;
        const McItemStack *st = mc_inventory_slot(inv, info.container_id, idx);
        int hovered = idx == r->hover_slot;

        if (l->armor_icons && idx < 46 && HUD_EMPTY_ICON[idx] != NULL &&
                (st == NULL || mc_item_stack_is_empty(st))) {
            snprintf(name, sizeof(name), "gui/sprites/container/slot/%s", HUD_EMPTY_ICON[idx]);
            hud_sprite_at(name, (float)sx, (float)sy);
        }
        if (hovered) hud_blit_sub("gui/sprites/container/slot_highlight_back", (float)(sx - 4),
            (float)(sy - 4), 24.0f, 24.0f, 0, 0, 24.0f, 24.0f, 0xFFFFFFFFU);
        {
            int di, inDrag = 0;

            for (di = 0; di < f->drag_n && f->drag_slots != NULL; di++) if (f->drag_slots[di] == idx) inDrag = 1;
            if (inDrag && carried != NULL && !mc_item_stack_is_empty(carried)) {
                /* AbstractContainerScreen.extractSlot: the preview of the quick craft in the slot */
                if (f->drag_n == 1) {
                    /* the only slot: vanilla draws nothing in it */
                } else {
                    McItemStack tmp = *carried;
                    int carry = st != NULL && !mc_item_stack_is_empty(st) ? st->count : 0;
                    int mx = mc_item_stack_max_stack_size(carried);
                    int nc = (f->drag_type == 1 ? 1 : (int)floorf((float)carried->count / (float)f->drag_n)) + carry;

                    if (mx < 1) mx = 1;
                    hud_fill((float)sx, (float)sy, (float)(sx + 16), (float)(sy + 16), 0x80FFFFFFU);
                    if (nc > mx) {
                        char s[16];

                        nc = mx;
                        tmp.count = nc;
                        hud_draw_stack(&tmp, sx, sy, 0);
                        snprintf(s, sizeof(s), "%d", nc);
                        hud_draw_text(sx + 19 - 2 - hud_text_width(s), sy + 6 + 3, s, 0xFFFFFF55U, 1);
                    } else {
                        tmp.count = nc;
                        hud_draw_stack(&tmp, sx, sy, 1);
                    }
                }
            } else {
                hud_draw_stack(st, sx, sy, 1);
            }
        }
        if (hovered) hud_blit_sub("gui/sprites/container/slot_highlight_front", (float)(sx - 4),
            (float)(sy - 4), 24.0f, 24.0f, 0, 0, 24.0f, 24.0f, 0xFFFFFFFFU);
    }
    if (carried != NULL && !mc_item_stack_is_empty(carried)) {
        McItemStack tmp = *carried;

        if (f->drag_n > 0 && f->drag_slots != NULL) {
            /* AbstractContainerScreen.recalculateQuickCraftRemaining: what stays on the cursor */
            int rem = carried->count, di, mx = mc_item_stack_max_stack_size(carried);

            for (di = 0; di < f->drag_n; di++) {
                const McItemStack *ss = mc_inventory_slot(inv, info.container_id, f->drag_slots[di]);
                int carry = ss != NULL && !mc_item_stack_is_empty(ss) ? ss->count : 0;
                int nc = (f->drag_type == 1 ? 1 : (int)floorf((float)carried->count / (float)f->drag_n)) + carry;

                if (nc > mx) nc = mx;
                rem -= nc - carry;
            }
            tmp.count = rem;
        }
        hud_draw_stack(&tmp, (int)gx - 8, (int)gy - 8, 1);
    } else if (r->hover_slot >= 0) {
        const McItemStack *st = mc_inventory_slot(inv, info.container_id, r->hover_slot);

        if (st != NULL && !mc_item_stack_is_empty(st)) {
            char text[160];
            int tw, tx, ty;

            hud_item_display_name(mc_item_key(st->item_id), text, sizeof(text));
            tw = hud_text_width(text);
            tx = (int)gx + 12;
            ty = (int)gy - 12;
            if (tx + tw + 4 > gw) tx -= 28 + tw;
            if (ty < 4) ty = 4;
            hud_fill((float)(tx - 3), (float)(ty - 4), (float)(tx + tw + 3), (float)(ty + 12), 0xF0100010U);
            hud_fill((float)(tx - 3), (float)(ty - 3), (float)(tx - 2), (float)(ty + 11), 0x505000FFU);
            hud_fill((float)(tx + tw + 2), (float)(ty - 3), (float)(tx + tw + 3), (float)(ty + 11), 0x505000FFU);
            hud_fill((float)(tx - 3), (float)(ty - 3), (float)(tx + tw + 3), (float)(ty - 2), 0x505000FFU);
            hud_fill((float)(tx - 3), (float)(ty + 10), (float)(tx + tw + 3), (float)(ty + 11), 0x5028007FU);
            hud_draw_text(tx, ty, text, 0xFFFFFFFFU, 1);
        }
    }
}

/* Which container screen (if any) is up for this inventory state. */
static int hud_active_layout(McInventory *inv, int screen_requested, int gw, int gh,
    HudScreenLayout *l)
{
    McMenuInfo info;

    mc_inventory_menu(inv, &info);
    if (info.menu_type == MC_MENU_INVENTORY && !screen_requested) return 0;
    hud_screen_layout(info.menu_type, info.slot_count, l);
    if (l->valid) hud_screen_place(l, gw, gh);
    return 1;
}

/* Builds the whole HUD: main is drawn with the atlas, cross with the inverting
 * blend of the crosshair. Positions are framebuffer pixels. */
/* BossHealthOverlay.extractRenderState: the bars (182x5, a background then the progress width, a notched overlay on both) with the name
 * centred above, stacked 19 apart from y 12 until a third of the screen height */
static void hud_draw_boss_bars(const McClientState *st, int gw, int gh)
{
    static const char *const col[7] = {"pink", "blue", "red", "green", "yellow", "purple", "white"};
    static const int notch[5] = {0, 6, 10, 12, 20};
    size_t n, i;
    int y = 12;

    if (st == NULL) return;
    n = mc_client_state_boss_bar_count(st);
    for (i = 0; i < n; i++) {
        McBossBar bar;
        char name[96];
        int x = gw / 2 - 91, width, pass;
        float prog;

        if (!mc_client_state_boss_bar_at(st, i, &bar)) continue;
        prog = mc_client_state_boss_bar_progress(st, i);
        width = (int)floorf(prog * 182.0f);
        for (pass = 0; pass < 2; pass++) {
            int w = pass == 0 ? 182 : width;
            int c = bar.color >= 0 && bar.color < 7 ? (int)bar.color : 0;

            if (w <= 0) continue;
            snprintf(name, sizeof(name), "gui/sprites/boss_bar/%s_%s", col[c], pass == 0 ? "background" : "progress");
            hud_blit_sub(name, (float)x, (float)y, (float)w, 5.0f, 0.0f, 0.0f, (float)w, 5.0f, 0xFFFFFFFFU);
            if (bar.overlay > 0 && bar.overlay < 5) {
                snprintf(name, sizeof(name), "gui/sprites/boss_bar/notched_%d_%s", notch[bar.overlay], pass == 0 ? "background" : "progress");
                hud_blit_sub(name, (float)x, (float)y, (float)w, 5.0f, 0.0f, 0.0f, (float)w, 5.0f, 0xFFFFFFFFU);
            }
        }
        if (bar.name != NULL) {
            /* a translatable name ("entity.minecraft.wither") goes through the language file */
            const char *shown = bar.name, *tr = strncmp(bar.name, "entity.", 7) == 0 || strncmp(bar.name, "block.", 6) == 0 ? hud_lang_get(bar.name) : NULL;
            int tw;

            if (tr != NULL) shown = tr;
            tw = hud_text_width(shown);
            hud_draw_text(gw / 2 - tw / 2, y - 9, shown, 0xFFFFFFFFU, 1);
        }
        y += 19;
        if (y >= gh / 3) break;
    }
}

static void hud_build(HMesher *m, HudBatch *main, HudBatch *cross, const HudFrame *f, HudResult *r)
{
    McInventory *inv = f->inv;
    int gw, gh, i, selected;
    size_t start;
    McMenuInfo info;

    memset(r, 0, sizeof(*r));
    r->scale = hud_gui_scale(f->w, f->h);
    gw = hud_gui_dim(f->w, r->scale);
    gh = hud_gui_dim(f->h, r->scale);
    r->gw = gw; r->gh = gh;
    r->hover_slot = -1;
    hud_mesher = m;
    hud_batch = main;
    if (inv == NULL || !f->show_hud) {
        if (f->f3_left != NULL && f->f3_right != NULL) {
            int k;

            hf3_draw(f->f3_left, f->f3_right, gw, 1);
            for (k = 0; k < (int)main->n; k++) {
                main->v[k].x *= (float)r->scale;
                main->v[k].y *= (float)r->scale;
            }
        }
        hud_batch = NULL;
        return;
    }
    if (f->draw_hands) {
        HHandsView hv = f->hand_view;

        hv.gw = gw; hv.gh = gh;
        hv.aspect = (float)f->w / (float)f->h;
        hh_draw(&f->hand_in, f->hand_item, &hv);
    }
    start = main->n;
    (void)start;
    selected = mc_inventory_selected_slot(inv);
    mc_inventory_menu(inv, &info);
    {
        int gm = f->vit.game_mode, sx, sy, ix, iy;
        int survival = gm == MC_GAME_MODE_SURVIVAL || gm == MC_GAME_MODE_ADVENTURE;

        if (gm != MC_GAME_MODE_SPECTATOR) {
            hud_hotbar_pos(gw, gh, &sx, &sy);
            hud_sprite_at("gui/sprites/hud/hotbar", (float)sx, (float)sy);
            {
                const McItemStack *off = mc_inventory_item(inv, MC_INVENTORY_SLOT_OFFHAND);

                if (off != NULL && !mc_item_stack_is_empty(off)) {
                    hud_offhand_pos(gw, gh, &sx, &sy, &ix, &iy);
                    hud_sprite_at("gui/sprites/hud/hotbar_offhand_left", (float)sx, (float)sy);
                    hud_draw_stack(off, ix, iy, 1);
                }
            }
            hud_selection_pos(gw, gh, selected, &sx, &sy);
            hud_sprite_at("gui/sprites/hud/hotbar_selection", (float)sx, (float)sy);
            for (i = 0; i < HUD_HOTBAR_SLOTS; i++) {
                hud_hotbar_item_pos(gw, gh, i, &ix, &iy);
                hud_draw_stack(mc_inventory_item(inv, i), ix, iy, 1);
            }
        }
        if (survival) hud_draw_status(f, gw, gh, inv);
    }
    if (hud_active_layout(inv, f->screen, gw, gh, &r->layout)) {
        r->screen_active = 1;
        hud_draw_container(f, r, inv, gw, gh);
    }
    hud_draw_boss_bars(f->cstate, gw, gh);
    if (f->chat != NULL) hc_draw_all(f->chat, gw, gh);
    if (f->f3_left != NULL && f->f3_right != NULL) hf3_draw(f->f3_left, f->f3_right, gw, 1);
    for (i = 0; i < (int)main->n; i++) {
        main->v[i].x *= (float)r->scale;
        main->v[i].y *= (float)r->scale;
    }
    hud_batch = cross;
    if (!r->screen_active && (f->chat == NULL || f->chat->screen == HC_SCREEN_NONE)) {
        size_t n0 = cross->n;
        int k;

        hud_sprite_at("gui/sprites/hud/crosshair", (float)((gw - 15) / 2), (float)((gh - 15) / 2));
        if (f->show_hud && f->vit.game_mode != MC_GAME_MODE_SPECTATOR) {
            /* Hud.extractCrosshair: the attack indicator under the crosshair (AttackIndicatorStatus.CROSSHAIR) */
            float ix = (float)(gw / 2 - 8), iy = (float)(gh / 2 - 7 + 16);

            if (f->attack_full) {
                hud_sprite_at("gui/sprites/hud/crosshair_attack_indicator_full", ix, iy);
            } else if (f->attack_scale < 1.0f) {
                float progress = (float)(int)(f->attack_scale * 17.0f);

                hud_sprite_at("gui/sprites/hud/crosshair_attack_indicator_background", ix, iy);
                if (progress > 0.0f) {
                    hud_blit_sub("gui/sprites/hud/crosshair_attack_indicator_progress", ix, iy, progress, 4.0f, 0.0f, 0.0f,
                        progress, 4.0f, 0xFFFFFFFFU);
                }
            }
        }
        for (k = (int)n0; k < (int)cross->n; k++) {
            cross->v[k].x *= (float)r->scale;
            cross->v[k].y *= (float)r->scale;
        }
    }
    hud_batch = NULL;
}

/* The destroy stage overlay of a block being broken: a slightly grown cube whose
 * faces carry the destroy_stage_N texture (the real overlay follows the block's
 * shape; the cube is exact for full blocks). uv is u0, v0, u1, v1. */
static void hud_emit_crumble(HVertexBuf *buf, int bx, int by, int bz, const float uv[4])
{
    int d, i, c;
    const double lo[3] = {bx - 0.002, by - 0.002, bz - 0.002};
    const double hi[3] = {bx + 1.002, by + 1.002, bz + 1.002};

    for (d = 0; d < 6; d++) {
        HVertex vt[4];

        for (i = 0; i < 4; i++) {
            double pc[3];

            for (c = 0; c < 3; c++) pc[c] = FACE_CORNER[d][i][c] ? hi[c] : lo[c];
            hv_set(buf, &vt[i], pc[0], pc[1], pc[2], i < 2 ? uv[0] : uv[2],
                (i == 0 || i == 3) ? uv[1] : uv[3], 255.0f, 255.0f, 255.0f, 255, 255.0f, 255.0f);
        }
        vbuf_push(buf, vt);
    }
}

/* registry id of an item by name (0 when unknown); cached */
static int hud_item_by_key(const char *key)
{
    static int cached_id = -1;
    int i;

    if (cached_id >= 0) return cached_id;
    cached_id = 0;
    for (i = 1; i < 1658; i++) {
        const char *k = mc_item_key(i);

        if (k != NULL && strcmp(k, key) == 0) { cached_id = i; break; }
    }
    return cached_id;
}

/* ---- dropped items: ItemEntityRenderer, ItemClusterRenderState, ItemEntity ---- */

/* Mth.sin: the 65536 entry table of floats the client indexes with a fixed point angle */
static float hud_mth_sin(double x)
{
    static float table[65536];
    static int ready;

    if (!ready) {
        int i;

        for (i = 0; i < 65536; i++) table[i] = (float)sin((double)i / 10430.378350470453);
        ready = 1;
    }
    return table[(int)((uint64_t)(int64_t)(x * 10430.378350470453) & 65535U)];
}

/* java.util.Random as LegacyRandomSource (RandomSource.create(seed)): the 48 bit LCG */
typedef struct { uint64_t seed; } HJRand;

static void hjr_set_seed(HJRand *r, int64_t seed)
{
    r->seed = ((uint64_t)seed ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1ULL);
}

static int32_t hjr_next(HJRand *r, int bits)
{
    r->seed = (r->seed * 0x5DEECE66DULL + 11ULL) & ((1ULL << 48) - 1ULL);
    return (int32_t)(r->seed >> (48 - bits));
}

/* BitRandomSource.nextFloat */
static float hjr_next_float(HJRand *r)
{
    return (float)hjr_next(r, 24) * 5.9604645E-8f;
}

/* ItemEntity.bobOffs: the client random of a new entity (Entity.random, a unique seed in
 * the real client: here the entity id mixed, so that a screenshot repeats) */
static float hud_item_bob_offset(int32_t entity_id)
{
    HJRand r;

    hjr_set_seed(&r, (int64_t)((uint64_t)(int64_t)entity_id * 0x9E3779B97F4A7C15ULL + 0x2545F4914F6CDD1DULL));
    return hjr_next_float(&r) * 3.14159274101257324f * 2.0f;
}

/* ItemClusterRenderState.getRenderedAmount */
static int hud_item_rendered_amount(int count)
{
    if (count <= 1) return 1;
    if (count <= 16) return 2;
    if (count <= 32) return 3;
    return count <= 48 ? 4 : 5;
}

/* ItemStackRenderState.getModelBoundingBox: the extent of the model vertices after the
 * "ground" display transform (all zero for an empty model) */
static void hud_item_bbox(const HItemMesh *mesh, float mn[3], float mx[3])
{
    int pi, qi, k, c, any = 0;

    for (c = 0; c < 3; c++) { mn[c] = 0.0f; mx[c] = 0.0f; }
    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];

        for (qi = 0; qi < part->nq; qi++) {
            for (k = 0; k < 4; k++) {
                float t[3];

                hud_display_point(&part->disp[HD_GROUND], part->q[qi].p[k], t);
                for (c = 0; c < 3; c++) {
                    if (!any || t[c] < mn[c]) mn[c] = t[c];
                    if (!any || t[c] > mx[c]) mx[c] = t[c];
                }
                any = 1;
            }
        }
    }
}

typedef struct {
    int n;               /* copies submitted: the rendered amount */
    float off[5][3];     /* the translation of every copy, in the spun frame of the entity */
} HItemCluster;

/* ItemEntityRenderer.submitMultipleFromCount: the offsets of the copies of a stack. The
 * random is seeded with the item id (+ damage) so a stack looks the same every frame; a
 * model deeper than 1/16 gets random 3D offsets, a flat one is laid out along z. */
static void hud_item_cluster(float model_depth, int count, int seed, HItemCluster *cl)
{
    HJRand r;
    int amount = hud_item_rendered_amount(count), i;

    memset(cl, 0, sizeof(*cl));
    cl->n = amount;
    hjr_set_seed(&r, (int64_t)seed);
    if (model_depth > 0.0625f) {
        for (i = 1; i < amount; i++) {
            float xo = (hjr_next_float(&r) * 2.0f - 1.0f) * 0.15f;
            float yo = (hjr_next_float(&r) * 2.0f - 1.0f) * 0.15f;
            float zo = (hjr_next_float(&r) * 2.0f - 1.0f) * 0.15f;

            cl->off[i][0] = xo; cl->off[i][1] = yo; cl->off[i][2] = zo;
        }
    } else {
        float offset_z = model_depth * 1.5f;
        float z = -(offset_z * (float)(amount - 1) / 2.0f);

        cl->off[0][2] = z;
        z += offset_z;
        for (i = 1; i < amount; i++) {
            float xo = (hjr_next_float(&r) * 2.0f - 1.0f) * 0.15f * 0.5f;
            float yo = (hjr_next_float(&r) * 2.0f - 1.0f) * 0.15f * 0.5f;

            cl->off[i][0] = xo; cl->off[i][1] = yo; cl->off[i][2] = z;
            z += offset_z;
        }
    }
}

/* The pose of a model point of a dropped item: the display transform, the copy offset, the
 * spin about Y (Axis.YP) and the lift (bob + minOffsetY). */
static void hud_item_point(const HDisp *d, const float p[3], const float copy[3], float spin, float lift,
    float out[3])
{
    float t[3], cs = cosf(spin), sn = sinf(spin);
    int c;

    hud_display_point(d, p, t);
    for (c = 0; c < 3; c++) t[c] += copy[c];
    out[0] = t[0] * cs + t[2] * sn;
    out[1] = t[1] + lift;
    out[2] = -t[0] * sn + t[2] * cs;
}

/* ItemEntityRenderer.submit before the copies: the lift (bob + minOffsetY, the model's lowest point
 * resting 1/16 above the feet), the spin (ItemEntity.getSpin) and the depth of the model box */
static void hud_item_frame(const HItemMesh *mesh, float age, float bob_offs, float *lift, float *spin, float *depth)
{
    float mn[3], mx[3], min_offset_y, bob, swing;

    hud_item_bbox(mesh, mn, mx);
    min_offset_y = -mn[1] + 0.0625f;
    swing = hud_mth_sin((double)(age / 10.0f + bob_offs)) * 0.1f;   /* two statements: no fused multiply-add */
    bob = swing + 0.1f;
    *spin = age / 20.0f + bob_offs;
    *lift = bob + min_offset_y;
    *depth = mx[2] - mn[2];
}

/* ItemEntityRenderer.submit: the cluster of copies of a dropped item at the world position
 * of the entity (feet). age is ageInTicks (tickCount + partial), bob_offs the per-entity
 * ItemEntity.bobOffs, count the stack size, seed the ItemClusterRenderState seed, sky and
 * blk the light (0..15) at the entity. Quads go into buf. */
static void hud_emit_item_entity(HVertexBuf *buf, const HItemMesh *mesh, double x, double y, double z,
    float age, float bob_offs, int count, int seed, int sky, int blk)
{
    float spin, lift, depth;
    HItemCluster cl;
    int ci, pi, qi, k, c;

    hud_item_frame(mesh, age, bob_offs, &lift, &spin, &depth);
    hud_item_cluster(depth, count, seed, &cl);

    for (ci = 0; ci < cl.n; ci++) {
        for (pi = 0; pi < mesh->np; pi++) {
            const HItemPart *part = &mesh->part[pi];
            const HDisp *d = &part->disp[HD_GROUND];

            for (qi = 0; qi < part->nq; qi++) {
                const Quad *q = &part->q[qi];
                float w[4][3], e1[3], e2[3], n[3], len, shade;
                uint32_t tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
                HVertex vt[4];

                for (k = 0; k < 4; k++) hud_item_point(d, q->p[k], cl.off[ci], spin, lift, w[k]);
                for (c = 0; c < 3; c++) { e1[c] = w[1][c] - w[0][c]; e2[c] = w[2][c] - w[1][c]; }
                n[0] = e1[1] * e2[2] - e1[2] * e2[1];
                n[1] = e1[2] * e2[0] - e1[0] * e2[2];
                n[2] = e1[0] * e2[1] - e1[1] * e2[0];
                len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (len < 1e-8f) continue;
                for (c = 0; c < 3; c++) n[c] /= len;
                shade = hud_diffuse(n, HUD_LIGHT_ITEMS_3D[0], HUD_LIGHT_ITEMS_3D[1]);
                for (k = 0; k < 4; k++) {
                    hv_set(buf, &vt[k], x + (double)w[k][0], y + (double)w[k][1], z + (double)w[k][2],
                        q->uv[k][0], q->uv[k][1], (float)((tint >> 16) & 255U) * shade,
                        (float)((tint >> 8) & 255U) * shade, (float)(tint & 255U) * shade, 255,
                        (float)sky * 17.0f, (float)blk * 17.0f);
                }
                vbuf_push(buf, vt);
            }
        }
    }
}

/* ShadowFeatureRenderer.prepare: the blob shadow of one piece (the top of the block below
 * the entity) as a quad of the shadow texture (uv = the sprite u0 v0 u1 v1 in the atlas).
 * rx, ry, rz is the piece corner relative to the entity, [x0,x1] x [z0,z1] its extent (the
 * block, here clipped to the shadow square, which is clear outside it), radius the shadow
 * radius, alpha 0..1. The quad is lifted a little off the block top (the view offset
 * layering of the real render type). */
static void hud_emit_shadow_piece(HVertexBuf *buf, double ex, double ey, double ez, float rx0, float rx1,
    float ry, float rz0, float rz1, float radius, float alpha, const float uv[4])
{
    float cx0 = rx0 < -radius ? -radius : rx0, cx1 = rx1 > radius ? radius : rx1;
    float cz0 = rz0 < -radius ? -radius : rz0, cz1 = rz1 > radius ? radius : rz1;
    float xs[4], zs[4], u[4], v[4];
    HVertex vt[4];
    int k;

    if (cx1 <= cx0 || cz1 <= cz0 || alpha <= 0.0f) return;
    xs[0] = cx0; zs[0] = cz0; xs[1] = cx0; zs[1] = cz1; xs[2] = cx1; zs[2] = cz1; xs[3] = cx1; zs[3] = cz0;
    for (k = 0; k < 4; k++) {
        /* -x / 2 / radius + 0.5 (the texture is mirrored by the sign) */
        u[k] = uv[0] + (-xs[k] / 2.0f / radius + 0.5f) * (uv[2] - uv[0]);
        v[k] = uv[1] + (-zs[k] / 2.0f / radius + 0.5f) * (uv[3] - uv[1]);
        hv_set(buf, &vt[k], ex + (double)xs[k], ey + (double)ry + 0.002, ez + (double)zs[k], u[k], v[k], 255.0f,
            255.0f, 255.0f, (int)(alpha * 255.0f + 0.5f), 255.0f, 255.0f);
    }
    vbuf_push(buf, vt);
}

/* One piece of an entity shadow (EntityRenderState.ShadowPiece), relative to the entity: the top
 * of a block below it, its x and z extent, its y, and the alpha. */
typedef struct { float x0, x1, y, z0, z1, alpha; } HShadowPiece;

/* the eye height of a dropped item entity (EntityDimensions 0.25 x 0.25: 0.25 * 0.85): the point
 * whose block gives the light of the item (Entity.getLightProbePosition is the eye position) */
#define ITEM_EYE_HEIGHT 0.2125

/* Player.getEyeHeight of a pose (EntityDimensions of the player poses) */
static double hud_player_eye(int32_t pose)
{
    switch (pose) {
    case MC_POSE_CROUCHING: return 1.27;
    case MC_POSE_FALL_FLYING: case MC_POSE_SWIMMING: case MC_POSE_SPIN_ATTACK: return 0.4;
    case MC_POSE_SLEEPING: case MC_POSE_DYING: return 0.2;
    default: return 1.62;
    }
}

/* The eye height of a collector that is not the local player: a player by its box (0.6 x 1.8 stands,
 * 1.5 crouches), else the default of EntityDimensions, 0.85 of the height */
static double hud_entity_eye(const McEntityState *e)
{
    if (fabs((double)e->width - 0.6) < 1e-3 && fabs((double)e->height - 1.8) < 1e-3) return hud_player_eye(e->pose);
    if (fabs((double)e->width - 0.6) < 1e-3 && fabs((double)e->height - 1.5) < 1e-3) return 1.27;
    return (double)e->height * 0.85;
}

/* EntityRenderer.getPackedLightCoords: the sky and block light at a point (15 and 0 outside the
 * light data) */
static void hud_entity_light(const McWorld *world, double x, double y, double z, int *sky, int *blk)
{
    int32_t s = 15, b = 0;

    if (!mc_world_light(world, (int32_t)floor(x), (int32_t)floor(y), (int32_t)floor(z), &s, &b)) { s = 15; b = 0; }
    *sky = s; *blk = b;
}

/* EntityRenderer.extractShadow: the blob shadow pieces of an entity at (ex, ey, ez), dist_sq from
 * the camera, shadowRadius and shadowStrength of its renderer. Overworld light curve, no sky
 * darkening. A block below counts when it fills its cell and hides its neighbours (the
 * collision shape test is the mesher's occlusion mask), a shape is the unit cube. */
static int hud_shadow_pieces(HMesher *m, const McWorld *world, double ex, double ey, double ez, double dist_sq,
    float radius, float strength, HShadowPiece *out, int max)
{
    float pow_ = (float)((1.0 - dist_sq / 256.0) * (double)strength), depth;
    int x0, x1, z0, z1, y0, y1, x, y, z, n = 0;

    if (radius <= 0.0f || pow_ <= 0.0f) return 0;
    x0 = (int)floor(ex - (double)radius); x1 = (int)floor(ex + (double)radius);
    z0 = (int)floor(ez - (double)radius); z1 = (int)floor(ez + (double)radius);
    depth = pow_ / 0.5f - 1.0f;
    if (depth > radius) depth = radius;
    y0 = (int)floor(ey - (double)depth); y1 = (int)floor(ey);
    for (z = z0; z <= z1; z++) {
        for (x = x0; x <= x1; x++) {
            for (y = y0; y <= y1; y++) {
                float power = pow_ - (float)(ey - (double)y) * 0.5f, v, curved, alpha;
                int32_t sky = 0, blk = 0;
                int bright, below = mc_world_get_block(world, x, y - 1, z);

                if (below < 0 || hm_state_quads(m, below) == 0) continue;
                if (!mc_world_light(world, x, y, z, &sky, &blk)) continue;
                bright = sky > blk ? sky : blk;
                if (bright <= 3 || hm_state_occlusion(m, below) != 63) continue;
                v = (float)bright / 15.0f;
                curved = v / (4.0f - 3.0f * v);
                alpha = power * 0.5f * curved;
                alpha = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
                if (n < max) {
                    out[n].x0 = (float)((double)x - ex); out[n].x1 = out[n].x0 + 1.0f;
                    out[n].y = (float)((double)y - ey);
                    out[n].z0 = (float)((double)z - ez); out[n].z1 = out[n].z0 + 1.0f;
                    out[n].alpha = alpha;
                    n++;
                }
            }
        }
    }
    return n;
}

/* ===== HUD END ===== */

/* ===== PLAYER MODEL BEGIN ===== */
/* F5 camera and the player model of 26.3 (PlayerModel / HumanoidModel, the
 * LivingEntityRenderer state and the third-person Camera), ported from the
 * real classes. Everything between the PLAYER MODEL markers is pure C: the
 * Objective-C part only calls pm_* from a few hooks (key F5, camera set-up,
 * the entity draw loop and the packet callback). tests/high_model_test.c checks
 * the animation, geometry and camera numbers against tools/model_oracle. */

#define PM_PLAYER_TYPE 159          /* BuiltInRegistries.ENTITY_TYPE id of minecraft:player */
#define PM_MAX_PLAYERS 256

static const float PM_PI = 3.14159265358979323846f;
static const float PM_DEG = (float)(3.14159265358979323846 / 180.0);

/* ---- Mth (floats exactly as Java does them) ---- */

static float pm_sin_tab[65536];
static int pm_tab_ready;

static void pm_init_tables(void)
{
    int i;

    if (pm_tab_ready) return;
    for (i = 0; i < 65536; i++) pm_sin_tab[i] = (float)sin((double)i / 10430.378350470453);
    pm_tab_ready = 1;
}

static float pm_sin(double x)
{
    pm_init_tables();
    return pm_sin_tab[(int)((long long)(x * 10430.378350470453) & 65535LL)];
}

static float pm_cos(double x)
{
    pm_init_tables();
    return pm_sin_tab[(int)((long long)(x * 10430.378350470453 + 16384.0) & 65535LL)];
}

static float pm_sqrtf(float x) { return (float)sqrt((double)x); }
static float pm_lerp(float a, float p0, float p1) { return p0 + a * (p1 - p0); }
static double pm_lerpd(double a, double p0, double p1) { return p0 + a * (p1 - p0); }
static float pm_clamp(float v, float lo, float hi) { return v < lo ? lo : (v < hi ? v : hi); }
static int pm_sign(float x) { return x == 0.0f ? 0 : (x > 0.0f ? 1 : -1); }

static float pm_wrap_degrees(float angle)
{
    float n = fmodf(angle, 360.0f);

    if (n >= 180.0f) n -= 360.0f;
    if (n < -180.0f) n += 360.0f;
    return n;
}

static double pm_wrap_degrees_d(double angle)
{
    double n = fmod(angle, 360.0);

    if (n >= 180.0) n -= 360.0;
    if (n < -180.0) n += 360.0;
    return n;
}

static double pm_rot_lerp_d(double a, double from, double to) { return from + a * pm_wrap_degrees_d(to - from); }

static float pm_rot_lerp(float a, float from, float to) { return from + a * pm_wrap_degrees(to - from); }

static float pm_rot_lerp_rad(float a, float from, float to)
{
    float diff = to - from;

    while (diff < -PM_PI) diff += (float)(3.14159265358979323846 * 2);
    while (diff >= PM_PI) diff -= (float)(3.14159265358979323846 * 2);
    return from + a * diff;
}

static float pm_ease_out_quart(float x)
{
    float t = 1.0f - x;

    return 1.0f - (t * t) * (t * t);
}

/* ---- the pose of the seven animated parts ---- */

enum { PM_HEAD, PM_BODY, PM_RARM, PM_LARM, PM_RLEG, PM_LLEG, PM_NPARTS };

typedef struct {
    float x, y, z, rx, ry, rz;
} PmPart;

typedef struct {
    PmPart p[PM_NPARTS];
} PmPose;

/* HumanoidModel.ArmPose ordinals */
enum { PM_ARM_EMPTY, PM_ARM_ITEM, PM_ARM_BLOCK, PM_ARM_BOW, PM_ARM_TRIDENT, PM_ARM_CROSSBOW_CHARGE,
    PM_ARM_CROSSBOW_HOLD, PM_ARM_SPYGLASS, PM_ARM_TOOT_HORN, PM_ARM_BRUSH, PM_ARM_SPEAR };

/* The AvatarRenderState fields HumanoidModel.setupAnim reads. */
typedef struct {
    float swimAmount, xRot, yRot;
    int isFallFlying;
    float walkPos, walkSpeed, speedValue;
    int isPassenger, isUsingItem;
    int useHand;               /* 0 main, 1 off */
    int mainArm;               /* 0 right, 1 left */
    int rightPose, leftPose;
    float maxCharge, ticksUsing;
    int isCrouching;
    float ageInTicks;
    float swingAnimation;
    int swingHand;             /* -1 no current swing, 0 main, 1 off */
    int swingType;             /* SwingAnimationType: 0 none, 1 whack, 2 stab */
    float ageScale;
    /* mobs (ENTITY MODELS region): keep the pose the caller loaded; 1 zombie arms, 2 aggressive skeleton arms */
    int keepPose, mobArms, aggressive, isBabyMob, hasMainItem, holdingBow;
} PmState;

static void pm_pose_reset(PmPose *po)
{
    memset(po, 0, sizeof(*po));
    po->p[PM_RARM].x = -5.0f; po->p[PM_RARM].y = 2.0f;
    po->p[PM_LARM].x = 5.0f;  po->p[PM_LARM].y = 2.0f;
    po->p[PM_RLEG].x = -1.9f; po->p[PM_RLEG].y = 12.0f;
    po->p[PM_LLEG].x = 1.9f;  po->p[PM_LLEG].y = 12.0f;
}

static int pm_two_handed(int pose)
{
    return pose == PM_ARM_BOW || pose == PM_ARM_CROSSBOW_CHARGE || pose == PM_ARM_CROSSBOW_HOLD;
}

static int pm_affects_offhand(int pose)
{
    return pm_two_handed(pose) || pose == PM_ARM_TRIDENT;
}

static float pm_quadratic_arm(float x) { return -65.0f * x + x * x; }

static void pm_pose_blocking_arm(PmPose *po, PmPart *arm, int right)
{
    arm->rx = arm->rx * 0.5f - 0.9424779f
        + pm_clamp(po->p[PM_HEAD].rx, (float)(-3.14159265358979323846 * 4.0 / 9.0), 0.43633232f);
    arm->ry = (right ? -30.0f : 30.0f) * PM_DEG
        + pm_clamp(po->p[PM_HEAD].ry, (float)(-3.14159265358979323846 / 6), (float)(3.14159265358979323846 / 6));
}

static void pm_pose_arm(const PmState *st, PmPose *po, int right)
{
    PmPart *arm = &po->p[right ? PM_RARM : PM_LARM];
    PmPart *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM];
    const PmPart *head = &po->p[PM_HEAD];
    int pose = right ? st->rightPose : st->leftPose;

    switch (pose) {
    case PM_ARM_EMPTY:
        arm->ry = 0.0f;
        break;
    case PM_ARM_ITEM:
        arm->rx = arm->rx * 0.5f - (float)(3.14159265358979323846 / 10);
        arm->ry = 0.0f;
        break;
    case PM_ARM_BLOCK:
        pm_pose_blocking_arm(po, arm, right);
        break;
    case PM_ARM_BOW:
        if (right) {
            rarm->ry = -0.1f + head->ry;
            larm->ry = 0.1f + head->ry + 0.4f;
        } else {
            rarm->ry = -0.1f + head->ry - 0.4f;
            larm->ry = 0.1f + head->ry;
        }
        rarm->rx = (float)(-3.14159265358979323846 / 2) + head->rx;
        larm->rx = (float)(-3.14159265358979323846 / 2) + head->rx;
        break;
    case PM_ARM_TRIDENT:
        arm->rx = arm->rx * 0.5f - PM_PI;
        arm->ry = 0.0f;
        break;
    case PM_ARM_CROSSBOW_CHARGE: {
        PmPart *holding = right ? rarm : larm;
        PmPart *pulling = right ? larm : rarm;
        float useTicks = pm_clamp(st->ticksUsing, 0.0f, st->maxCharge);
        float alpha = useTicks / st->maxCharge;

        holding->ry = right ? -0.8f : 0.8f;
        holding->rx = -0.97079635f;
        pulling->rx = holding->rx;
        pulling->ry = pm_lerp(alpha, 0.4f, 0.85f) * (right ? 1 : -1);
        pulling->rx = pm_lerp(alpha, pulling->rx, (float)(-3.14159265358979323846 / 2));
        break;
    }
    case PM_ARM_CROSSBOW_HOLD: {
        PmPart *holding = right ? rarm : larm;
        PmPart *shooting = right ? larm : rarm;

        holding->ry = (right ? -0.3f : 0.3f) + head->ry;
        shooting->ry = (right ? 0.6f : -0.6f) + head->ry;
        holding->rx = (float)(-3.14159265358979323846 / 2) + head->rx + 0.1f;
        shooting->rx = -1.5f + head->rx;
        break;
    }
    case PM_ARM_SPYGLASS:
        arm->rx = pm_clamp(head->rx - 1.9198622f - (st->isCrouching ? (float)(3.14159265358979323846 / 12) : 0.0f),
            -2.4f, 3.3f);
        arm->ry = right ? head->ry - (float)(3.14159265358979323846 / 12) : head->ry + (float)(3.14159265358979323846 / 12);
        break;
    case PM_ARM_TOOT_HORN:
        arm->rx = pm_clamp(head->rx, -1.2f, 1.2f) - 1.4835298f;
        arm->ry = right ? head->ry - (float)(3.14159265358979323846 / 6) : head->ry + (float)(3.14159265358979323846 / 6);
        break;
    case PM_ARM_BRUSH:
        arm->rx = arm->rx * 0.5f - (float)(3.14159265358979323846 / 5);
        arm->ry = 0.0f;
        break;
    default:
        break;   /* SPEAR: SpearAnimations are not ported */
    }
}

static void pm_attack_animation(const PmState *st, PmPose *po)
{
    PmPart *head = &po->p[PM_HEAD], *body = &po->p[PM_BODY], *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM];
    int swingArm;
    float ageScale;

    if (st->swingAnimation <= 0.0f || st->swingHand < 0) return;
    swingArm = st->swingHand == 0 ? st->mainArm : 1 - st->mainArm;   /* InteractionHand.asArm */
    body->ry = pm_sin((double)(pm_sqrtf(st->swingAnimation) * (float)(3.14159265358979323846 * 2))) * 0.2f;
    if (swingArm == 1) body->ry *= -1.0f;
    ageScale = st->ageScale;
    rarm->z = pm_sin((double)body->ry) * 5.0f * ageScale;
    rarm->x = -pm_cos((double)body->ry) * 5.0f * ageScale;
    larm->z = -pm_sin((double)body->ry) * 5.0f * ageScale;
    larm->x = pm_cos((double)body->ry) * 5.0f * ageScale;
    rarm->ry = rarm->ry + body->ry;
    larm->ry = larm->ry + body->ry;
    larm->rx = larm->rx + body->ry;
    if (st->swingType == 1) {
        float aa = pm_sin((double)(pm_ease_out_quart(st->swingAnimation) * PM_PI));
        float bb = pm_sin((double)(st->swingAnimation * PM_PI)) * -(head->rx - 0.7f) * 0.75f;
        PmPart *attack = swingArm == 1 ? larm : rarm;

        attack->rx -= aa * 1.2f + bb;
        attack->ry = attack->ry + body->ry * 2.0f;
        attack->rz = attack->rz + pm_sin((double)(st->swingAnimation * PM_PI)) * -0.4f;
    }
}

static void pm_swim_animation(const PmState *st, PmPose *po, float animationPos, float swimAmount)
{
    PmPart *head = &po->p[PM_HEAD], *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM];
    float swimPos, rightAmt, leftAmt;
    int swingArm = st->swingHand < 0 ? -1 : (st->swingHand == 0 ? st->mainArm : 1 - st->mainArm);

    if (!st->isFallFlying) head->rx = pm_rot_lerp_rad(swimAmount, head->rx, (float)(-3.14159265358979323846 / 4));
    swimPos = fmodf(animationPos, 26.0f);
    rightAmt = st->rightPose != PM_ARM_SPEAR && swingArm != 0 ? swimAmount : 0.0f;
    leftAmt = st->leftPose != PM_ARM_SPEAR && swingArm != 1 ? swimAmount : 0.0f;
    if (!st->isUsingItem) {
        if (swimPos < 14.0f) {
            larm->rx = pm_rot_lerp_rad(leftAmt, larm->rx, 0.0f);
            rarm->rx = pm_lerp(rightAmt, rarm->rx, 0.0f);
            larm->ry = pm_rot_lerp_rad(leftAmt, larm->ry, PM_PI);
            rarm->ry = pm_lerp(rightAmt, rarm->ry, PM_PI);
            larm->rz = pm_rot_lerp_rad(leftAmt, larm->rz,
                PM_PI + 1.8707964f * pm_quadratic_arm(swimPos) / pm_quadratic_arm(14.0f));
            rarm->rz = pm_lerp(rightAmt, rarm->rz,
                PM_PI - 1.8707964f * pm_quadratic_arm(swimPos) / pm_quadratic_arm(14.0f));
        } else if (swimPos >= 14.0f && swimPos < 22.0f) {
            float in = (swimPos - 14.0f) / 8.0f;

            larm->rx = pm_rot_lerp_rad(leftAmt, larm->rx, (float)(3.14159265358979323846 / 2) * in);
            rarm->rx = pm_lerp(rightAmt, rarm->rx, (float)(3.14159265358979323846 / 2) * in);
            larm->ry = pm_rot_lerp_rad(leftAmt, larm->ry, PM_PI);
            rarm->ry = pm_lerp(rightAmt, rarm->ry, PM_PI);
            larm->rz = pm_rot_lerp_rad(leftAmt, larm->rz, 5.012389f - 1.8707964f * in);
            rarm->rz = pm_lerp(rightAmt, rarm->rz, 1.2707963f + 1.8707964f * in);
        } else if (swimPos >= 22.0f && swimPos < 26.0f) {
            float in = (swimPos - 22.0f) / 4.0f;

            larm->rx = pm_rot_lerp_rad(leftAmt, larm->rx,
                (float)(3.14159265358979323846 / 2) - (float)(3.14159265358979323846 / 2) * in);
            rarm->rx = pm_lerp(rightAmt, rarm->rx,
                (float)(3.14159265358979323846 / 2) - (float)(3.14159265358979323846 / 2) * in);
            larm->ry = pm_rot_lerp_rad(leftAmt, larm->ry, PM_PI);
            rarm->ry = pm_lerp(rightAmt, rarm->ry, PM_PI);
            larm->rz = pm_rot_lerp_rad(leftAmt, larm->rz, PM_PI);
            rarm->rz = pm_lerp(rightAmt, rarm->rz, PM_PI);
        }
    }
    po->p[PM_LLEG].rx = pm_lerp(swimAmount, po->p[PM_LLEG].rx,
        0.3f * pm_cos((double)(animationPos * 0.33333334f + PM_PI)));
    po->p[PM_RLEG].rx = pm_lerp(swimAmount, po->p[PM_RLEG].rx, 0.3f * pm_cos((double)(animationPos * 0.33333334f)));
}

/* AnimationUtils.animateZombieArms (zombie, husk, drowned, zombie villager, piglin: the arms of a mob) */
static void pm_zombie_arms(const PmState *st, PmPose *po)
{
    PmPart *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM];
    int raise = !st->isBabyMob || !st->hasMainItem;
    float drop = raise ? (float)-3.14159265358979323846 / (st->aggressive ? 1.5f : 2.25f) : 0.0f;
    float attackY = (raise ? 1.0f : -1.0f) * pm_sin((double)(st->swingAnimation * PM_PI));
    float attackX = pm_sin((double)((1.0f - (1.0f - st->swingAnimation) * (1.0f - st->swingAnimation)) * PM_PI));
    float xRot = drop + attackY * 1.2f - attackX * 0.4f;
    float yRot = 0.1f - attackY * 0.6f;

    rarm->rx = xRot; rarm->ry = raise ? -yRot : yRot; rarm->rz = 0.0f;
    larm->rx = xRot; larm->ry = raise ? yRot : -yRot; larm->rz = 0.0f;
}

/* SkeletonModel.setupAnim: an aggressive skeleton without a bow raises both arms */
static void pm_skeleton_arms(const PmState *st, PmPose *po)
{
    PmPart *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM];
    float swing2 = pm_sin((double)(st->swingAnimation * PM_PI));
    float swing = pm_sin((double)((1.0f - (1.0f - st->swingAnimation) * (1.0f - st->swingAnimation)) * PM_PI));

    rarm->rz = 0.0f; larm->rz = 0.0f;
    rarm->ry = -(0.1f - swing2 * 0.6f);
    larm->ry = 0.1f - swing2 * 0.6f;
    rarm->rx = (float)(-3.14159265358979323846 / 2);
    larm->rx = (float)(-3.14159265358979323846 / 2);
    rarm->rx -= swing2 * 1.2f - swing * 0.4f;
    larm->rx -= swing2 * 1.2f - swing * 0.4f;
    rarm->rz = rarm->rz + 1.0f * (pm_cos((double)(st->ageInTicks * 0.09f)) * 0.05f + 0.05f);
    rarm->rx = rarm->rx + 1.0f * (pm_sin((double)(st->ageInTicks * 0.067f)) * 0.05f);
    larm->rz = larm->rz + -1.0f * (pm_cos((double)(st->ageInTicks * 0.09f)) * 0.05f + 0.05f);
    larm->rx = larm->rx + -1.0f * (pm_sin((double)(st->ageInTicks * 0.067f)) * 0.05f);
}

/* HumanoidModel.setupAnim (after Model.setupAnim's resetPose). */
static void pm_setup_anim(const PmState *st, PmPose *po)
{
    PmPart *head = &po->p[PM_HEAD], *body = &po->p[PM_BODY];
    PmPart *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM], *rleg = &po->p[PM_RLEG], *lleg = &po->p[PM_LLEG];
    float swimAmount = st->swimAmount, pos = st->walkPos, spd = st->walkSpeed;
    int prioritizeArm;

    if (!st->keepPose) pm_pose_reset(po);
    head->rx = st->xRot * PM_DEG;
    head->ry = st->yRot * PM_DEG;
    if (st->isFallFlying) head->rx = (float)(-3.14159265358979323846 / 4);
    rarm->rx = pm_cos((double)(pos * 0.6662f + PM_PI)) * 2.0f * spd * 0.5f / st->speedValue;
    larm->rx = pm_cos((double)(pos * 0.6662f)) * 2.0f * spd * 0.5f / st->speedValue;
    rleg->rx = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd / st->speedValue;
    lleg->rx = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd / st->speedValue;
    rleg->ry = 0.005f;
    lleg->ry = -0.005f;
    rleg->rz = 0.005f;
    lleg->rz = -0.005f;
    if (st->isPassenger) {
        rarm->rx += (float)(-3.14159265358979323846 / 5);
        larm->rx += (float)(-3.14159265358979323846 / 5);
        rleg->rx = -1.4137167f;
        rleg->ry = (float)(3.14159265358979323846 / 10);
        rleg->rz = 0.07853982f;
        lleg->rx = -1.4137167f;
        lleg->ry = (float)(-3.14159265358979323846 / 10);
        lleg->rz = -0.07853982f;
    }
    if (st->isUsingItem) {
        prioritizeArm = st->useHand == 0 ? st->mainArm : 1 - st->mainArm;
    } else {
        int offArm = 1 - st->mainArm;
        int offPose = offArm == 0 ? st->rightPose : st->leftPose;

        prioritizeArm = pm_two_handed(offPose) ? st->mainArm : offArm;
    }
    if (prioritizeArm == 0) {
        pm_pose_arm(st, po, 1);
        if (!pm_affects_offhand(st->rightPose)) pm_pose_arm(st, po, 0);
    } else {
        pm_pose_arm(st, po, 0);
        if (!pm_affects_offhand(st->leftPose)) pm_pose_arm(st, po, 1);
    }
    pm_attack_animation(st, po);
    if (st->mobArms == 1) pm_zombie_arms(st, po);
    if (st->isCrouching) {
        body->rx = 0.5f;
        rarm->rx += 0.4f;
        larm->rx += 0.4f;
        rleg->z += 4.0f;
        lleg->z += 4.0f;
        head->y += 4.2f;
        body->y += 3.2f;
        larm->y += 3.2f;
        rarm->y += 3.2f;
    }
    if (st->rightPose != PM_ARM_SPYGLASS) {
        rarm->rz = rarm->rz + 1.0f * (pm_cos((double)(st->ageInTicks * 0.09f)) * 0.05f + 0.05f);
        rarm->rx = rarm->rx + 1.0f * (pm_sin((double)(st->ageInTicks * 0.067f)) * 0.05f);
    }
    if (st->leftPose != PM_ARM_SPYGLASS) {
        larm->rz = larm->rz + -1.0f * (pm_cos((double)(st->ageInTicks * 0.09f)) * 0.05f + 0.05f);
        larm->rx = larm->rx + -1.0f * (pm_sin((double)(st->ageInTicks * 0.067f)) * 0.05f);
    }
    if (swimAmount > 0.0f) pm_swim_animation(st, po, pos, swimAmount);
    if (st->mobArms == 2 && !st->holdingBow) pm_skeleton_arms(st, po);   /* SkeletonModel.setupAnim: isAggressive && !isHoldingBow */
}

/* ---- cuboid geometry (ModelPart.Cube / Polygon, CubeListBuilder.addBox) ---- */

typedef struct {
    float x, y, z, u, v;
} PmVert;

typedef struct {
    PmVert v[4];
    float n[3];
} PmPoly;

typedef struct {
    int part;            /* PM_HEAD..PM_LLEG: the part whose pose it follows */
    int overlay;         /* 0 base layer, else the skin-part bit (1 << n) that shows it */
    PmPoly poly[6];
} PmCube;

#define PM_NCUBES 12

/* ModelPart.Cube: the polygons DOWN, UP, WEST, NORTH, EAST, SOUTH. */
static void pm_build_cube(PmCube *c, int tx, int ty, float minX, float minY, float minZ, float w, float h,
    float d, float grow)
{
    float maxX = minX + w, maxY = minY + h, maxZ = minZ + d;
    float u0 = (float)tx, u1 = (float)tx + d, u2 = (float)tx + d + w, u22 = (float)tx + d + w + w;
    float u3 = (float)tx + d + w + d, u4 = (float)tx + d + w + d + w;
    float v0 = (float)ty, v1 = (float)ty + d, v2 = (float)ty + d + h;
    /* corner vertices t0..t3 (z = min), l0..l3 (z = max) with their texture corner */
    float cx[2], cy[2], cz[2];
    /* [corner][xyz] */
    float t[4][3], l[4][3];
    int i;
    /* polygon face definitions: corner index lists into the 8 corners */
    const float *fv[6][4];
    const float uv[6][4] = {   /* u0 v0 u1 v1 of each face */
        {u1, v0, u2, v1}, {u2, v1, u22, v0}, {u0, v1, u1, v2}, {u1, v1, u2, v2}, {u2, v1, u3, v2}, {u3, v1, u4, v2}};
    const float normals[6][3] = {{0, -1, 0}, {0, 1, 0}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}, {0, 0, 1}};

    minX -= grow; minY -= grow; minZ -= grow;
    maxX += grow; maxY += grow; maxZ += grow;
    cx[0] = minX; cx[1] = maxX; cy[0] = minY; cy[1] = maxY; cz[0] = minZ; cz[1] = maxZ;
    /* t0 (minX,minY,minZ) t1 (maxX,minY,minZ) t2 (maxX,maxY,minZ) t3 (minX,maxY,minZ), l likewise at maxZ */
    t[0][0] = minX; t[0][1] = minY; t[0][2] = minZ;
    t[1][0] = maxX; t[1][1] = minY; t[1][2] = minZ;
    t[2][0] = maxX; t[2][1] = maxY; t[2][2] = minZ;
    t[3][0] = minX; t[3][1] = maxY; t[3][2] = minZ;
    l[0][0] = minX; l[0][1] = minY; l[0][2] = maxZ;
    l[1][0] = maxX; l[1][1] = minY; l[1][2] = maxZ;
    l[2][0] = maxX; l[2][1] = maxY; l[2][2] = maxZ;
    l[3][0] = minX; l[3][1] = maxY; l[3][2] = maxZ;
    (void)cx; (void)cy; (void)cz;
    fv[0][0] = l[1]; fv[0][1] = l[0]; fv[0][2] = t[0]; fv[0][3] = t[1];   /* DOWN */
    fv[1][0] = t[2]; fv[1][1] = t[3]; fv[1][2] = l[3]; fv[1][3] = l[2];   /* UP */
    fv[2][0] = t[0]; fv[2][1] = l[0]; fv[2][2] = l[3]; fv[2][3] = t[3];   /* WEST */
    fv[3][0] = t[1]; fv[3][1] = t[0]; fv[3][2] = t[3]; fv[3][3] = t[2];   /* NORTH */
    fv[4][0] = l[1]; fv[4][1] = t[1]; fv[4][2] = t[2]; fv[4][3] = l[2];   /* EAST */
    fv[5][0] = l[0]; fv[5][1] = l[1]; fv[5][2] = l[2]; fv[5][3] = l[3];   /* SOUTH */
    for (i = 0; i < 6; i++) {
        PmPoly *p = &c->poly[i];
        float pu0 = uv[i][0], pv0 = uv[i][1], pu1 = uv[i][2], pv1 = uv[i][3];
        int k;

        for (k = 0; k < 4; k++) {
            p->v[k].x = fv[i][k][0]; p->v[k].y = fv[i][k][1]; p->v[k].z = fv[i][k][2];
        }
        p->v[0].u = pu1 / 64.0f; p->v[0].v = pv0 / 64.0f;
        p->v[1].u = pu0 / 64.0f; p->v[1].v = pv0 / 64.0f;
        p->v[2].u = pu0 / 64.0f; p->v[2].v = pv1 / 64.0f;
        p->v[3].u = pu1 / 64.0f; p->v[3].v = pv1 / 64.0f;
        p->n[0] = normals[i][0]; p->n[1] = normals[i][1]; p->n[2] = normals[i][2];
    }
}

/* PlayerModel.createMesh: base layer then overlay (skin part bit: hat 0x40, jacket 0x02,
 * left sleeve 0x04, right sleeve 0x08, left pants 0x10, right pants 0x20) per part. */
static void pm_build_model(PmCube cubes[PM_NCUBES], int slim)
{
    float aw = slim ? 3.0f : 4.0f;
    float rx = slim ? -2.0f : -3.0f;
    int i = 0;

    cubes[i].part = PM_HEAD; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 0, 0, -4, -8, -4, 8, 8, 8, 0.0f);
    cubes[i].part = PM_HEAD; cubes[i].overlay = 0x40; pm_build_cube(&cubes[i++], 32, 0, -4, -8, -4, 8, 8, 8, 0.5f);
    cubes[i].part = PM_BODY; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 16, 16, -4, 0, -2, 8, 12, 4, 0.0f);
    cubes[i].part = PM_BODY; cubes[i].overlay = 0x02; pm_build_cube(&cubes[i++], 16, 32, -4, 0, -2, 8, 12, 4, 0.25f);
    cubes[i].part = PM_RARM; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 40, 16, rx, -2, -2, aw, 12, 4, 0.0f);
    cubes[i].part = PM_RARM; cubes[i].overlay = 0x08; pm_build_cube(&cubes[i++], 40, 32, rx, -2, -2, aw, 12, 4, 0.25f);
    cubes[i].part = PM_LARM; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 32, 48, -1, -2, -2, aw, 12, 4, 0.0f);
    cubes[i].part = PM_LARM; cubes[i].overlay = 0x04; pm_build_cube(&cubes[i++], 48, 48, -1, -2, -2, aw, 12, 4, 0.25f);
    cubes[i].part = PM_RLEG; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 0, 16, -2, 0, -2, 4, 12, 4, 0.0f);
    cubes[i].part = PM_RLEG; cubes[i].overlay = 0x20; pm_build_cube(&cubes[i++], 0, 32, -2, 0, -2, 4, 12, 4, 0.25f);
    cubes[i].part = PM_LLEG; cubes[i].overlay = 0;    pm_build_cube(&cubes[i++], 16, 48, -2, 0, -2, 4, 12, 4, 0.0f);
    cubes[i].part = PM_LLEG; cubes[i].overlay = 0x10; pm_build_cube(&cubes[i++], 0, 48, -2, 0, -2, 4, 12, 4, 0.25f);
}

/* ---- animation state (LivingEntity: walk, swim amount, swing, head and body turn) ---- */

typedef struct {
    int init;
    double x, y, z, xo, yo, zo;
    float yRot, yRotO, xRot, xRotO;
    float yHeadRot, yHeadRotO, yBodyRot, yBodyRotO;
    float walkSpeedOld, walkSpeed, walkPosRaw;
    float swimAmount, swimAmountO;
    int swingActive, swingHand, swingType, swingDur, swingTicks;
    float swingOld, swingAnim;
    int headSteps;
    float headTarget;
    int tickCount;
    int hurtTime, deathTime;
    int fallFlyTicks;
    int passenger;
} PmAnim;

/* One tick's inputs from the entity state. */
typedef struct {
    double x, y, z;
    float yRot, xRot;
    int pose;            /* Pose ordinal after this tick (remote) */
    int swimPose;        /* the pose updateSwimAmount saw this tick */
    int local;           /* local player: the head follows yRot, no head lerp */
    int alive;
    int passenger;
    int fallFlying;
} PmTick;

static void pm_anim_spawn(PmAnim *a, double x, double y, double z, float yRot, float xRot, float yHead)
{
    memset(a, 0, sizeof(*a));
    a->init = 1;
    a->x = a->xo = x; a->y = a->yo = y; a->z = a->zo = z;
    a->yRot = a->yRotO = yRot;
    a->xRot = a->xRotO = xRot;
    a->yHeadRot = a->yHeadRotO = yHead;
    a->yBodyRot = a->yBodyRotO = yHead;
}

/* LivingEntity.SwingState.startIfAble */
static void pm_anim_swing(PmAnim *a, int hand, int type, int duration)
{
    if (a->swingActive && a->swingTicks <= a->swingDur / 2 && a->swingTicks > 0) return;
    if (!a->swingActive || a->swingHand != hand || a->swingType != type || a->swingDur != duration) {
        a->swingOld = 0.0f;
        a->swingAnim = 0.0f;
    }
    a->swingActive = 1;
    a->swingHand = hand;
    a->swingType = type;
    a->swingDur = duration;
    a->swingTicks = 0;
}

/* ClientboundRotateHeadPacket: Entity.lerpHeadTo(yRot, 3) */
static void pm_anim_head_to(PmAnim *a, float yaw)
{
    a->headTarget = yaw;
    a->headSteps = 3;
}

/* LivingEntity.tick for a player (remote: RemotePlayer.aiStep + calculateEntityAnimation(false);
 * local: Player.aiStep sets yHeadRot = yRot). */
static void pm_anim_tick(PmAnim *a, const PmTick *in)
{
    float yBodyRotT, yBodyRotD, headDiff;
    double xd, zd;
    float sideDist;

    /* LivingEntity.baseTick: swingState.tick(), then Entity.baseTick's setOldPosAndRot */
    a->swingOld = a->swingAnim;
    if (a->swingActive) {
        if (a->swingDur > 0) {
            float r = (float)a->swingTicks / (float)a->swingDur;

            a->swingAnim = r < 1.0f ? r : 1.0f;
        }
        if (a->swingTicks++ > a->swingDur) {
            a->swingActive = 0;
            a->swingAnim = 0.0f;
        }
    } else {
        a->swingAnim = 0.0f;
    }
    a->xo = a->x; a->yo = a->y; a->zo = a->z;
    a->yRotO = a->yRot;
    a->xRotO = a->xRot;
    a->yHeadRotO = a->yHeadRot;      /* the tail of LivingEntity.baseTick */
    a->yBodyRotO = a->yBodyRot;
    a->tickCount++;
    if (a->hurtTime > 0) a->hurtTime--;
    /* updateSwimAmount */
    a->swimAmountO = a->swimAmount;
    if (in->swimPose == MC_POSE_SWIMMING) {
        a->swimAmount = a->swimAmount + 0.09f < 1.0f ? a->swimAmount + 0.09f : 1.0f;
    } else {
        a->swimAmount = a->swimAmount - 0.09f > 0.0f ? a->swimAmount - 0.09f : 0.0f;
    }
    /* aiStep */
    a->x = in->x; a->y = in->y; a->z = in->z;
    a->yRot = in->yRot;
    a->xRot = in->xRot;
    if (in->local) {
        a->yHeadRot = a->yRot;
    } else if (a->headSteps > 0) {
        a->yHeadRot = (float)pm_rot_lerp_d(1.0 / (double)a->headSteps, (double)a->yHeadRot, (double)a->headTarget);
        a->headSteps--;
    }
    /* the body turn at the end of LivingEntity.tick */
    xd = a->x - a->xo;
    zd = a->z - a->zo;
    sideDist = (float)(xd * xd + zd * zd);
    yBodyRotT = a->yBodyRot;
    if (sideDist > 0.0025000002f) {
        float walkDirection = (float)atan2(zd, xd) * (180.0f / PM_PI) - 90.0f;
        float diff = fabsf(pm_wrap_degrees(a->yRot) - walkDirection);

        if (95.0f < diff && diff < 265.0f) yBodyRotT = walkDirection - 180.0f;
        else yBodyRotT = walkDirection;
    }
    if (a->swingAnim > 0.0f) yBodyRotT = a->yRot;
    yBodyRotD = pm_wrap_degrees(yBodyRotT - a->yBodyRot);
    a->yBodyRot += yBodyRotD * 0.3f;
    headDiff = pm_wrap_degrees(a->yRot - a->yBodyRot);
    if (fabsf(headDiff) > 50.0f) a->yBodyRot = a->yBodyRot + (headDiff - (float)pm_sign(headDiff) * 50.0f);
    while (a->yRot - a->yRotO < -180.0f) a->yRotO -= 360.0f;
    while (a->yRot - a->yRotO >= 180.0f) a->yRotO += 360.0f;
    while (a->yBodyRot - a->yBodyRotO < -180.0f) a->yBodyRotO -= 360.0f;
    while (a->yBodyRot - a->yBodyRotO >= 180.0f) a->yBodyRotO += 360.0f;
    while (a->xRot - a->xRotO < -180.0f) a->xRotO -= 360.0f;
    while (a->xRot - a->xRotO >= 180.0f) a->xRotO += 360.0f;
    while (a->yHeadRot - a->yHeadRotO < -180.0f) a->yHeadRotO -= 360.0f;
    while (a->yHeadRot - a->yHeadRotO >= 180.0f) a->yHeadRotO += 360.0f;
    a->passenger = in->passenger;
    /* calculateEntityAnimation(false) */
    if (!in->passenger && in->alive) {
        float distance = (float)sqrt((a->x - a->xo) * (a->x - a->xo) + 0.0 * 0.0 + (a->z - a->zo) * (a->z - a->zo));
        float target = distance * 4.0f;

        if (target > 1.0f) target = 1.0f;
        a->walkSpeedOld = a->walkSpeed;
        a->walkSpeed = a->walkSpeed + (target - a->walkSpeed) * 0.4f;
        a->walkPosRaw = a->walkPosRaw + a->walkSpeed;
    } else {
        a->walkSpeedOld = a->walkSpeed = a->walkPosRaw = 0.0f;
    }
    if (in->fallFlying) a->fallFlyTicks++; else a->fallFlyTicks = 0;
    if (in->alive) a->deathTime = 0; else if (a->deathTime < 20) a->deathTime++;
}

/* LivingEntityRenderer.extractRenderState + HumanoidMobRenderer.extractHumanoidRenderState for a player. */
typedef struct {
    float bodyRot;
    PmState st;
} PmRender;

static float pm_swing_animation(const PmAnim *a, float partial)
{
    return a->swingAnim >= a->swingOld ? pm_lerp(partial, a->swingOld, a->swingAnim)
                                       : pm_lerp(partial, a->swingOld, a->swingAnim + 1.0f);
}

static void pm_extract(const PmAnim *a, float partial, int pose, int crouching, int fallFlying, int mainArm,
    int rightPose, int leftPose, PmRender *r)
{
    float headRot = pm_rot_lerp(partial, a->yHeadRotO, a->yHeadRot);
    PmState *st = &r->st;

    memset(r, 0, sizeof(*r));
    r->bodyRot = pm_rot_lerp(partial, a->yBodyRotO, a->yBodyRot);
    st->yRot = pm_wrap_degrees(headRot - r->bodyRot);
    st->xRot = pm_lerp(partial, a->xRotO, a->xRot);
    if (!a->passenger) {
        st->walkPos = (a->walkPosRaw - a->walkSpeed * (1.0f - partial)) * 1.0f;
        {
            float s = pm_lerp(partial, a->walkSpeedOld, a->walkSpeed);

            st->walkSpeed = s < 1.0f ? s : 1.0f;
        }
    }
    st->speedValue = 1.0f;
    st->swimAmount = pm_lerp(partial, a->swimAmountO, a->swimAmount);
    st->isCrouching = crouching;
    st->isFallFlying = fallFlying;
    st->isPassenger = a->passenger;
    st->mainArm = mainArm;
    st->rightPose = rightPose;
    st->leftPose = leftPose;
    st->maxCharge = 25.0f;
    st->ageInTicks = (float)a->tickCount + partial;
    st->ageScale = 1.0f;
    st->swingHand = a->swingActive ? a->swingHand : -1;
    st->swingType = a->swingType;
    st->swingAnimation = pm_swing_animation(a, partial);
    (void)pose;
}

/* ---- the F5 camera (Camera.alignWithEntity, detached branch, and getMaxZoom) ---- */

/* JOML Math.cosFromSin (not the FASTMATH variant) */
static float pm_cos_from_sin(float sinv, float angle)
{
    double cosv = sqrt(1.0 - (double)sinv * (double)sinv);
    double a = (double)angle + 1.57079632679489661923;
    double b = a - (double)(int)(a / 6.28318530717958647692) * 6.28318530717958647692;

    if (b < 0.0) b = 6.28318530717958647692 + b;
    if (b >= 3.14159265358979323846) return (float)-cosv;
    return (float)cosv;
}

/* Quaternionf.rotationYXZ */
static void pm_quat_yxz(float angleY, float angleX, float angleZ, float q[4])
{
    float sx = (float)sin((double)(angleX * 0.5f)), cx = pm_cos_from_sin(sx, angleX * 0.5f);
    float sy = (float)sin((double)(angleY * 0.5f)), cy = pm_cos_from_sin(sy, angleY * 0.5f);
    float sz = (float)sin((double)(angleZ * 0.5f)), cz = pm_cos_from_sin(sz, angleZ * 0.5f);
    float x = cy * sx, y = sy * cx, z = sy * sx, w = cy * cx;

    q[0] = x * cz + y * sz;
    q[1] = y * cz - x * sz;
    q[2] = w * sz - z * cz;
    q[3] = w * cz + z * sz;
}

/* Quaternionf.transform(Vector3f, Vector3f) */
static void pm_quat_rotate(const float q[4], const float in[3], float out[3])
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float xx = x * x, yy = y * y, zz = z * z, ww = w * w, xy = x * y, xz = x * z, yz = y * z, xw = x * w, zw = z * w,
        yw = y * w, k = 1.0f / (xx + yy + zz + ww);
    float ox = in[0], oy = in[1], oz = in[2];

    out[0] = fmaf((xx - yy - zz + ww) * k, ox, fmaf(2.0f * (xy - zw) * k, oy, (2.0f * (xz + yw) * k) * oz));
    out[1] = fmaf(2.0f * (xy + zw) * k, ox, fmaf((yy - xx - zz + ww) * k, oy, (2.0f * (yz - xw) * k) * oz));
    out[2] = fmaf(2.0f * (xz - yw) * k, ox, fmaf(2.0f * (yz + xw) * k, oy, ((zz - xx - yy + ww) * k) * oz));
}

/* The camera for CameraType THIRD_PERSON_BACK (mirrored 0) or THIRD_PERSON_FRONT (mirrored 1):
 * eye is Camera.position before the detached move. Writes the camera position, the view
 * yaw and pitch (flipped when mirrored), the forwards vector and the distance after the
 * eight 0.1 corner clips of getMaxZoom (Block.VISUAL, Fluid.NONE). lp may be NULL (no clip). */
static void pm_camera_third(McLocalPlayer *lp, const double eye[3], float yRot, float xRot, int mirrored,
    float cameraDist, double out[3], float *outYaw, float *outPitch, float fwd[3], float *outDist)
{
    float ay, ax, zoom = cameraDist;
    float q[4], v[3];
    int i;
    double pos[3] = {eye[0], eye[1], eye[2]};

    if (mirrored) {
        yRot = yRot + 180.0f;
        xRot = -xRot;
    }
    /* Camera.setRotation: rotation.rotationYXZ(PI - yRot, -xRot, 0); forwards = (0, 0, -1) rotated */
    ay = PM_PI - yRot * PM_DEG;
    ax = -xRot * PM_DEG;
    pm_quat_yxz(ay, ax, 0.0f, q);
    v[0] = 0.0f; v[1] = 0.0f; v[2] = -1.0f;
    pm_quat_rotate(q, v, fwd);
    if (lp != NULL) {
        for (i = 0; i < 8; i++) {
            float offsetX = (float)((i & 1) * 2 - 1);
            float offsetY = (float)((i >> 1 & 1) * 2 - 1);
            float offsetZ = (float)((i >> 2 & 1) * 2 - 1);
            double from[3], to[3];
            McBlockTarget hit;
            McError err;

            from[0] = pos[0] + (double)(offsetX * 0.1f);
            from[1] = pos[1] + (double)(offsetY * 0.1f);
            from[2] = pos[2] + (double)(offsetZ * 0.1f);
            to[0] = from[0] + (double)fwd[0] * (double)(-zoom);
            to[1] = from[1] + (double)fwd[1] * (double)(-zoom);
            to[2] = from[2] + (double)fwd[2] * (double)(-zoom);
            mc_error_clear(&err);
            if (mc_local_player_clip_visual(lp, from, to, &hit, &err) && hit.hit) {
                double dx = hit.hit_x - pos[0], dy = hit.hit_y - pos[1], dz = hit.hit_z - pos[2];
                float distSq = (float)(dx * dx + dy * dy + dz * dz);

                if (distSq < zoom * zoom) zoom = pm_sqrtf(distSq);
            }
        }
    }
    v[0] = 0.0f; v[1] = 0.0f; v[2] = zoom;
    pm_quat_rotate(q, v, v);
    out[0] = pos[0] + (double)v[0];
    out[1] = pos[1] + (double)v[1];
    out[2] = pos[2] + (double)v[2];
    *outYaw = yRot;
    *outPitch = xRot;
    *outDist = zoom;
}

/* Entity.getEyeHeight(pose) of a player */
static float pm_eye_for_pose(int pose)
{
    switch (pose) {
    case MC_POSE_CROUCHING: return 1.27f;
    case MC_POSE_SWIMMING: case MC_POSE_FALL_FLYING: case MC_POSE_SPIN_ATTACK: return 0.4f;
    case MC_POSE_SLEEPING: return 0.2f;
    default: return 1.62f;
    }
}

/* ---- the players the world tracks ---- */

typedef struct {
    int used;
    int32_t id;
    uint8_t uuid[16];
    int skin;                /* DefaultPlayerSkin index 0..17 (0..8 slim, 9..17 wide) */
    PmAnim a;
    int pose;
    int flags;               /* Entity shared flags (metadata index 0) */
    int living;              /* LivingEntity flags (index 8) */
    int mainArm;             /* 0 right, 1 left */
    int parts;               /* PlayerModelPart mask (index 16) */
    int32_t vehicle;
    int32_t item[2];         /* main hand, off hand item ids (0 empty) */
    int32_t equip[8];        /* McEquipmentSlot item ids (the hands are item[]) */
    int hasSprite;
    float su0, sv0, su1, sv1;
    int swingSeen;
    int lastPose;
    int named;
    char name[40];
} PmEnt;

typedef struct {
    PmEnt ent[PM_MAX_PLAYERS];
    int n;
    PmEnt local;
    int hasLocal;
    int32_t localId;
    int perspective;          /* CameraType ordinal: 0 first person, 1 third back, 2 third front */
    float eyeHeight, eyeHeightOld;
    int eyeInit;
    PmCube cubes[2][PM_NCUBES];
    int built;
} PmCtx;

static const char *const PM_SKIN_NAMES[9] = {"alex", "ari", "efe", "kai", "makena", "noor", "steve", "sunny", "zuri"};

/* DefaultPlayerSkin.get(UUID): floorMod(uuid.hashCode(), 18) */
static int pm_default_skin(const uint8_t uuid[16])
{
    uint64_t msb = 0, lsb = 0, hilo;
    int32_t h;
    int i;

    for (i = 0; i < 8; i++) msb = (msb << 8) | uuid[i];
    for (i = 8; i < 16; i++) lsb = (lsb << 8) | uuid[i];
    hilo = msb ^ lsb;
    h = (int32_t)((uint32_t)(hilo >> 32) ^ (uint32_t)hilo);
    return ((h % 18) + 18) % 18;
}

static int pm_skin_slim(int skin) { return skin < 9; }

static void pm_skin_path(int skin, char *out, size_t n)
{
    snprintf(out, n, "entity/player/%s/%s", skin < 9 ? "slim" : "wide", PM_SKIN_NAMES[skin % 9]);
}

static void pm_init(PmCtx *pm)
{
    memset(pm, 0, sizeof(*pm));
    pm->localId = -1;
    pm_build_model(pm->cubes[0], 0);
    pm_build_model(pm->cubes[1], 1);
    pm->built = 1;
}

/* The skin texture lives in the block atlas: get its UV rectangle (main thread; the mesher
 * lock keeps the worker threads away from the atlas while a sprite is added). */
static void pm_ensure_skin(HMesher *m, PmEnt *e)
{
    char path[96];
    Sprite *sp;

    if (e->hasSprite || m == NULL) return;
    pm_skin_path(e->skin, path, sizeof(path));
    pthread_mutex_lock(&m->lock);
    sp = get_sprite(m, path);
    if (sp != NULL) {
        e->su0 = sp->u0; e->sv0 = sp->v0; e->su1 = sp->u1; e->sv1 = sp->v1;
        e->hasSprite = 1;
    }
    pthread_mutex_unlock(&m->lock);
}

static PmEnt *pm_find(PmCtx *pm, int32_t id)
{
    int i;

    if (pm->hasLocal && pm->localId == id) return &pm->local;
    for (i = 0; i < pm->n; i++) if (pm->ent[i].used && pm->ent[i].id == id) return &pm->ent[i];
    return NULL;
}

static void pm_remove(PmCtx *pm, int32_t id)
{
    int i;

    for (i = 0; i < pm->n; i++) {
        if (pm->ent[i].used && pm->ent[i].id == id) {
            pm->ent[i] = pm->ent[--pm->n];
            return;
        }
    }
}

static float pm_angle(uint8_t raw) { return (float)(int8_t)raw * 360.0f / 256.0f; }

static int pm_read_varint(const uint8_t **p, const uint8_t *end, int32_t *out)
{
    uint32_t v = 0;
    int shift = 0;

    for (;;) {
        uint8_t b;

        if (*p >= end || shift > 28) return 0;
        b = *(*p)++;
        v |= (uint32_t)(b & 0x7FU) << shift;
        if ((b & 0x80U) == 0U) break;
        shift += 7;
    }
    *out = (int32_t)v;
    return 1;
}

static void pm_set_item(PmEnt *e, int slot, int32_t id) { if (slot >= 0 && slot < 2) e->item[slot] = id; }

/* The play packets that carry player appearance: add_entity (uuid, head yaw), remove_entities,
 * rotate_head, set_entity_data (flags, pose, main hand, skin parts), swing_animation,
 * damage_event, set_passengers, set_equipment, login (the local id), respawn. */
static void pm_on_packet(PmCtx *pm, int32_t id, const unsigned char *payload, size_t size)
{
    const uint8_t *p = payload, *end = payload + size;
    int32_t eid = 0;
    PmEnt *e;

    switch (id) {
    case 50:   /* login: the player id is the first int */
        if (size >= 4U) {
            pm->localId = (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]);
            pm->hasLocal = 1;
            memset(&pm->local, 0, sizeof(pm->local));
            pm->local.id = pm->localId;
            pm->local.vehicle = -1;
            pm->local.used = 1;
            pm->local.mainArm = 0;
            pm->local.parts = 0x7F;
        }
        break;
    case 1: {  /* add_entity: id, uuid, type, x y z, lp velocity, xRot yRot headYRot, data */
        int32_t type = 0;
        const uint8_t *q;
        PmEnt *slot;

        if (!pm_read_varint(&p, end, &eid) || (size_t)(end - p) < 16U) break;
        q = p;
        p += 16;
        if (!pm_read_varint(&p, end, &type) || type != PM_PLAYER_TYPE) break;
        if ((size_t)(end - p) < 24U + 1U) break;
        p += 24;
        if (p[0] == 0) { p += 1; }
        else {
            uint8_t first;

            if ((size_t)(end - p) < 6U) break;
            first = p[0];
            p += 6;
            if (first & 4U) { int32_t skip; if (!pm_read_varint(&p, end, &skip)) break; }
        }
        if ((size_t)(end - p) < 3U) break;
        pm_remove(pm, eid);
        if (pm->n >= PM_MAX_PLAYERS) break;
        slot = &pm->ent[pm->n++];
        memset(slot, 0, sizeof(*slot));
        slot->used = 1;
        slot->id = eid;
        memcpy(slot->uuid, q, 16);
        slot->skin = pm_default_skin(slot->uuid);
        slot->vehicle = -1;
        slot->mainArm = 0;
        slot->parts = 0;
        slot->lastPose = 0;
        slot->a.init = 0;
        slot->a.yHeadRot = pm_angle(p[2]);
        slot->a.yRot = pm_angle(p[1]);
        break;
    }
    case 78: { /* remove_entities */
        int32_t n = 0, k;

        if (!pm_read_varint(&p, end, &n)) break;
        for (k = 0; k < n; k++) {
            if (!pm_read_varint(&p, end, &eid)) break;
            pm_remove(pm, eid);
        }
        break;
    }
    case 85:   /* rotate_head: id, angle */
        if (pm_read_varint(&p, end, &eid) && p < end && (e = pm_find(pm, eid)) != NULL) {
            if (e->a.init) pm_anim_head_to(&e->a, pm_angle(*p));
            else e->a.yHeadRot = pm_angle(*p);
        }
        break;
    case 123: { /* swing_animation: id, hand, type, duration */
        int32_t hand = 0, type = 0, dur = 0;

        if (pm_read_varint(&p, end, &eid) && pm_read_varint(&p, end, &hand) && pm_read_varint(&p, end, &type) &&
                pm_read_varint(&p, end, &dur) && (e = pm_find(pm, eid)) != NULL && e != &pm->local && e->a.init) {
            pm_anim_swing(&e->a, hand == 0 ? 0 : 1, type, dur);
        }
        break;
    }
    case 25:   /* damage_event: LivingEntity.handleDamageEvent */
        if (pm_read_varint(&p, end, &eid) && (e = pm_find(pm, eid)) != NULL) {
            e->a.walkSpeed = 1.5f;
            e->a.hurtTime = 10;
        }
        break;
    case 109: { /* set_passengers: vehicle, count, passengers */
        int32_t vehicle = 0, n = 0, k, pid;
        int i;

        if (!pm_read_varint(&p, end, &vehicle) || !pm_read_varint(&p, end, &n)) break;
        for (i = 0; i < pm->n; i++) if (pm->ent[i].vehicle == vehicle) pm->ent[i].vehicle = -1;
        if (pm->hasLocal && pm->local.vehicle == vehicle) pm->local.vehicle = -1;
        for (k = 0; k < n; k++) {
            if (!pm_read_varint(&p, end, &pid)) break;
            if ((e = pm_find(pm, pid)) != NULL) e->vehicle = vehicle;
        }
        break;
    }
    case 104: { /* set_equipment */
        McReader reader;
        McEntityEquipment eq;
        size_t k;

        memset(&eq, 0, sizeof(eq));
        mc_reader_init(&reader, payload, size);
        if (!mc_reader_entity_equipment(&reader, 777, &eq) || (e = pm_find(pm, eq.entity_id)) == NULL) break;
        for (k = 0; k < eq.entry_count; k++) {
            if (eq.entries[k].slot == MC_EQUIPMENT_MAIN_HAND) pm_set_item(e, 0, eq.entries[k].count > 0 ? eq.entries[k].item_id : 0);
            if (eq.entries[k].slot == MC_EQUIPMENT_OFF_HAND) pm_set_item(e, 1, eq.entries[k].count > 0 ? eq.entries[k].item_id : 0);
        }
        break;
    }
    case 101: { /* set_entity_data */
        McEntityMetadataPacket packet;
        McEntityMetadataIterator it;
        McEntityMetadataEntry entry;
        McPacketFamily family = MC_FAMILY_ENTITY_METADATA;
        McError err;

        memset(&packet, 0, sizeof(packet));
        mc_error_clear(&err);
        if (mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id, payload, size, MC_DECODE_VANILLA_COMPAT,
                &packet, sizeof(packet), &family, &err) != 0) {
            break;
        }
        if ((e = pm_find(pm, packet.entity_id)) == NULL) break;
        if (!mc_entity_metadata_iterator(&packet, 777, &it)) break;
        while (mc_entity_metadata_iterator_next(&it, &entry)) {
            const uint8_t *v = entry.value.data;
            const uint8_t *vend = v + entry.value.size;
            int32_t num = 0;

            if (entry.index == 0 && v < vend) e->flags = v[0];
            else if (entry.index == 6 && pm_read_varint(&v, vend, &num)) e->pose = num;
            else if (entry.index == 8 && v < vend) e->living = v[0];
            else if (entry.index == 15 && pm_read_varint(&v, vend, &num)) e->mainArm = num == 0 ? 1 : 0;
            else if (entry.index == 16 && v < vend) e->parts = v[0];
        }
        break;
    }
    default:
        break;
    }
}

/* One game tick (20 Hz): feed every tracked player's animation from the entity state and the
 * local one from the physics state. */
static void pm_tick(PmCtx *pm, HMesher *mesher, const McWorld *world, McLocalPlayer *lp,
    const McPlayerState *cur, int havePosition, const char *localName, const int32_t localEquip[8])
{
    int i;

    if (!pm->built) pm_init(pm);
    for (i = 0; i < pm->n; i++) {
        PmEnt *e = &pm->ent[i];
        McEntityState es;
        PmTick t;

        if (!e->used || !mc_world_entity_state(world, e->id, &es)) continue;
        if (!e->a.init) {
            float head = e->a.yHeadRot;

            pm_anim_spawn(&e->a, es.x, es.y, es.z, es.y_rot, es.x_rot, head);
            e->a.yRot = es.y_rot;
            e->lastPose = es.pose;
        }
        pm_ensure_skin(mesher, e);
        memset(&t, 0, sizeof(t));
        t.x = es.x; t.y = es.y; t.z = es.z;
        t.yRot = es.y_rot;
        t.xRot = es.x_rot;
        t.pose = es.pose;
        t.swimPose = es.pose;
        t.alive = es.alive && es.health > 0.0f;
        t.passenger = e->vehicle >= 0;
        t.fallFlying = (e->flags & 0x80) != 0;
        e->pose = es.pose;
        memcpy(e->equip, es.equipment_item, sizeof(e->equip));
        e->item[0] = es.equipment_item[0]; e->item[1] = es.equipment_item[1];
        pm_anim_tick(&e->a, &t);
    }
    if (pm->hasLocal && havePosition) {
        PmEnt *e = &pm->local;
        PmTick t;
        McPlayerState c = *cur;
        int32_t swings = lp != NULL ? mc_local_player_swing_count(lp) : 0;

        if (!e->a.init) {
            McUuid uuid;

            pm_anim_spawn(&e->a, c.x, c.y, c.z, c.yaw, c.pitch, c.yaw);
            if (localName != NULL && mc_offline_uuid(localName, &uuid)) memcpy(e->uuid, uuid.bytes, 16);
            e->skin = pm_default_skin(e->uuid);
            e->swingSeen = swings;
            e->lastPose = c.pose;
        }
        pm_ensure_skin(mesher, e);
        memcpy(e->equip, localEquip, sizeof(e->equip));
        e->item[0] = localEquip[0]; e->item[1] = localEquip[1];
        if (swings != e->swingSeen) {
            e->swingSeen = swings;
            pm_anim_swing(&e->a, 0, 1, 6);     /* SwingAnimation.DEFAULT: whack, 6 ticks */
        }
        memset(&t, 0, sizeof(t));
        t.x = c.x; t.y = c.y; t.z = c.z;
        t.yRot = c.yaw;
        t.xRot = c.pitch;
        t.pose = c.pose;
        t.swimPose = e->lastPose;      /* Player.updatePlayerPose runs after LivingEntity.tick */
        t.local = 1;
        t.alive = 1;
        t.passenger = e->vehicle >= 0;
        t.fallFlying = (c.flags & MC_PLAYER_FLAG_FALL_FLYING) != 0U;
        e->pose = c.pose;
        e->lastPose = c.pose;
        pm_anim_tick(&e->a, &t);
        /* Camera.tick: eyeHeight eases to the pose's eye height by half each tick */
        {
            float target = pm_eye_for_pose(c.pose);

            if (!pm->eyeInit) { pm->eyeHeight = pm->eyeHeightOld = target; pm->eyeInit = 1; }
            pm->eyeHeightOld = pm->eyeHeight;
            pm->eyeHeight = pm->eyeHeight + (target - pm->eyeHeight) * 0.5f;
        }
    }
}

/* Camera.position's eye part: lerp(partial, eyeHeightOld, eyeHeight) */
static float pm_camera_eye(const PmCtx *pm, float partial, float fallback)
{
    if (!pm->eyeInit) return fallback;
    return pm_lerp(partial, pm->eyeHeightOld, pm->eyeHeight);
}

/* ---- emitting the model into a vertex buffer ---- */

/* The vertex transform of one frame of one player: part pose, then LivingEntityRenderer's stack:
 * translate(pos), YP(180 - bodyRot), [AvatarRenderer swim or death rotation], scale(-1,-1,1),
 * scale(0.9375), translate(0,-1.501,0). */
typedef struct {
    double pos[3];
    float bodyRot;
    float swimAngle;       /* XP degrees, 0 when not swimming */
    int swimming;          /* visually swimming: translate(0,-1,0.3) */
    float deathRoll;       /* ZP degrees */
    float scale;
} PmFrame;

static void pm_part_xform(const PmPart *pp, const float in[3], float out[3])
{
    /* rotationZYX: Rz * Ry * Rx applied to the vector */
    float x = in[0], y = in[1], z = in[2], t;
    float sx = (float)sin((double)pp->rx), cx = (float)cos((double)pp->rx);
    float sy = (float)sin((double)pp->ry), cy = (float)cos((double)pp->ry);
    float sz = (float)sin((double)pp->rz), cz = (float)cos((double)pp->rz);

    t = y * cx - z * sx; z = y * sx + z * cx; y = t;
    t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
    t = x * cz - y * sz; y = x * sz + y * cz; x = t;
    out[0] = x; out[1] = y; out[2] = z;
}

static void pm_frame_point(const PmFrame *f, const float p[3], double out[3], int normal)
{
    double x = (double)p[0], y = (double)p[1], z = (double)p[2], t, c, s;

    if (!normal) {
        y -= 1.501;
        x *= (double)f->scale; y *= (double)f->scale; z *= (double)f->scale;
    }
    x = -x; y = -y;
    if (!normal && f->swimming) { y -= 1.0; z += 0.3; }
    if (f->swimAngle != 0.0f) {
        c = cos((double)f->swimAngle * 3.14159265358979323846 / 180.0);
        s = sin((double)f->swimAngle * 3.14159265358979323846 / 180.0);
        t = y * c - z * s; z = y * s + z * c; y = t;
    }
    if (f->deathRoll != 0.0f) {
        c = cos((double)f->deathRoll * 3.14159265358979323846 / 180.0);
        s = sin((double)f->deathRoll * 3.14159265358979323846 / 180.0);
        t = x * c - y * s; y = x * s + y * c; x = t;
    }
    c = cos((double)(180.0f - f->bodyRot) * 3.14159265358979323846 / 180.0);
    s = sin((double)(180.0f - f->bodyRot) * 3.14159265358979323846 / 180.0);
    t = x * c + z * s; z = -x * s + z * c; x = t;
    if (normal) { out[0] = x; out[1] = y; out[2] = z; }
    else { out[0] = f->pos[0] + x; out[1] = f->pos[1] + y; out[2] = f->pos[2] + z; }
}

static int pm_flat;        /* the inventory preview lights the model itself: the shade functions return 1 */
static int pm_lock_held;   /* the caller already holds the mesher lock (the HUD build) */

static float pm_normal_shade(const double n[3])
{
    if (pm_flat) return 1.0f;
    double ax = fabs(n[0]), ay = fabs(n[1]), az = fabs(n[2]);

    if (ay >= ax && ay >= az) return n[1] > 0.0 ? 1.0f : 0.5f;
    if (az >= ax) return 0.8f;
    return 0.6f;
}

static void pm_emit_model(HVertexBuf *buf, const PmCube cubes[PM_NCUBES], const PmPose *po, const PmFrame *fr,
    const PmEnt *e, int skipHead, int sky, int blk)
{
    int c, i, k;

    for (c = 0; c < PM_NCUBES; c++) {
        const PmCube *cube = &cubes[c];
        const PmPart *pp = &po->p[cube->part];

        if (skipHead && cube->part == PM_HEAD) continue;
        if (cube->overlay != 0 && (e->parts & cube->overlay) == 0) continue;
        for (i = 0; i < 6; i++) {
            const PmPoly *poly = &cube->poly[i];
            HVertex vt[4];
            double nrm[3];
            float shade, nl[3];

            pm_part_xform(pp, poly->n, nl);
            pm_frame_point(fr, nl, nrm, 1);
            shade = pm_normal_shade(nrm);
            for (k = 0; k < 4; k++) {
                float lp[3], pt[3];
                double w[3];
                float u = e->su0 + poly->v[k].u * (e->su1 - e->su0);
                float v = e->sv0 + poly->v[k].v * (e->sv1 - e->sv0);

                lp[0] = poly->v[k].x / 16.0f; lp[1] = poly->v[k].y / 16.0f; lp[2] = poly->v[k].z / 16.0f;
                pm_part_xform(pp, lp, pt);
                pt[0] += pp->x / 16.0f; pt[1] += pp->y / 16.0f; pt[2] += pp->z / 16.0f;
                pm_frame_point(fr, pt, w, 0);
                hv_set(buf, &vt[k], w[0], w[1], w[2], u, v, 255.0f * shade, 255.0f * shade, 255.0f * shade, 255,
                    (float)(sky * 17), (float)(blk * 17));
            }
            vbuf_push(buf, vt);
        }
    }
}

static const HItemMesh *em_item_mesh(HMesher *mesher, int item, int ctx);
static void em_emit_player_armor(HVertexBuf *buf, HMesher *mesher, const PmEnt *e, const PmPose *pose, const PmFrame *fr, int sky, int blk);

/* PlayerItemInHandLayer / ItemInHandLayer.submitArmWithItem for a player: the item of one arm (the arm pivot of a
 * slim model moves half a unit, PlayerModel.translateToHand), THIRD_PERSON display transform, lit by the face normal */
static void pm_emit_held(HVertexBuf *itm, const HItemMesh *mesh, const PmPart *arm, const PmFrame *fr, int left, int slim,
    int sky, int blk)
{
    int pi, qi, k, c;
    float pivot[3];

    pivot[0] = (arm->x + (slim ? (left ? -0.5f : 0.5f) : 0.0f)) / 16.0f; pivot[1] = arm->y / 16.0f; pivot[2] = arm->z / 16.0f;
    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];
        HDisp d = part->disp[left && part->disp[HD_TP_LEFT].present ? HD_TP_LEFT : HD_TP_RIGHT];

        if (left) { d.tr[0] = -d.tr[0]; d.rot[1] = -d.rot[1]; d.rot[2] = -d.rot[2]; }
        for (qi = 0; qi < part->nq; qi++) {
            const Quad *q = &part->q[qi];
            double w[4][3], e1[3], e2[3], n[3], len;
            float shade;
            uint32_t tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
            HVertex vt[4];

            for (k = 0; k < 4; k++) {
                float v[3], t;

                hud_display_point(&d, q->p[k], v);
                v[0] += (left ? -1.0f : 1.0f) / 16.0f; v[1] += 2.0f / 16.0f; v[2] += -10.0f / 16.0f;
                v[0] = -v[0]; v[2] = -v[2];            /* rotY(180) */
                t = v[1]; v[1] = v[2]; v[2] = -t;      /* rotX(-90) */
                pm_part_xform(arm, v, v);
                for (c = 0; c < 3; c++) v[c] += pivot[c];
                pm_frame_point(fr, v, w[k], 0);
            }
            for (c = 0; c < 3; c++) { e1[c] = w[1][c] - w[0][c]; e2[c] = w[2][c] - w[1][c]; }
            n[0] = e1[1] * e2[2] - e1[2] * e2[1];
            n[1] = e1[2] * e2[0] - e1[0] * e2[2];
            n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (len < 1e-12) continue;
            for (c = 0; c < 3; c++) n[c] /= len;
            shade = pm_normal_shade(n);
            for (k = 0; k < 4; k++) {
                hv_set(itm, &vt[k], w[k][0], w[k][1], w[k][2], q->uv[k][0], q->uv[k][1], (float)((tint >> 16) & 255U) * shade,
                    (float)((tint >> 8) & 255U) * shade, (float)(tint & 255U) * shade, 255, (float)(sky * 17), (float)(blk * 17));
            }
            vbuf_push(itm, vt);
        }
    }
}

/* One player for this frame. live yaw/pitch (degrees) replace the ticked head rotation of the local
 * player so that the mouse turns the head without waiting for the next tick. */
static void pm_emit_player(HVertexBuf *buf, HVertexBuf *itm, HMesher *mesher, PmCtx *pm, PmEnt *e, float partial, const double pos[3],
    int isLocal, float liveYaw, float livePitch, int inWater, int sky, int blk, const float *ov)
{
    PmRender r;
    PmPose pose;
    PmFrame fr;
    int mainItem, offItem, rightPose, leftPose;
    int crouching = e->pose == MC_POSE_CROUCHING;
    int fallFlying = e->pose == MC_POSE_FALL_FLYING;
    const PmCube *cubes;

    if (!e->hasSprite || !e->a.init) return;
    mainItem = e->item[0] != 0;
    offItem = e->item[1] != 0;
    rightPose = (e->mainArm == 0 ? mainItem : offItem) ? PM_ARM_ITEM : PM_ARM_EMPTY;
    leftPose = (e->mainArm == 0 ? offItem : mainItem) ? PM_ARM_ITEM : PM_ARM_EMPTY;
    pm_extract(&e->a, partial, e->pose, crouching, fallFlying, e->mainArm, rightPose, leftPose, &r);
    if (isLocal) {
        float body = r.bodyRot;

        r.st.xRot = livePitch;
        r.st.yRot = pm_wrap_degrees(liveYaw - body);
    }
    if (ov != NULL) { r.bodyRot = ov[0]; r.st.yRot = ov[1]; r.st.xRot = ov[2]; }   /* bodyRot, yRot, xRot of the inventory preview */
    if (e->pose == MC_POSE_SLEEPING) return;
    pm_setup_anim(&r.st, &pose);
    memset(&fr, 0, sizeof(fr));
    fr.pos[0] = pos[0]; fr.pos[1] = pos[1]; fr.pos[2] = pos[2];
    fr.bodyRot = r.bodyRot;
    fr.scale = 0.9375f;
    if (e->pose == MC_POSE_DYING) {
        float fall = pm_sqrtf(((float)(e->a.deathTime > 0 ? e->a.deathTime - 1 : 0)) / 20.0f * 1.6f);

        fr.deathRoll = (fall < 1.0f ? fall : 1.0f) * 90.0f;
    } else if (r.st.swimAmount > 0.0f && !fallFlying) {
        float target = inWater ? -90.0f - r.st.xRot : -90.0f;

        fr.swimAngle = pm_lerp(r.st.swimAmount, 0.0f, target);
        fr.swimming = e->pose == MC_POSE_SWIMMING;
    } else if (fallFlying) {
        float t = (float)e->a.fallFlyTicks + partial;

        fr.swimAngle = pm_clamp(t * t / 100.0f, 0.0f, 1.0f) * (-90.0f - r.st.xRot);
    }
    cubes = pm->cubes[pm_skin_slim(e->skin) ? 1 : 0];
    pm_emit_model(buf, cubes, &pose, &fr, e, isLocal && pm->perspective == 0, sky, blk);
    if (!(isLocal && pm->perspective == 0)) em_emit_player_armor(buf, mesher, e, &pose, &fr, sky, blk);
    if (itm != NULL && !(isLocal && pm->perspective == 0)) {
        int arm;

        for (arm = 0; arm < 2; arm++) {   /* HumanoidArm.RIGHT, LEFT */
            int item = e->item[arm == e->mainArm ? 0 : 1];
            const HItemMesh *mesh = item > 0 ? em_item_mesh(mesher, item, arm == 0 ? HC_TP_RIGHT : HC_TP_LEFT) : NULL;

            if (mesh != NULL) pm_emit_held(itm, mesh, &pose.p[arm == 0 ? PM_RARM : PM_LARM], &fr, arm == 1, pm_skin_slim(e->skin), sky, blk);
        }
    }
}

/* ---- the player of the inventory screen ---- */

typedef struct { PmCtx *pm; HMesher *mesher; } PmPreview;

typedef struct { float x, y, u, v; } PvVert;

/* Sutherland-Hodgman against one side of the box: keeps x >= lim (axis 0, ge) or x <= lim, the same for y */
static int pv_clip(const PvVert *in, int n, PvVert *out, int axis, float lim, int ge)
{
    int i, m = 0;

    for (i = 0; i < n; i++) {
        const PvVert *a = &in[i], *b = &in[(i + 1) % n];
        float va = axis == 0 ? a->x : a->y, vb = axis == 0 ? b->x : b->y;
        int ina = ge ? va >= lim : va <= lim, inb = ge ? vb >= lim : vb <= lim;

        if (ina && m < 12) out[m++] = *a;
        if (ina != inb && m < 12) {
            float t = (lim - va) / (vb - va);

            out[m].x = a->x + t * (b->x - a->x); out[m].y = a->y + t * (b->y - a->y);
            out[m].u = a->u + t * (b->u - a->u); out[m].v = a->v + t * (b->v - a->v);
            m++;
        }
    }
    return m;
}

typedef struct { float z; PvVert p[4]; uint32_t argb; } PvQuad;

static int pv_cmp(const void *a, const void *b)
{
    float za = ((const PvQuad *)a)->z, zb = ((const PvQuad *)b)->z;

    return za < zb ? 1 : za > zb ? -1 : 0;   /* far first */
}

/* InventoryScreen.extractEntityInInventoryFollowsMouse + GuiEntityRenderer: the player model (body, armour, held items)
 * under translate(0, height / 2 + offsetY) * Rz(180) * Rx(yAngle * 20), orthographic at `size` pixels per block, lit by the
 * ENTITY_IN_UI lights, clipped to the box (the scissor). The polygons are projected on the CPU and painted far to near. */
static void pm_preview(void *vctx, int x0, int y0, int x1, int y1, float size, float offsetY, float mouseX, float mouseY)
{
    static const float L0[3] = {0.2f, -1.0f, 1.0f}, L1[3] = {-0.2f, -1.0f, 0.0f};
    PmPreview *pc = (PmPreview *)vctx;
    PmEnt *e = &pc->pm->local;
    HVertexBuf bufs[2];
    PvQuad *quads = NULL;
    size_t nq = 0, cap = 0, b, i;
    const double pos0[3] = {0.0, 0.0, 0.0};
    float cx = (float)(x0 + x1) * 0.5f, cy = (float)(y0 + y1) * 0.5f;
    float xAngle = atanf((cx - mouseX) / 40.0f), yAngle = atanf((cy - mouseY) / 40.0f);
    float ov[3], ca, sa, boxH;
    float n0 = sqrtf(0.2f * 0.2f + 1.0f + 1.0f), n1 = sqrtf(0.2f * 0.2f + 1.0f);

    if (!pc->pm->hasLocal || !e->hasSprite || !e->a.init) return;
    ov[0] = 180.0f + xAngle * 20.0f; ov[1] = xAngle * 20.0f;
    ov[2] = e->pose == MC_POSE_FALL_FLYING ? 0.0f : -yAngle * 20.0f;
    memset(bufs, 0, sizeof(bufs));
    pm_flat = 1; pm_lock_held = 1;
    pm_emit_player(&bufs[0], &bufs[1], pc->mesher, pc->pm, e, 1.0f, pos0, 0, 0.0f, 0.0f, 0, 15, 0, ov);
    pm_flat = 0; pm_lock_held = 0;
    ca = cosf(yAngle * 20.0f * (float)(3.14159265358979323846 / 180.0)); sa = sinf(yAngle * 20.0f * (float)(3.14159265358979323846 / 180.0));
    boxH = e->pose == MC_POSE_CROUCHING ? 1.5f : 1.8f;
    for (b = 0; b < 2; b++) {
        for (i = 0; i + 4 <= bufs[b].count; i += 4) {
            const HVertex *v = &bufs[b].v[i];
            float P[4][3], e1[3], e2[3], nrm[3], len, nl[3], d0, d1, shade, zc = 0.0f;
            PvQuad *q;
            int k;

            if (nq == cap) {
                size_t nc = cap == 0 ? 512 : cap * 2;
                PvQuad *g = realloc(quads, nc * sizeof(*g));

                if (g == NULL) break;
                quads = g; cap = nc;
            }
            for (k = 0; k < 4; k++) {
                float x = (float)v[k].x / 512.0f, y = (float)v[k].y / 512.0f, z = (float)v[k].z / 512.0f, yy;

                yy = y * ca - z * sa; z = y * sa + z * ca; y = yy;   /* Rx(yAngle * 20) */
                x = -x; y = -y;                                       /* Rz(180) */
                y += boxH * 0.5f + offsetY;
                P[k][0] = x; P[k][1] = y; P[k][2] = z;
                zc += z;
            }
            for (k = 0; k < 3; k++) { e1[k] = P[1][k] - P[0][k]; e2[k] = P[2][k] - P[1][k]; }
            nrm[0] = e1[1] * e2[2] - e1[2] * e2[1];
            nrm[1] = e1[2] * e2[0] - e1[0] * e2[2];
            nrm[2] = e1[0] * e2[1] - e1[1] * e2[0];
            len = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
            if (len < 1e-9f) continue;
            if (nrm[2] > 0.0f) for (k = 0; k < 3; k++) nrm[k] = -nrm[k];   /* toward the viewer (at -z) */
            nl[0] = nrm[0] / len; nl[1] = nrm[1] / len; nl[2] = -nrm[2] / len;   /* the light space has +z toward the viewer */
            d0 = (L0[0] * nl[0] + L0[1] * nl[1] + L0[2] * nl[2]) / n0;
            d1 = (L1[0] * nl[0] + L1[1] * nl[1] + L1[2] * nl[2]) / n1;
            shade = (d0 > 0.0f ? d0 : 0.0f) + (d1 > 0.0f ? d1 : 0.0f);
            shade = shade * 0.6f + 0.4f;
            if (shade > 1.0f) shade = 1.0f;
            q = &quads[nq++];
            q->z = zc * 0.25f;
            for (k = 0; k < 4; k++) {
                q->p[k].x = cx + size * P[k][0]; q->p[k].y = cy + size * P[k][1];
                q->p[k].u = (float)v[k].u / 65535.0f; q->p[k].v = (float)v[k].v / 65535.0f;
            }
            q->argb = ((uint32_t)v[0].a << 24) | ((uint32_t)((float)v[0].r * shade + 0.5f) << 16) |
                ((uint32_t)((float)v[0].g * shade + 0.5f) << 8) | (uint32_t)((float)v[0].b * shade + 0.5f);
        }
    }
    qsort(quads, nq, sizeof(*quads), pv_cmp);
    for (i = 0; i < nq; i++) {
        PvVert a[12], c[12];
        int n = 4, k;

        memcpy(a, quads[i].p, sizeof(quads[i].p));
        n = pv_clip(a, n, c, 0, (float)x0, 1);
        if (n > 0) n = pv_clip(c, n, a, 0, (float)x1, 0);
        if (n > 0) n = pv_clip(a, n, c, 1, (float)y0, 1);
        if (n > 0) n = pv_clip(c, n, a, 1, (float)y1, 0);
        for (k = 1; k + 1 < n; k++) {
            hud_vert(a[0].x, a[0].y, 0.0f, a[0].u, a[0].v, quads[i].argb);
            hud_vert(a[k].x, a[k].y, 0.0f, a[k].u, a[k].v, quads[i].argb);
            hud_vert(a[k + 1].x, a[k + 1].y, 0.0f, a[k + 1].u, a[k + 1].v, quads[i].argb);
            hud_vert(a[k + 1].x, a[k + 1].y, 0.0f, a[k + 1].u, a[k + 1].v, quads[i].argb);
        }
    }
    free(quads);
    hm_buf_free(&bufs[0]);
    hm_buf_free(&bufs[1]);
}

/* ===== PLAYER MODEL END ===== */
/* ===== SKY BEGIN ===== */

/* The day and night cycle and everything that follows from it, a port of the 26.3 client:
 * ClientClockManager (the clocks the update_time packet sets and the client ticks), the overworld
 * and moon Timelines (keyframe tracks, EasingType, KeyframeTrackSampler), the layers of the
 * EnvironmentAttributeSystem (dimension, timelines, weather: WeatherAttributes), the Lightmap
 * shader (computed on the CPU into a 16x16 table), the AtmosphericFogEnvironment and
 * FogRenderer colours, the SkyRenderer geometry (sky disc, sunrise fan, sun, moon, stars) and the
 * CloudRenderer meshes. The numbers are checked against the real classes by tools/sky_oracle
 * (tests/fixtures/sky/sky.txt, tests/high_sky_test.c).
 *
 * Not modelled: the biome layer of the attributes (every biome is plains: the sky, fog and water
 * colours of desert, swamp, ... differ), the end flash, the boss bar world darkening, night
 * vision and darkness lightmap terms (no mob effects here). */

typedef struct { int t; int32_t c; float f; } SkKey;     /* keyframe: tick, ARGB colour or float */
typedef struct { const SkKey *k; int n; int period; int ease; } SkTrack;
enum { SK_EASE_LINEAR, SK_EASE_CONSTANT, SK_EASE_SKY };

#define SK_DEG2RAD 0.017453292f                          /* (float)(Math.PI / 180.0) */

static float sk_f8(int channel) { return (float)channel / 255.0f; }
/* ARGB.as8BitChannel */
static int sk_as8(float v) { return (int)floorf(v * 255.0f); }
static void sk_rgb24(int32_t argb, float o[3])
{
    uint32_t u = (uint32_t)argb;

    o[0] = sk_f8((int)((u >> 16) & 255U)); o[1] = sk_f8((int)((u >> 8) & 255U)); o[2] = sk_f8((int)(u & 255U));
}
static void sk_argb32(int32_t argb, float o[4])
{
    sk_rgb24(argb, o);
    o[3] = sk_f8((int)(((uint32_t)argb >> 24) & 255U));
}
static int32_t sk_color_f(float a, float r, float g, float b)    /* ARGB.colorFromFloat */
{
    return (int32_t)(((uint32_t)sk_as8(a) & 255U) << 24 | ((uint32_t)sk_as8(r) & 255U) << 16 |
        ((uint32_t)sk_as8(g) & 255U) << 8 | ((uint32_t)sk_as8(b) & 255U));
}
static float sk_lerp(float a, float p0, float p1) { return p0 + a * (p1 - p0); }
static float sk_clampf(float v, float lo, float hi) { return v < lo ? lo : (v < hi ? v : hi); }
static float sk_sin(float x) { return hh_sin(x); }

/* EasingType.CubicBezier (symmetricCubicBezier(0.362, 0.241)) */
static float sk_bez(float a, float b, float c, float t) { return ((a * t + b) * t + c) * t; }
static float sk_bez_grad(float a, float b, float c, float t) { return (3.0f * a * t + 2.0f * b) * t + c; }

static float sk_ease(int ease, float x)
{
    const float x1 = 0.362f, y1 = 0.241f, x2 = 1.0f - 0.362f, y2 = 1.0f - 0.241f;
    float xa, xb, xc, ya, yb, yc, t, t0, t1;
    int i;

    if (ease == SK_EASE_CONSTANT) return 0.0f;
    if (ease == SK_EASE_LINEAR) return x;
    xa = 3.0f * x1 - 3.0f * x2 + 1.0f; xb = -6.0f * x1 + 3.0f * x2; xc = 3.0f * x1;
    ya = 3.0f * y1 - 3.0f * y2 + 1.0f; yb = -6.0f * y1 + 3.0f * y2; yc = 3.0f * y1;
    t = x;
    for (i = 0; i < 4; i++) {
        float error = sk_bez(xa, xb, xc, t) - x, gradient;

        if (fabsf(error) < 1.0E-5f) return sk_bez(ya, yb, yc, t);
        gradient = sk_bez_grad(xa, xb, xc, t);
        if (gradient < 1.0E-5f) break;
        t -= sk_clampf(error / gradient, -0.25f, 0.25f);
    }
    t0 = 0.0f; t1 = 1.0f;
    for (; t0 < t1; t = (t1 + t0) / 2.0f) {
        float error = sk_bez(xa, xb, xc, t) - x;

        if (fabsf(error) < 1.0E-5f) return sk_bez(ya, yb, yc, t);
        if (error < 0.0f) t0 = t; else t1 = t;
    }
    return sk_bez(ya, yb, yc, t);
}

/* KeyframeTrackSampler.sample: the keyframes a and b the tick lies between and the eased blend
 * between them (0: the value of a). With a period the track wraps from the last keyframe to the
 * first one. */
static void sk_locate(const SkTrack *tr, int64_t ticks, int *ia, int *ib, float *alpha)
{
    int64_t loop = ticks;
    int segs, s, n = tr->n;

    if (n == 1) { *ia = *ib = 0; *alpha = 0.0f; return; }
    if (tr->period > 0) {
        loop = ticks % tr->period;
        if (loop < 0) loop += tr->period;
    }
    segs = tr->period > 0 ? n + 1 : n - 1;
    for (s = 0; s < segs; s++) {
        int fa, fb;
        long from, to;

        if (tr->period > 0) {
            if (s == 0) { fa = n - 1; fb = 0; from = tr->k[n - 1].t - tr->period; to = tr->k[0].t; }
            else if (s == n) { fa = n - 1; fb = 0; from = tr->k[n - 1].t; to = tr->k[0].t + tr->period; }
            else { fa = s - 1; fb = s; from = tr->k[s - 1].t; to = tr->k[s].t; }
        } else {
            fa = s; fb = s + 1; from = tr->k[s].t; to = tr->k[s + 1].t;
        }
        if (loop < to || s == segs - 1) {
            *ia = fa; *ib = fb;
            if (loop <= from) *alpha = 0.0f;
            else if (loop >= to) *alpha = 1.0f;
            else *alpha = sk_ease(tr->ease, (float)(loop - from) / (float)(to - from));
            return;
        }
    }
}

static float sk_track_f(const SkTrack *tr, int64_t ticks)
{
    int a, b;
    float al;

    sk_locate(tr, ticks, &a, &b, &al);
    if (al == 0.0f) return tr->k[a].f;
    if (al == 1.0f) return tr->k[b].f;
    return sk_lerp(al, tr->k[a].f, tr->k[b].f);
}

static void sk_track_c(const SkTrack *tr, int64_t ticks, float o[4])
{
    int a, b, i;
    float al, ca[4], cb[4];

    sk_locate(tr, ticks, &a, &b, &al);
    sk_argb32(tr->k[a].c, ca);
    if (al == 0.0f) { memcpy(o, ca, sizeof(ca)); return; }
    sk_argb32(tr->k[b].c, cb);
    if (al == 1.0f) { memcpy(o, cb, sizeof(cb)); return; }
    for (i = 0; i < 4; i++) o[i] = sk_lerp(al, ca[i], cb[i]);
}

/* Timelines.OVERWORLD_DAY (period 24000) */
#define SK_NIGHT_SKY_LIGHT_COLOR_F 0.48f, 0.48f, 1.0f
static const SkKey sk_k_angle_sun[] = {{6000, 0, 360.0f}, {6000, 0, 0.0f}};
static const SkKey sk_k_angle_moon[] = {{6000, 0, 540.0f}, {6000, 0, 180.0f}};
static const SkKey sk_k_fog_mul[] = {{133, -1, 0}, {11867, -1, 0}, {13670, 0x0F0F16, 0}, {22330, 0x0F0F16, 0}};
static const SkKey sk_k_sky_mul[] = {{133, -1, 0}, {11867, -1, 0}, {13670, -16777216, 0}, {22330, -16777216, 0}};
/* SKY_LIGHT_COLOR multiplies by colorFromFloat(1, 0.48, 0.48, 1.0) = 0xFF7A7AFF at night */
static const SkKey sk_k_skylight_color[] = {{730, -1, 0}, {11270, -1, 0}, {13140, (int32_t)0xFF7A7AFFu, 0},
    {22860, (int32_t)0xFF7A7AFFu, 0}};
static const SkKey sk_k_skylight_factor[] = {{730, 0, 1.0f}, {11270, 0, 1.0f}, {13140, 0, 0.24f}, {22860, 0, 0.24f}};
static const SkKey sk_k_skylight_level[] = {{133, 0, 1.0f}, {11867, 0, 1.0f}, {13670, 0, 0.26666668f},
    {22330, 0, 0.26666668f}};
static const SkKey sk_k_sunrise[] = {
    {71, 1609540403, 0}, {310, 703969843, 0}, {565, 117167155, 0}, {730, 16770355, 0}, {11270, 16770355, 0},
    {11397, 83679283, 0}, {11522, 268028723, 0}, {11690, 703969843, 0}, {11929, 1609540403, 0},
    {12243, -1310226637, 0}, {12358, -857440717, 0}, {12512, -371166669, 0}, {12613, -153261261, 0},
    {12732, -19242189, 0}, {12841, -19440589, 0}, {13035, -321760973, 0}, {13252, -1043577037, 0},
    {13775, 918435635, 0}, {13888, 532362547, 0}, {14039, 163001139, 0}, {14192, 11744051, 0},
    {21807, 11678515, 0}, {21961, 163001139, 0}, {22112, 532362547, 0}, {22225, 918435635, 0},
    {22748, -1043577037, 0}, {22965, -321760973, 0}, {23159, -19440589, 0}, {23272, -19242189, 0},
    {23488, -371166669, 0}, {23642, -857440717, 0}, {23757, -1310226637, 0}};
static const SkKey sk_k_stars[] = {
    {92, 0, 0.037f}, {627, 0, 0.0f}, {11373, 0, 0.0f}, {11732, 0, 0.016f}, {11959, 0, 0.044f},
    {12399, 0, 0.143f}, {12729, 0, 0.258f}, {13228, 0, 0.5f}, {22772, 0, 0.5f}, {23032, 0, 0.364f},
    {23356, 0, 0.225f}, {23758, 0, 0.101f}};
static const SkKey sk_k_cloud_mul[] = {{133, -1, 0}, {11867, -1, 0}, {13670, (int32_t)0xFF191926u, 0},
    {22330, (int32_t)0xFF191926u, 0}};
#define SK_TR(a, e) {(a), (int)(sizeof(a) / sizeof((a)[0])), 24000, (e)}

/* the clocks of ClientClockManager: 0 the overworld clock, 1 the end clock (registry order) */
typedef struct { int64_t total; float partial; float rate; } SkClock;
typedef struct {
    int dim;                   /* 0 overworld, 1 nether, 2 end */
    int flat;                  /* the login/respawn isFlat */
    int64_t gameTime;          /* ClientLevelData.gameTime */
    int64_t lastTick;          /* ClientClockManager.lastTickGameTime */
    SkClock clock[2];
    float rain, thunder;       /* Level.rainLevel and the raw thunderLevel (getThunderLevel = thunder * rain) */
    int gotTime;
} SkWorld;

static void sk_world_init(SkWorld *w)
{
    memset(w, 0, sizeof(*w));
    w->clock[0].rate = 1.0f; w->clock[1].rate = 1.0f;
}

/* ClientClockManager.tick */
static void sk_clock_tick(SkWorld *w, int64_t gameTime)
{
    int64_t delta = gameTime - w->lastTick;
    int i;

    w->lastTick = gameTime;
    for (i = 0; i < 2; i++) {
        double np = (double)w->clock[i].partial + (double)delta * (double)w->clock[i].rate;
        int64_t full = (int64_t)floor(np);

        w->clock[i].partial = (float)(np - (double)full);
        w->clock[i].total += full;
    }
}

/* ClientLevel.tickTime */
static void sk_world_tick(SkWorld *w)
{
    w->gameTime++;
    sk_clock_tick(w, w->gameTime);
}

/* handleSetTime: ClientLevel.setTimeFromServer, then ClientClockManager.handleUpdates */
static void sk_world_set_time(SkWorld *w, int64_t gameTime, int n, const int *ids, const int64_t *total,
    const float *partial, const float *rate)
{
    int i;

    w->gameTime = gameTime;
    sk_clock_tick(w, gameTime);
    for (i = 0; i < n; i++) {
        if (ids[i] < 0 || ids[i] > 1) continue;
        w->clock[ids[i]].total = total[i];
        w->clock[ids[i]].partial = partial[i];
        w->clock[ids[i]].rate = rate[i];
    }
    w->gotTime = 1;
}

/* the packet readers of the sky state */
typedef struct { const uint8_t *p, *end; int bad; } SkR;
static int sk_r_u8(SkR *r) { if (r->end - r->p < 1) { r->bad = 1; return 0; } return *r->p++; }
static uint32_t sk_r_u32(SkR *r)
{
    uint32_t v;

    if (r->end - r->p < 4) { r->bad = 1; return 0; }
    v = ((uint32_t)r->p[0] << 24) | ((uint32_t)r->p[1] << 16) | ((uint32_t)r->p[2] << 8) | r->p[3];
    r->p += 4;
    return v;
}
static uint64_t sk_r_u64(SkR *r) { uint64_t h = sk_r_u32(r); return (h << 32) | sk_r_u32(r); }
static float sk_r_f32(SkR *r) { uint32_t u = sk_r_u32(r); float f; memcpy(&f, &u, 4); return f; }
static uint64_t sk_r_varlong(SkR *r)
{
    uint64_t v = 0;
    int shift = 0;

    for (;;) {
        int b;

        if (shift > 63) { r->bad = 1; return 0; }
        b = sk_r_u8(r);
        if (r->bad) return 0;
        v |= (uint64_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) break;
        shift += 7;
    }
    return v;
}
static int32_t sk_r_varint(SkR *r) { return (int32_t)(uint32_t)sk_r_varlong(r); }
static int sk_r_string(SkR *r, char *out, size_t cap)    /* varint length, then the bytes (kept up to cap - 1) */
{
    int32_t n = sk_r_varint(r);

    if (r->bad || n < 0 || r->end - r->p < n) { r->bad = 1; return 0; }
    if (out != NULL && cap > 0) {
        size_t c = (size_t)n < cap - 1 ? (size_t)n : cap - 1;

        memcpy(out, r->p, c);
        out[c] = '\0';
    }
    r->p += n;
    return 1;
}

/* CommonPlayerSpawnInfo: the dimension (the level key) and isFlat */
static void sk_read_spawn_info(SkWorld *w, SkR *r)
{
    char key[96];
    int dim;

    (void)sk_r_varint(r);
    if (!sk_r_string(r, key, sizeof(key))) return;
    (void)sk_r_u64(r);
    (void)sk_r_u8(r);
    { int prev = sk_r_u8(r); (void)prev; }
    (void)sk_r_u8(r);
    { int flat = sk_r_u8(r); if (!r->bad) w->flat = flat != 0; }
    if (r->bad) return;
    dim = strstr(key, "the_nether") != NULL ? 1 : (strstr(key, "the_end") != NULL ? 2 : 0);
    w->dim = dim;
}

#define SK_PKT_GAME_EVENT 39
#define SK_PKT_LOGIN 50
#define SK_PKT_RESPAWN 84
#define SK_PKT_UPDATE_TIME 115

/* the play packets of the sky: login and respawn (the dimension), game_event (rain and thunder),
 * update_time (the clocks) */
static void sk_on_packet(SkWorld *w, int32_t id, const uint8_t *payload, size_t size)
{
    SkR r = {payload, payload + size, 0};

    switch (id) {
    case SK_PKT_LOGIN: {
        int32_t n, i;

        (void)sk_r_u32(&r); (void)sk_r_u8(&r);
        n = sk_r_varint(&r);
        for (i = 0; i < n && !r.bad; i++) (void)sk_r_string(&r, NULL, 0);
        (void)sk_r_varint(&r); (void)sk_r_varint(&r); (void)sk_r_varint(&r);
        (void)sk_r_u8(&r); (void)sk_r_u8(&r); (void)sk_r_u8(&r);
        if (!r.bad) {
            SkWorld keep = *w;

            sk_read_spawn_info(w, &r);
            if (r.bad) *w = keep;
            w->rain = 0.0f; w->thunder = 0.0f;
        }
        break;
    }
    case SK_PKT_RESPAWN: {
        SkWorld keep = *w;

        sk_read_spawn_info(w, &r);
        if (r.bad) *w = keep;
        break;
    }
    case SK_PKT_GAME_EVENT: {
        int ev = sk_r_u8(&r);
        float v = sk_r_f32(&r);

        if (r.bad) break;
        /* ClientPacketListener.handleGameEvent: START_RAINING 1, STOP_RAINING 2, RAIN_LEVEL_CHANGE 7,
         * THUNDER_LEVEL_CHANGE 8; Level.setRainLevel / setThunderLevel clamp to 0..1 */
        if (ev == 1) w->rain = 0.0f;
        else if (ev == 2) w->rain = 1.0f;
        else if (ev == 7) w->rain = sk_clampf(v, 0.0f, 1.0f);
        else if (ev == 8) w->thunder = sk_clampf(v, 0.0f, 1.0f);
        break;
    }
    case SK_PKT_UPDATE_TIME: {
        int64_t gameTime = (int64_t)sk_r_u64(&r);
        int32_t n = sk_r_varint(&r), i, ids[2], m = 0;
        int64_t total[2];
        float partial[2], rate[2];

        if (r.bad || n < 0 || n > 64) break;
        for (i = 0; i < n && !r.bad; i++) {
            int32_t cid = sk_r_varint(&r);
            int64_t t = (int64_t)sk_r_varlong(&r);
            float p = sk_r_f32(&r), rt = sk_r_f32(&r);

            if (r.bad) break;
            if (m < 2) { ids[m] = cid; total[m] = t; partial[m] = p; rate[m] = rt; m++; }
        }
        if (!r.bad) sk_world_set_time(w, gameTime, m, ids, total, partial, rate);
        break;
    }
    default: break;
    }
}

/* Level.getRainLevel(1) and getThunderLevel(1) */
static float sk_rain_level(const SkWorld *w) { return w->rain; }
static float sk_thunder_level(const SkWorld *w) { return w->thunder * w->rain; }
/* Level.canHaveWeather for the vanilla dimensions: skylight, no ceiling, not the end */
static int sk_can_have_weather(const SkWorld *w) { return w->dim == 0; }

typedef struct {
    float sunAngle, moonAngle, starAngle;       /* degrees */
    int moonPhase;                              /* MoonPhase.index */
    float starBrightness;
    float skyColor[3], fogColor[3], cloudColor[4], sunrise[4];
    float skyLightColor[3], skyLightFactor, skyLightLevel;
    float ambient[3], blockTint[3], nightVision[3];
    float cloudHeight, fogStart, fogEnd, skyFogEnd, cloudFogEnd;
    float waterFogColor[3], waterFogStart, waterFogEnd;
} SkEnv;

static void sk_lerp3(float a, const float *p0, const float *p1, float *o)
{
    o[0] = p0[0] + (p1[0] - p0[0]) * a; o[1] = p0[1] + (p1[1] - p0[1]) * a; o[2] = p0[2] + (p1[2] - p0[2]) * a;
}
static void sk_lerp4(float a, const float *p0, const float *p1, float *o)
{
    sk_lerp3(a, p0, p1, o);
    o[3] = p0[3] + (p1[3] - p0[3]) * a;
}

/* OverworldBiomes.calculateSkyColor (Mth.hsvToRgb) */
static void sk_calc_sky_color(float temperature, float o[3])
{
    float temp = temperature / 3.0f, hue, sat, f, p, q, t, v = 1.0f, r, g, b;
    int h;

    temp = sk_clampf(temp, -1.0f, 1.0f);
    hue = 0.62222224f - temp * 0.05f;
    sat = 0.5f + temp * 0.1f;
    h = (int)(hue * 6.0f) % 6;
    f = hue * 6.0f - (float)h;
    p = v * (1.0f - sat); q = v * (1.0f - f * sat); t = v * (1.0f - (1.0f - f) * sat);
    switch (h) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
    {
        int ri = (int)(r * 255.0f), gi = (int)(g * 255.0f), bi = (int)(b * 255.0f);

        if (ri > 255) ri = 255; if (gi > 255) gi = 255; if (bi > 255) bi = 255;
        o[0] = sk_f8(ri); o[1] = sk_f8(gi); o[2] = sk_f8(bi);
    }
}

/* ColorModifier.BLEND_TO_GRAY (RGB and ARGB): srgbLerp(factor, c, greyscale(c) * brightness) */
static void sk_blend_gray(float c[4], int has_alpha, float brightness, float factor)
{
    float g = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f, gs, o[4], grey[4];

    gs = sk_clampf(g * brightness, 0.0f, 1.0f);
    grey[0] = grey[1] = grey[2] = gs;
    grey[3] = c[3];
    if (has_alpha) sk_lerp4(factor, c, grey, o); else { sk_lerp3(factor, c, grey, o); o[3] = c[3]; }
    memcpy(c, o, sizeof(float) * (has_alpha ? 4 : 3));
}

/* The weather layer of one attribute (WeatherAttributes.addLayer): the rain entry with the rain
 * level minus the thunder level, then the thunder entry with the thunder level. */
typedef enum { SK_W_SKY, SK_W_FOG, SK_W_CLOUD, SK_W_LEVEL, SK_W_LIGHT_COLOR, SK_W_LIGHT_FACTOR,
    SK_W_STARS, SK_W_SUNRISE } SkWAttr;

static void sk_weather_apply(SkWAttr which, int kind /* 0 rain, 1 thunder */, float level, float *v /* up to 4 */)
{
    float val[4];

    if (level <= 0.0f) return;
    memcpy(val, v, sizeof(val));
    switch (which) {
    case SK_W_SKY:
        sk_blend_gray(val, 0, kind == 0 ? 0.6f : 0.24f, kind == 0 ? 0.75f : 0.94f);
        sk_lerp3(level, v, val, v);
        break;
    case SK_W_FOG: {
        float m[3];

        if (kind == 0) sk_rgb24(sk_color_f(1.0f, 0.5f, 0.5f, 0.6f), m);
        else sk_rgb24(sk_color_f(1.0f, 0.25f, 0.25f, 0.3f), m);
        val[0] *= m[0]; val[1] *= m[1]; val[2] *= m[2];
        sk_lerp3(level, v, val, v);
        break;
    }
    case SK_W_CLOUD:
        sk_blend_gray(val, 1, kind == 0 ? 0.24f : 0.095f, kind == 0 ? 0.5f : 0.94f);
        sk_lerp4(level, v, val, v);
        break;
    case SK_W_LEVEL:
        val[0] = sk_lerp(kind == 0 ? 0.3125f : 0.52734375f, v[0], 4.0f);
        v[0] = sk_lerp(level, v[0], val[0]);
        break;
    case SK_W_LIGHT_FACTOR:
        val[0] = sk_lerp(kind == 0 ? 0.3125f : 0.52734375f, v[0], 0.24f);
        v[0] = sk_lerp(level, v[0], val[0]);
        break;
    case SK_W_LIGHT_COLOR: {
        /* ALPHA_BLEND_RGB with ARGB.color(alpha, NIGHT_SKY_LIGHT_COLOR): the alpha is a floored byte */
        float src[4];
        int32_t col = (int32_t)((uint32_t)(((uint32_t)sk_as8(kind == 0 ? 0.3125f : 0.52734375f) << 24) | 0x7A7AFFU));

        sk_argb32(col, src);
        if (src[3] != 0.0f) sk_lerp3(src[3], v, src, val); else memcpy(val, v, sizeof(float) * 3);
        sk_lerp3(level, v, val, v);
        break;
    }
    case SK_W_STARS:
        v[0] = sk_lerp(level, v[0], 0.0f);
        break;
    case SK_W_SUNRISE: {
        float m[4];

        if (kind == 0) sk_argb32(sk_color_f(1.0f, 0.5f, 0.5f, 0.6f), m);
        else sk_argb32(sk_color_f(1.0f, 0.25f, 0.25f, 0.3f), m);
        val[0] *= m[0]; val[1] *= m[1]; val[2] *= m[2]; val[3] *= m[3];
        sk_lerp4(level, v, val, v);
        break;
    }
    }
}

static void sk_weather(SkWAttr which, float rain, float thunder, float *v)
{
    sk_weather_apply(which, 0, rain - thunder, v);
    sk_weather_apply(which, 1, thunder, v);
}

/* The environment attribute values at one moment: dimension constants, then the overworld day and
 * moon timelines, then the weather layer; dayTicks is the total ticks of the dimension's clock. */
static void sk_env_compute(int dim, int64_t dayTicks, float rain, float thunder, int weather, SkEnv *e)
{
    SkEnv z;
    float base[4], arg[4];

    memset(&z, 0, sizeof(z));
    z.moonPhase = 0;
    sk_rgb24(0, z.fogColor);
    z.fogStart = 0.0f; z.fogEnd = 1024.0f; z.skyFogEnd = 512.0f; z.cloudFogEnd = 2048.0f;
    sk_rgb24((int32_t)0xFF050533u, z.waterFogColor);
    z.waterFogStart = -8.0f; z.waterFogEnd = 96.0f;
    z.cloudHeight = 192.33f;
    sk_rgb24(-1, z.skyLightColor);
    z.skyLightFactor = 1.0f; z.skyLightLevel = 15.0f;
    sk_rgb24(-10100, z.blockTint);
    sk_rgb24(-6710887, z.nightVision);
    sk_rgb24(-16777216, z.ambient);
    if (dim == 0) {
        SkTrack ts = SK_TR(sk_k_angle_sun, SK_EASE_SKY), tm = SK_TR(sk_k_angle_moon, SK_EASE_SKY);
        SkTrack tfm = SK_TR(sk_k_fog_mul, SK_EASE_LINEAR), tsm = SK_TR(sk_k_sky_mul, SK_EASE_LINEAR);
        SkTrack tlc = SK_TR(sk_k_skylight_color, SK_EASE_LINEAR), tlf = SK_TR(sk_k_skylight_factor, SK_EASE_LINEAR);
        SkTrack tll = SK_TR(sk_k_skylight_level, SK_EASE_LINEAR), tsr = SK_TR(sk_k_sunrise, SK_EASE_LINEAR);
        SkTrack tst = SK_TR(sk_k_stars, SK_EASE_LINEAR), tcm = SK_TR(sk_k_cloud_mul, SK_EASE_LINEAR);

        /* dimension layer */
        sk_rgb24(-4138753, z.fogColor);
        sk_calc_sky_color(0.8f, z.skyColor);
        sk_rgb24(-16119286, z.ambient);
        sk_argb32(sk_color_f(0.8f, 1.0f, 1.0f, 1.0f), z.cloudColor);
        z.cloudColor[3] = sk_f8(sk_as8(0.8f));
        z.cloudHeight = 192.33f;
        /* timelines */
        z.sunAngle = sk_track_f(&ts, dayTicks);
        z.moonAngle = sk_track_f(&tm, dayTicks);
        z.starAngle = sk_track_f(&ts, dayTicks);
        { int64_t m = dayTicks % 192000; if (m < 0) m += 192000; z.moonPhase = (int)(m / 24000); }
        sk_track_c(&tfm, dayTicks, arg);
        z.fogColor[0] *= arg[0]; z.fogColor[1] *= arg[1]; z.fogColor[2] *= arg[2];
        sk_track_c(&tsm, dayTicks, arg);
        z.skyColor[0] *= arg[0]; z.skyColor[1] *= arg[1]; z.skyColor[2] *= arg[2];
        sk_track_c(&tlc, dayTicks, arg);
        z.skyLightColor[0] *= arg[0]; z.skyLightColor[1] *= arg[1]; z.skyLightColor[2] *= arg[2];
        z.skyLightFactor *= sk_track_f(&tlf, dayTicks);
        z.skyLightLevel *= sk_track_f(&tll, dayTicks);
        sk_track_c(&tsr, dayTicks, z.sunrise);
        { float sb = sk_track_f(&tst, dayTicks); z.starBrightness = z.starBrightness > sb ? z.starBrightness : sb; }
        sk_track_c(&tcm, dayTicks, arg);
        z.cloudColor[0] *= arg[0]; z.cloudColor[1] *= arg[1]; z.cloudColor[2] *= arg[2]; z.cloudColor[3] *= arg[3];
        /* weather */
        if (weather) {
            memcpy(base, z.skyColor, sizeof(float) * 3); sk_weather(SK_W_SKY, rain, thunder, base); memcpy(z.skyColor, base, sizeof(float) * 3);
            memcpy(base, z.fogColor, sizeof(float) * 3); sk_weather(SK_W_FOG, rain, thunder, base); memcpy(z.fogColor, base, sizeof(float) * 3);
            sk_weather(SK_W_CLOUD, rain, thunder, z.cloudColor);
            sk_weather(SK_W_LEVEL, rain, thunder, &z.skyLightLevel);
            memcpy(base, z.skyLightColor, sizeof(float) * 3); sk_weather(SK_W_LIGHT_COLOR, rain, thunder, base); memcpy(z.skyLightColor, base, sizeof(float) * 3);
            sk_weather(SK_W_LIGHT_FACTOR, rain, thunder, &z.skyLightFactor);
            sk_weather(SK_W_STARS, rain, thunder, &z.starBrightness);
            sk_weather(SK_W_SUNRISE, rain, thunder, z.sunrise);
        }
    } else if (dim == 1) {
        z.fogStart = 10.0f; z.fogEnd = 96.0f;
        sk_rgb24((int32_t)sk_color_f(1.0f, 0.48f, 0.48f, 1.0f), z.skyLightColor);
        z.skyLightLevel = 4.0f; z.skyLightFactor = 0.0f;
        sk_rgb24(-13621215, z.ambient);
        sk_rgb24(-13432824, z.fogColor);            /* nether_wastes (the biome layer) */
    } else {
        sk_rgb24(-15199464, z.fogColor);
        sk_rgb24(-5480243, z.skyLightColor);
        sk_rgb24(-16777216, z.skyColor);
        z.skyLightFactor = 0.0f;
        sk_rgb24(-12630209, z.ambient);
    }
    *e = z;
}

/* EnvironmentAttributeProbe.ValueProbe.get: the value of the last tick lerped to the value of this
 * tick with the partial tick; the angles use LerpFunction.ofDegrees(90), the moon phase the new one. */
static float sk_lerp_degrees(float a, float from, float to)
{
    float d = fmodf(to - from, 360.0f);

    if (d >= 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return fabsf(d) >= 90.0f ? to : from + a * d;
}

static void sk_env_lerp(float a, const SkEnv *p, const SkEnv *c, SkEnv *o)
{
    *o = *c;
    o->sunAngle = sk_lerp_degrees(a, p->sunAngle, c->sunAngle);
    o->moonAngle = sk_lerp_degrees(a, p->moonAngle, c->moonAngle);
    o->starAngle = sk_lerp_degrees(a, p->starAngle, c->starAngle);
    o->starBrightness = sk_lerp(a, p->starBrightness, c->starBrightness);
    sk_lerp3(a, p->skyColor, c->skyColor, o->skyColor);
    sk_lerp3(a, p->fogColor, c->fogColor, o->fogColor);
    sk_lerp4(a, p->cloudColor, c->cloudColor, o->cloudColor);
    sk_lerp4(a, p->sunrise, c->sunrise, o->sunrise);
    sk_lerp3(a, p->skyLightColor, c->skyLightColor, o->skyLightColor);
    o->skyLightFactor = sk_lerp(a, p->skyLightFactor, c->skyLightFactor);
    o->skyLightLevel = sk_lerp(a, p->skyLightLevel, c->skyLightLevel);
    sk_lerp3(a, p->ambient, c->ambient, o->ambient);
    o->cloudHeight = sk_lerp(a, p->cloudHeight, c->cloudHeight);
}

/* ---- the lightmap (lightmap.fsh) ---- */

typedef struct {
    float skyFactor, blockFactor, brightness;
    float blockTint[3], skyColor[3], ambient[3];
    float nightVision[3], nightVisionFactor;
    float darkness;                                  /* darknessEffectScale */
} SkLightIn;

static void sk_light_in(const SkEnv *e, float blockFlicker, SkLightIn *in)
{
    memset(in, 0, sizeof(*in));
    in->skyFactor = e->skyLightFactor;
    in->blockFactor = blockFlicker + 1.4f;
    in->brightness = 0.5f;                           /* Options.gamma default */
    memcpy(in->blockTint, e->blockTint, sizeof(in->blockTint));
    memcpy(in->skyColor, e->skyLightColor, sizeof(in->skyColor));
    memcpy(in->ambient, e->ambient, sizeof(in->ambient));
    memcpy(in->nightVision, e->nightVision, sizeof(in->nightVision));
}

static float sk_get_brightness(float level) { return level / (4.0f - 3.0f * level); }

/* One texel of the lightmap as floats (before the RGBA8 conversion): block level, sky level 0..15 */
static void sk_lightmap_texel(const SkLightIn *in, int block, int sky, float out[3])
{
    float bl = (float)block / 15.0f, sl = (float)sky / 15.0f;
    float bb = sk_get_brightness(bl) * in->blockFactor, sb = sk_get_brightness(sl) * in->skyFactor;
    float par = (2.0f * bl - 1.0f) * (2.0f * bl - 1.0f), c[3], mx, notg;
    int i;

    for (i = 0; i < 3; i++) {
        float nv = in->nightVision[i] * in->nightVisionFactor;
        float blockColor = in->blockTint[i] + (1.0f - in->blockTint[i]) * (0.9f * par);

        c[i] = in->ambient[i] > nv ? in->ambient[i] : nv;
        c[i] += in->skyColor[i] * sb;
        c[i] += blockColor * bb;
        c[i] = c[i] - in->darkness;
        c[i] = sk_clampf(c[i], 0.0f, 1.0f);
    }
    mx = c[0] > c[1] ? c[0] : c[1];
    if (c[2] > mx) mx = c[2];
    if (mx > 0.0f) {
        float inv = 1.0f - mx;

        notg = 1.0f - inv * inv * inv * inv;
        for (i = 0; i < 3; i++) {
            float ng = c[i] * (notg / mx);

            out[i] = c[i] + (ng - c[i]) * in->brightness;
        }
    } else {
        out[0] = out[1] = out[2] = 0.0f;
    }
}

/* the 16 x 16 RGBA8 texture: row = sky level, column = block level */
static void sk_lightmap_build(const SkLightIn *in, uint8_t *rgba)
{
    int sky, block, i;

    for (sky = 0; sky < 16; sky++) {
        for (block = 0; block < 16; block++) {
            float c[3];
            uint8_t *px = rgba + ((size_t)sky * 16U + (size_t)block) * 4U;

            sk_lightmap_texel(in, block, sky, c);
            for (i = 0; i < 3; i++) px[i] = (uint8_t)(sk_clampf(c[i], 0.0f, 1.0f) * 255.0f + 0.5f);
            px[3] = 255;
        }
    }
}

/* LightmapRenderStateExtractor.tick: the block light flicker random walk (an unseeded RandomSource
 * in the game; a fixed seed here so that two runs agree) */
typedef struct { uint64_t seed; float flicker; } SkFlicker;

static float sk_rand_float(SkFlicker *f)
{
    f->seed = (f->seed * 25214903917ULL + 11ULL) & 281474976710655ULL;
    return (float)(int)(f->seed >> 24) * 5.9604645E-8f;
}

static void sk_flicker_tick(SkFlicker *f)
{
    float a, b, c, d;

    if (f->seed == 0) f->seed = (0x5DEECE66DULL ^ 25214903917ULL) & 281474976710655ULL;
    a = sk_rand_float(f); b = sk_rand_float(f); c = sk_rand_float(f); d = sk_rand_float(f);
    f->flicker = f->flicker + (a - b) * c * d * 0.1f;
    f->flicker *= 0.9f;
}

/* ---- fog (AtmosphericFogEnvironment, WaterFogEnvironment, FogRenderer) ---- */

typedef struct {
    float color[4];
    float envStart, envEnd, rdStart, rdEnd, skyEnd, cloudEnd;
} SkFog;

static float sk_clamped_lerp(float f, float lo, float hi)
{
    if (f < 0.0f) return lo;
    return f > 1.0f ? hi : sk_lerp(f, lo, hi);
}

/* AtmosphericFogEnvironment.getBaseColor; fwd is the world space look vector */
static void sk_fog_base_color(const SkEnv *e, const float fwd[3], int renderDistance, float rain, float thunder,
    float out[3])
{
    float fog[3], sky[3], mix, skyFogEnd, f;

    memcpy(fog, e->fogColor, sizeof(fog));
    if (renderDistance >= 4) {
        float sunAngle = e->sunAngle * SK_DEG2RAD;
        float sunX = sk_sin(sunAngle) > 0.0f ? -1.0f : 1.0f;
        float look = fwd[0] * sunX + fwd[1] * 0.0f + fwd[2] * 0.0f;

        if (look > 0.0f && e->sunrise[3] > 0.0f) sk_lerp3(look * e->sunrise[3], fog, e->sunrise, fog);
    }
    memcpy(sky, e->skyColor, sizeof(sky));
    if (rain > 0.0f) {
        float rm = 1.0f - rain * 0.5f, bm = 1.0f - rain * 0.4f;

        sky[0] = sk_clampf(sky[0] * rm, 0.0f, 1.0f); sky[1] = sk_clampf(sky[1] * rm, 0.0f, 1.0f);
        sky[2] = sk_clampf(sky[2] * bm, 0.0f, 1.0f);
    }
    if (thunder > 0.0f) {
        float tm = 1.0f - thunder * 0.5f;

        sky[0] = sk_clampf(sky[0] * tm, 0.0f, 1.0f); sky[1] = sk_clampf(sky[1] * tm, 0.0f, 1.0f);
        sky[2] = sk_clampf(sky[2] * tm, 0.0f, 1.0f);
    }
    skyFogEnd = e->skyFogEnd / 16.0f;
    if ((float)renderDistance < skyFogEnd) skyFogEnd = (float)renderDistance;
    f = sk_clamped_lerp(skyFogEnd / 32.0f, 0.25f, 1.0f);
    mix = 1.0f - (float)pow((double)f, 0.25);
    sk_lerp3(mix, fog, sky, out);
}

/* FogRenderer.computeFogColor after the base colour: void darkness, boss darkening, brightening */
static void sk_fog_finish(float rgb[3], int fogIsLavaOrSnow, float voidDarkness, float darkenWorld, float brighten)
{
    if (voidDarkness > 0.0f && !fogIsLavaOrSnow) {
        float b = (1.0f - voidDarkness) * (1.0f - voidDarkness);

        rgb[0] *= b; rgb[1] *= b; rgb[2] *= b;
    }
    if (darkenWorld > 0.0f) {
        rgb[0] = sk_lerp(darkenWorld, rgb[0], rgb[0] * 0.7f);
        rgb[1] = sk_lerp(darkenWorld, rgb[1], rgb[1] * 0.6f);
        rgb[2] = sk_lerp(darkenWorld, rgb[2], rgb[2] * 0.6f);
    }
    if (rgb[0] != 0.0f && rgb[1] != 0.0f && rgb[2] != 0.0f) {
        float mx = rgb[0] > rgb[1] ? rgb[0] : rgb[1], s;

        if (rgb[2] > mx) mx = rgb[2];
        s = 1.0f / mx;
        rgb[0] = sk_lerp(brighten, rgb[0], rgb[0] * s);
        rgb[1] = sk_lerp(brighten, rgb[1], rgb[1] * s);
        rgb[2] = sk_lerp(brighten, rgb[2], rgb[2] * s);
    }
}

/* LocalPlayer.getWaterVision (the eye is in water) */
static float sk_water_vision(int eyeInWater, int waterVisionTime)
{
    float a, b;

    if (!eyeInWater) return 0.0f;
    if (waterVisionTime >= 600) return 1.0f;
    a = sk_clampf((float)waterVisionTime / 100.0f, 0.0f, 1.0f);
    b = waterVisionTime < 100 ? 0.0f : sk_clampf(((float)waterVisionTime - 100.0f) / 500.0f, 0.0f, 1.0f);
    return a * 0.6f + b * 0.39999998f;
}

/* FogRenderer.setupFog for the atmosphere or the water; rainFogMultiplier is the smoothed state of
 * AtmosphericFogEnvironment.updateRainFogState */
static void sk_fog_setup(const SkEnv *e, int inWater, float waterVision, float rainFogMultiplier, int renderDistanceChunks,
    SkFog *f)
{
    float rd = (float)(renderDistanceChunks * 16), span;

    if (inWater) {
        f->envStart = e->waterFogStart;
        f->envEnd = e->waterFogEnd * (waterVision > 0.25f ? waterVision : 0.25f);
        f->skyEnd = f->envEnd;
        f->cloudEnd = f->envEnd;
    } else {
        float minRain;

        f->envStart = e->fogStart + -160.0f * rainFogMultiplier;
        f->envEnd = e->fogEnd;
        minRain = f->envEnd < 96.0f ? f->envEnd : 96.0f;
        f->envEnd = f->envEnd + -256.0f * rainFogMultiplier;
        if (f->envEnd < minRain) f->envEnd = minRain;
        f->skyEnd = rd < e->skyFogEnd ? rd : e->skyFogEnd;
        {
            float cr = (float)(128 * 16);

            f->cloudEnd = cr < e->cloudFogEnd ? cr : e->cloudFogEnd;
        }
    }
    span = sk_clampf(rd / 10.0f, 4.0f, 64.0f);
    f->rdStart = rd - span;
    f->rdEnd = rd;
}

/* fog.glsl */
static float sk_linear_fog(float d, float start, float end)
{
    if (d <= start) return 0.0f;
    if (d >= end) return 1.0f;
    return (d - start) / (end - start);
}

/* ---- the sky geometry (SkyRenderer) ---- */

typedef struct { float p[3]; float uv[2]; float c[4]; } SkVert;

#define SK_STAR_COUNT 1500
#define SK_STAR_VERTS (SK_STAR_COUNT * 6)

/* the sky disc: TRIANGLE_FAN of buildSkyDisc as triangles (8 of them) */
static int sk_build_disc(SkVert *out, float yy)
{
    float x = (yy > 0.0f ? 1.0f : (yy < 0.0f ? -1.0f : 0.0f)) * 512.0f;
    float ring[9][3];
    int i, n = 0;

    for (i = -180; i <= 180; i += 45) {
        int k = (i + 180) / 45;
        float a = (float)i * 0.017453292f;

        ring[k][0] = x * hh_cos(a); ring[k][1] = yy; ring[k][2] = 512.0f * hh_sin(a);
    }
    for (i = 0; i < 8; i++) {
        memset(&out[n], 0, sizeof(SkVert) * 3);
        out[n].p[1] = yy;
        memcpy(out[n + 1].p, ring[i], sizeof(float) * 3);
        memcpy(out[n + 2].p, ring[i + 1], sizeof(float) * 3);
        out[n].c[0] = out[n].c[1] = out[n].c[2] = out[n].c[3] = 1.0f;
        out[n + 1].c[0] = out[n + 1].c[1] = out[n + 1].c[2] = out[n + 1].c[3] = 1.0f;
        out[n + 2].c[0] = out[n + 2].c[1] = out[n + 2].c[2] = out[n + 2].c[3] = 1.0f;
        n += 3;
    }
    return n;
}

/* buildSunriseFan: center white, 17 ring vertices white with alpha 0 (a fan of 16 triangles) */
static int sk_build_sunrise(SkVert *out)
{
    float ring[17][3];
    int i, n = 0;

    for (i = 0; i <= 16; i++) {
        float angle = (float)i * 6.2831855f / 16.0f, s = hh_sin(angle), c = hh_cos(angle);

        ring[i][0] = s * 120.0f; ring[i][1] = c * 120.0f; ring[i][2] = -c * 40.0f;
    }
    for (i = 0; i < 16; i++) {
        int k;

        memset(&out[n], 0, sizeof(SkVert) * 3);
        out[n].p[1] = 100.0f;
        memcpy(out[n + 1].p, ring[i], sizeof(float) * 3);
        memcpy(out[n + 2].p, ring[i + 1], sizeof(float) * 3);
        for (k = 0; k < 3; k++) { out[n + k].c[0] = out[n + k].c[1] = out[n + k].c[2] = 1.0f; }
        out[n].c[3] = 1.0f; out[n + 1].c[3] = 0.0f; out[n + 2].c[3] = 0.0f;
        n += 3;
    }
    return n;
}

/* buildCelestialQuad (sun) and buildMoonPhases (the moon textures are flipped): 6 vertices */
static void sk_build_quad(SkVert *out, int moon)
{
    static const float cx[4] = {-1, 1, 1, -1}, cz[4] = {-1, -1, 1, 1};
    float uv[4][2];
    int i;
    static const int tri[6] = {0, 1, 2, 0, 2, 3};

    if (!moon) {
        uv[0][0] = 0; uv[0][1] = 0; uv[1][0] = 1; uv[1][1] = 0; uv[2][0] = 1; uv[2][1] = 1; uv[3][0] = 0; uv[3][1] = 1;
    } else {
        uv[0][0] = 1; uv[0][1] = 1; uv[1][0] = 0; uv[1][1] = 1; uv[2][0] = 0; uv[2][1] = 0; uv[3][0] = 1; uv[3][1] = 0;
    }
    for (i = 0; i < 6; i++) {
        int k = tri[i];

        memset(&out[i], 0, sizeof(SkVert));
        out[i].p[0] = cx[k]; out[i].p[2] = cz[k];
        out[i].uv[0] = uv[k][0]; out[i].uv[1] = uv[k][1];
        out[i].c[0] = out[i].c[1] = out[i].c[2] = out[i].c[3] = 1.0f;
    }
}

/* buildStars: RandomSource.createThreadLocalInstance(10842L), 1500 candidate stars, each a square
 * facing the origin turned by a random roll; returns the number of vertices (6 per star) */
static int sk_build_stars(SkVert *out)
{
    uint64_t seed = (10842ULL ^ 25214903917ULL) & 281474976710655ULL;
    int i, n = 0;
    #define SK_NEXT(bits) (seed = (seed * 25214903917ULL + 11ULL) & 281474976710655ULL, (int32_t)(seed >> (48 - (bits))))
    for (i = 0; i < SK_STAR_COUNT; i++) {
        float x = (float)SK_NEXT(24) * 5.9604645E-8f * 2.0f - 1.0f;
        float y = (float)SK_NEXT(24) * 5.9604645E-8f * 2.0f - 1.0f;
        float z = (float)SK_NEXT(24) * 5.9604645E-8f * 2.0f - 1.0f;
        float size = 0.15f + (float)SK_NEXT(24) * 5.9604645E-8f * 0.1f;
        float len2 = x * x + y * y + z * z;

        if (len2 <= 0.010000001f || len2 >= 1.0f) continue;
        {
            int32_t up = SK_NEXT(26), lo = SK_NEXT(27);
            int64_t comb = ((int64_t)up << 27) + lo;
            double rnd = (double)((float)comb * 1.110223E-16f);
            float zrot = (float)(rnd * (double)3.14159274f * 2.0), len = sqrtf(len2), c[3], dir[3], left[3], upn[3], il;
            float cz_ = cosf(-zrot), sz_ = sinf(-zrot);
            float ax[3], ay[3], q[4][2] = {{size, -size}, {size, size}, {-size, size}, {-size, -size}};
            int k, a;
            static const int tri[6] = {0, 1, 2, 0, 2, 3};
            float pos[4][3];

            c[0] = x / len * 100.0f; c[1] = y / len * 100.0f; c[2] = z / len * 100.0f;
            /* Matrix3f.rotateTowards(-center, up) then rotateZ(-roll) */
            dir[0] = -c[0]; dir[1] = -c[1]; dir[2] = -c[2];
            il = 1.0f / sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            dir[0] *= il; dir[1] *= il; dir[2] *= il;
            /* left = up x dir with up = (0, 1, 0) */
            left[0] = dir[2];
            left[1] = 0.0f * dir[0] - 0.0f * dir[2];
            left[2] = 0.0f * dir[1] - 1.0f * dir[0];
            il = 1.0f / sqrtf(left[0] * left[0] + left[1] * left[1] + left[2] * left[2]);
            left[0] *= il; left[1] *= il; left[2] *= il;
            upn[0] = dir[1] * left[2] - dir[2] * left[1];
            upn[1] = dir[2] * left[0] - dir[0] * left[2];
            upn[2] = dir[0] * left[1] - dir[1] * left[0];
            for (a = 0; a < 3; a++) {
                ax[a] = left[a] * cz_ + upn[a] * sz_;        /* R * Rz(-roll) column 0 */
                ay[a] = -left[a] * sz_ + upn[a] * cz_;       /* column 1 */
            }
            for (k = 0; k < 4; k++) {
                for (a = 0; a < 3; a++) pos[k][a] = q[k][0] * ax[a] + q[k][1] * ay[a] + c[a];
            }
            for (k = 0; k < 6; k++) {
                memset(&out[n], 0, sizeof(SkVert));
                memcpy(out[n].p, pos[tri[k]], sizeof(float) * 3);
                out[n].c[0] = out[n].c[1] = out[n].c[2] = out[n].c[3] = 1.0f;
                n++;
            }
        }
    }
    #undef SK_NEXT
    return n;
}

/* ---- clouds (CloudRenderer) ---- */

#define SK_CLOUD_CELL 12.0f
enum { SK_CLOUD_ABOVE, SK_CLOUD_INSIDE, SK_CLOUD_BELOW };

typedef struct {
    uint8_t *solid;                 /* width * height: 1 = a cloud cell (alpha >= 10) */
    int width, height;
} SkCloudTex;

typedef struct { float p[3]; uint8_t c[4]; } SkCloudVert;

/* CloudRenderer.buildMesh: appends quads (4 vertices each, in cell units relative to the centre
 * cell) to *out; returns the quad count. extrude = fancy clouds. */
static const int32_t SK_PACKED_X = 0xF03CC3, SK_PACKED_Y = 0x6666F0, SK_PACKED_Z = 0xC3F066;

static void sk_cloud_face(SkCloudVert *out, int relx, int relz, int direction, int inside, int useTop)
{
    static const float face_shade[6] = {0.7f, 1.0f, 0.8f, 0.8f, 0.9f, 0.9f};
    float shade = useTop ? 1.0f : face_shade[direction];
    uint8_t g = (uint8_t)(shade * 255.0f + 0.5f);
    int q;

    for (q = 0; q < 4; q++) {
        int idx = direction * 4 + (inside ? 3 - q : q);

        out[q].p[0] = (float)((SK_PACKED_X >> idx) & 1) + (float)relx;
        out[q].p[1] = (float)((SK_PACKED_Y >> idx) & 1);
        out[q].p[2] = (float)((SK_PACKED_Z >> idx) & 1) + (float)relz;
        out[q].c[0] = out[q].c[1] = out[q].c[2] = g;
        out[q].c[3] = 255;
    }
}

static size_t sk_cloud_mesh(const SkCloudTex *tex, int relativePos, int centerX, int centerZ, int extrude,
    int radiusCells, SkCloudVert *out, size_t cap)
{
    size_t nq = 0;
    int ring, rx;

    if (tex == NULL || tex->solid == NULL) return 0;
    for (ring = 0; ring <= 2 * radiusCells; ring++) {
        for (rx = -ring; rx <= ring; rx++) {
            int rz = ring - (rx < 0 ? -rx : rx), pass;

            if (rz < 0 || rz > radiusCells || rx * rx + rz * rz > radiusCells * radiusCells) continue;
            for (pass = 0; pass < 2; pass++) {
                int z = pass == 0 ? -rz : rz, ix, iy, d;
                int north, east, south, west;

                if (pass == 0 && rz == 0) continue;
                ix = ((centerX + rx) % tex->width + tex->width) % tex->width;
                iy = ((centerZ + z) % tex->height + tex->height) % tex->height;
                if (!tex->solid[ix + iy * tex->width]) continue;
                if (!extrude) {
                    if (nq + 1 > cap) return nq;
                    sk_cloud_face(out + nq * 4U, rx, z, 0, 0, 1);
                    nq++;
                    continue;
                }
                /* the neighbours: the vanilla code wraps x + 1 with the texture height (a square texture) */
                north = !tex->solid[ix + (((iy - 1) % tex->height + tex->height) % tex->height) * tex->width];
                east = !tex->solid[((ix + 1) % tex->height) + iy * tex->width];
                south = !tex->solid[ix + ((iy + 1) % tex->height) * tex->width];
                west = !tex->solid[(((ix - 1) % tex->height + tex->height) % tex->height) + iy * tex->width];
                if (nq + 14 > cap) return nq;
                if (relativePos != SK_CLOUD_BELOW) { sk_cloud_face(out + nq * 4U, rx, z, 1, 0, 0); nq++; }
                if (relativePos != SK_CLOUD_ABOVE) { sk_cloud_face(out + nq * 4U, rx, z, 0, 0, 0); nq++; }
                if (north && z > 0) { sk_cloud_face(out + nq * 4U, rx, z, 2, 0, 0); nq++; }
                if (south && z < 0) { sk_cloud_face(out + nq * 4U, rx, z, 3, 0, 0); nq++; }
                if (west && rx > 0) { sk_cloud_face(out + nq * 4U, rx, z, 4, 0, 0); nq++; }
                if (east && rx < 0) { sk_cloud_face(out + nq * 4U, rx, z, 5, 0, 0); nq++; }
                if (abs(rx) <= 1 && abs(z) <= 1) {
                    for (d = 0; d < 6; d++) { sk_cloud_face(out + nq * 4U, rx, z, d, 1, 0); nq++; }
                }
            }
        }
    }
    return nq;
}

/* ===== SKY END ===== */

/* ===== ENTITY MODELS BEGIN ===== */
/* The models of the living entities of 26.3, data driven: the LayerDefinitions (part tree, pose, cubes with
 * texture offset, grow, mirror, texture scale) are tables extracted from the real classes by
 * tools/entity_model_oracle (ExtractLayers -> schema/derived/777-entity-models.json ->
 * tools/entity_model_gen.py between the EM_GENERATED markers), a few setupAnim functions are ported by hand, and
 * LivingEntityRenderer's transform stack, the body/head turn of a Mob and the layers of the renderers are code.
 * Pure C like the PLAYER MODEL region above (it reuses its Mth and humanoid code); tests/high_entity_test.c
 * compares geometry and setupAnim poses with tools/entity_model_oracle's fixture. */

typedef struct {
    float u, v, x, y, z, w, h, d, gx, gy, gz;
    int mirror;
    float tsu, tsv;
    int faces;                   /* bit per Direction ordinal: DOWN UP NORTH SOUTH WEST EAST */
} EmCube;

typedef struct {
    const char *name;
    int parent, cube0, ncubes;   /* parent: index in EM_PARTS, -1 for the root of a layer */
    float pose[9];               /* x y z xRot yRot zRot xScale yScale zScale */
} EmPart;

typedef struct {
    const char *name;
    int texw, texh, part0, nparts;
} EmLayer;

/* a keyframe of an AnimationChannel: time (s), the pre and post target vectors, interpolation (1 catmullrom, 0 linear) */
typedef struct {
    float t, pre[3], post[3];
    int catmull;
} EmKey;

typedef struct {
    const char *bone;
    int target, key0, nkeys;     /* 0 position, 1 rotation, 2 scale */
} EmChan;

typedef struct {
    const char *name;
    float length;
    int looping, chan0, nchans;
} EmKfAnim;

/* EM_GENERATED_BEGIN */
/* 150 layers, 1370 parts, 980 cubes: generated by tools/entity_model_gen.py */
static const EmCube EM_CUBES[] = {
    {28.0f, 8.0f, -5.0f, -10.0f, -7.0f, 10.0f, 16.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -8.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, 0.0f, -9.0f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.5f, -3.0f, -4.5f, 7.0f, 6.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 15.0f, -3.5f, -5.0f, -5.0f, 7.0f, 6.0f, 6.0f, 0.025f, 0.025f, 0.025f, 0, 1.0f, 1.0f, 63},
    {6.0f, 27.0f, -1.5f, -1.975f, -6.0f, 3.0f, 2.0f, 1.0f, 0.015f, 0.015f, 0.015f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 4.0f, -1.0f, 0.0f, -1.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 4.0f, -1.0f, 0.0f, -1.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 8.0f, -5.0f, -10.0f, -7.0f, 10.0f, 16.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 32.0f, -5.0f, -10.0f, -7.0f, 10.0f, 16.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -8.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, 0.0f, -9.0f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 4.0f, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 0.0f, -2.0f, 2.0f, -8.0f, 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -6.0f, 8.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 33.0f, -3.0f, 1.0f, -7.0f, 6.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -5.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, 4.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -7.0f, -7.0f, -1.0f, 8.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -3.0f, -4.569f, -4.8333f, 6.0f, 6.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 29.0f, 3.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 29.0f, -4.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {12.0f, 29.0f, -2.0f, -1.569f, -5.8333f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 4.0f, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 0.0f, -2.0f, 2.0f, -8.0f, 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -6.0f, 8.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 33.0f, -3.0f, 1.0f, -7.0f, 6.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {27.0f, 0.0f, -8.0f, -3.0f, -5.0f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {39.0f, 0.0f, -8.0f, -5.0f, -5.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {27.0f, 0.0f, 4.0f, -3.0f, -5.0f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {39.0f, 0.0f, 6.0f, -5.0f, -5.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -7.0f, -7.0f, -1.0f, 8.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -3.0f, -4.569f, -4.8333f, 6.0f, 6.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 29.0f, 3.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 29.0f, -4.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {12.0f, 29.0f, -2.0f, -1.569f, -5.8333f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 32.0f, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {18.0f, 4.0f, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 0.0f, -2.0f, 2.0f, -8.0f, 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -6.0f, 8.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {9.0f, 33.0f, -3.0f, 1.0f, -7.0f, 6.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 32.0f, -1.5f, -3.0f, -0.5f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 40.0f, -1.5f, -4.5f, -0.5f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -7.0f, -7.0f, -1.0f, 8.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -3.0f, -4.569f, -4.8333f, 6.0f, 6.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 29.0f, 3.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 29.0f, -4.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {12.0f, 29.0f, -2.0f, -1.569f, -5.8333f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 4.0f, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 0.0f, -2.0f, 2.0f, -8.0f, 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -6.0f, 8.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 33.0f, -3.0f, 1.0f, -7.0f, 6.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -5.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, 4.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -7.0f, -7.0f, -1.0f, 8.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -3.0f, -4.569f, -4.8333f, 6.0f, 6.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 29.0f, 3.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 29.0f, -4.0f, -5.569f, -3.8333f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {12.0f, 29.0f, -2.0f, -1.569f, -5.8333f, 4.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 18.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 27.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 8.0f, -4.0f, -10.0f, -7.0f, 8.0f, 16.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -4.0f, -6.0f, 6.0f, 6.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 10.0f, -3.0f, -2.0f, -4.5f, 6.0f, 4.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.5f, -4.5f, -3.5f, 5.0f, 5.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 5.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 12.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 23.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 23.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 8.0f, -4.0f, -10.0f, -7.0f, 8.0f, 16.0f, 6.0f, 1.75f, 1.75f, 1.75f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -4.0f, -4.0f, 6.0f, 6.0f, 6.0f, 0.6f, 0.6f, 0.6f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 10.0f, -3.0f, -2.0f, -4.5f, 6.0f, 4.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.5f, -4.5f, -3.5f, 5.0f, 5.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 5.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 12.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 23.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 23.0f, -1.0f, 0.0f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 8.0f, -4.0f, -10.0f, -7.0f, 8.0f, 16.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -4.0f, -6.0f, 6.0f, 6.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -3.0f, -4.0f, -3.0f, 6.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -6.0f, -2.0f, 4.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {14.0f, 0.0f, -2.0f, -4.0f, -4.0f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {14.0f, 4.0f, -1.0f, -2.0f, -3.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 13.0f, -1.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 13.0f, 0.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -2.25f, -0.75f, 4.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {10.0f, 8.0f, -1.0f, -0.25f, -1.75f, 2.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 2.0f, -0.5f, 0.0f, 0.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 1.0f, -0.5f, 2.0f, -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 8.0f, -1.0f, 0.0f, -1.0f, 1.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 2.0f, -0.5f, 0.0f, 0.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -0.5f, 2.0f, -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {6.0f, 8.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -3.0f, -4.0f, -3.0f, 6.0f, 8.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {38.0f, 9.0f, 0.0f, 3.0f, -1.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -6.0f, -2.0f, 4.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 0.0f, -3.0f, -7.0f, -2.015f, 6.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {14.0f, 0.0f, -2.0f, -4.0f, -4.0f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {14.0f, 4.0f, -1.0f, -2.0f, -3.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 13.0f, -1.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 13.0f, 0.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 6.0f, 4.0f, 2.0f, 2.0f, 2.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -3.0f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 12.0f, -5.0f, -4.0f, -6.0f, 10.0f, 8.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 4.0f, -4.0f, -4.0f, -8.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -3.0f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 12.0f, -5.0f, -4.0f, -6.0f, 10.0f, 8.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 4.0f, -4.0f, -4.0f, -8.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -1.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 0.0f, -15.0f, -1.0f, -1.0f, 16.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, -2.5f, -1.0f, 4.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {3.0f, 3.0f, -3.0f, -6.25f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {35.0f, 3.0f, -3.0f, -6.15f, -3.0f, 6.0f, 6.0f, 6.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {28.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {36.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, -2.5f, -1.0f, 4.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {3.0f, 3.0f, -3.0f, -6.25f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {35.0f, 3.0f, -3.0f, -6.15f, -3.0f, 6.0f, 6.0f, 6.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {28.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {36.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {32.0f, 48.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 48.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.75f, 0.75f, 0.75f, 0, 1.0f, 1.0f, 63},
    {32.0f, 48.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {16.0f, 48.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, -2.5f, -1.0f, 4.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {3.0f, 3.0f, -3.0f, -6.25f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {35.0f, 3.0f, -3.0f, -6.15f, -3.0f, 6.0f, 6.0f, 6.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {28.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {36.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -2.0f, -2.5f, -1.0f, 4.0f, 5.0f, 2.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {3.0f, 3.0f, -3.0f, -6.25f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {35.0f, 3.0f, -3.0f, -6.15f, -3.0f, 6.0f, 6.0f, 6.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {28.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {36.0f, 16.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {8.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 4.0f, 2.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {16.0f, 20.0f, -4.0f, 0.0f, -3.0f, 8.0f, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -4.0f, 0.0f, -3.0f, 8.0f, 20.0f, 6.0f, 0.05f, 0.05f, 0.05f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -1.0f, -3.0f, -6.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {30.0f, 47.0f, -8.0f, -8.0f, -6.0f, 16.0f, 16.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 15.0f, -2.0f, -2.75f, -1.5f, 4.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 22.0f, -2.0f, -2.75f, -1.5f, 4.0f, 6.0f, 3.0f, 0.1f, 0.1f, 0.1f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -3.5f, 8.0f, 8.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 31.0f, -4.0f, -4.0f, -3.5f, 8.0f, 8.0f, 7.0f, 0.3f, 0.3f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 46.0f, -7.0f, -0.5f, -6.0f, 14.0f, 1.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 0.0f, -1.0f, -1.0f, -0.5f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 15.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 15.0f, -1.0f, -0.5f, -1.0f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.75f, 0.75f, 0.75f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {50.0f, 22.0f, -3.0f, -3.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 22.0f, -3.0f, -3.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 28.0f, -3.0f, -4.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 28.0f, -3.0f, -4.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 16.0f, -3.0f, -3.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 16.0f, -3.0f, -3.0f, 0.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.7f, 0.7f, 0.7f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.2f, 0.2f, 0.2f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.2f, 0.2f, 0.2f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -8.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, 4.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 38.0f, -4.0f, 2.0f, -2.0f, 8.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 20.0f, -4.0f, 0.0f, -3.0f, 8.0f, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -4.0f, 0.0f, -3.0f, 8.0f, 20.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.51f, 0.51f, 0.51f, 0, 1.0f, 1.0f, 63},
    {30.0f, 47.0f, -8.0f, -8.0f, -6.0f, 16.0f, 16.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -1.0f, -1.0f, -6.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 17.0f, -2.0f, -0.9924f, -0.9825f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {36.0f, 15.0f, -1.0f, -2.4925f, -1.8401f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 15.0f, 5.0f, -2.4925f, -1.8401f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 21.0f, -2.5f, -8.0f, -1.5f, 4.0f, 6.0f, 3.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {0.0f, 15.0f, -2.0f, -2.75f, -1.5f, 4.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -3.5f, 8.0f, 8.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 30.0f, -4.0f, -4.0f, -3.5f, 8.0f, 8.0f, 7.0f, 0.3f, 0.3f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 45.0f, -7.0f, -0.5f, -6.0f, 14.0f, 1.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 0.0f, -1.0f, 0.0f, -0.5f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -8.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, 4.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 38.0f, -4.0f, 2.0f, -2.0f, 8.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 20.0f, -4.0f, 0.0f, -3.0f, 8.0f, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -4.0f, 0.0f, -3.0f, 8.0f, 20.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 17.0f, -2.0f, -0.9924f, -0.9825f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {36.0f, 15.0f, -1.0f, -2.4925f, -1.8401f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 15.0f, 5.0f, -2.4925f, -1.8401f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 21.0f, -2.5f, -8.0f, -1.5f, 4.0f, 6.0f, 3.0f, 0.2f, 0.2f, 0.2f, 0, 1.0f, 1.0f, 63},
    {0.0f, 15.0f, -2.0f, -2.75f, -1.5f, 4.0f, 5.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 23.0f, -1.0f, -0.5f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -8.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, 4.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 38.0f, -4.0f, 2.0f, -2.0f, 8.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 20.0f, -4.0f, 0.0f, -3.0f, 8.0f, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -4.0f, 0.0f, -3.0f, 8.0f, 20.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.51f, 0.51f, 0.51f, 0, 1.0f, 1.0f, 63},
    {30.0f, 47.0f, -8.0f, -8.0f, -6.0f, 16.0f, 16.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -1.0f, -1.0f, -6.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, -2.5f, -2.5f, 0.0f, 5.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -12.0f, -2.0f, 0.0f, 16.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 0.8f, 63},
    {0.0f, 0.0f, -12.0f, -2.0f, 0.0f, 16.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 0.8f, 63},
    {0.0f, 6.0f, -0.5f, 2.0f, -0.5f, 1.0f, 25.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 0.0f, -1.5f, 0.0f, -0.5f, 3.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 3.0f, -2.5f, -3.0f, -0.5f, 1.0f, 4.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -0.5f, -4.0f, -0.5f, 1.0f, 4.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 3.0f, 1.5f, -3.0f, -0.5f, 1.0f, 4.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {15.0f, 20.0f, -4.0f, -1.0f, -4.0f, 8.0f, 2.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -3.0f, -2.0f, -3.0f, 6.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -2.0f, -2.0f, 4.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -2.0f, 0.0f, 2.0f, 4.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {11.0f, 0.0f, -1.0f, -2.0f, -3.0f, 2.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 4.0f, 0.0f, 0.0f, -1.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -2.0f, -1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 1.0f, -2.0f, 0.0f, -1.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 3.0f, 0.0f, -2.0f, 0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, -6.0f, 0.0f, -1.0f, -1.0f, 0.0f, 1.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 13.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 10.0f, 0.0f, -2.5f, 0.0f, 0.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -1.0f, -2.0f, -3.0f, 2.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-4.0f, 0.0f, -2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 13.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 10.0f, 0.0f, -2.5f, 0.0f, 0.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -1.0f, -2.0f, -3.0f, 2.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-4.0f, 0.0f, -2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 13.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 10.0f, 0.0f, -2.5f, 0.0f, 0.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.5f, -2.5f, 0.0f, 3.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -1.0f, -2.0f, -3.0f, 2.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-4.0f, 0.0f, -2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {15.0f, 20.0f, -4.0f, 0.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {15.0f, 20.0f, -4.0f, 0.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {15.0f, 20.0f, -4.0f, 0.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {9.0f, 17.0f, 0.0f, -8.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 3.0f, 0.0f, 0.0f, -1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 17.0f, 0.0f, -8.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {9.0f, 17.0f, -1.0f, -8.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -2.0f, 0.0f, -1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {5.0f, 17.0f, -1.0f, -8.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 18.0f, -4.0f, -1.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {15.0f, 17.0f, -4.0f, -1.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {14.0f, 16.0f, -4.0f, -1.0f, 0.0f, 8.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 22.0f, -2.5f, -5.0f, -2.5f, 5.0f, 5.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 20.0f, 0.0f, 0.0f, 0.0f, 5.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {17.0f, 19.0f, -2.5f, 0.0f, 0.0f, 5.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 17.0f, 0.0f, -5.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 3.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 17.0f, 0.0f, -5.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {9.0f, 17.0f, -1.0f, -5.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {5.0f, 17.0f, -1.0f, -5.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {11.0f, 17.0f, -2.5f, -1.0f, 0.0f, 5.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {19.0f, 17.0f, -2.5f, -1.0f, 0.0f, 5.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-3.0f, 0.0f, -1.5f, 0.0f, 0.0f, 3.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 27.0f, -1.5f, -2.0f, -1.5f, 3.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {28.0f, 6.0f, 0.5f, 0.0f, -1.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {25.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 6.0f, -1.5f, 0.0f, -1.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {25.0f, 0.0f, -1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -1.5f, -3.0f, 2.0f, 3.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 12.0f, 0.0f, -1.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 16.0f, -2.0f, -1.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, -6.0f, 0.0f, -1.5f, 0.0f, 0.0f, 3.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {10.0f, -5.0f, 0.0f, -3.0f, 0.0f, 0.0f, 3.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -1.5f, -3.0f, 2.0f, 3.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {2.0f, 12.0f, 0.0f, -1.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {2.0f, 16.0f, -2.0f, -1.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {22.0f, -6.0f, 0.0f, -1.5f, 0.0f, 0.0f, 3.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {10.0f, -5.0f, 0.0f, -3.0f, 0.0f, 0.0f, 3.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {0.0f, 20.0f, -1.0f, -3.0f, -3.0f, 2.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 16.0f, -2.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {21.0f, 16.0f, 0.0f, -3.0f, 0.0f, 0.0f, 6.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 11.0f, 0.0f, -4.0f, 0.0f, 0.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 20.0f, -1.0f, -3.0f, -3.0f, 2.0f, 6.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {20.0f, 21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {2.0f, 16.0f, -2.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {21.0f, 16.0f, 0.0f, -3.0f, 0.0f, 0.0f, 6.0f, 5.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {20.0f, 11.0f, 0.0f, -4.0f, 0.0f, 0.0f, 4.0f, 6.0f, 0.008f, 0.008f, 0.008f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -6.0f, -8.0f, -6.0f, 12.0f, 16.0f, 12.0f, 0.02f, 0.02f, 0.02f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -5.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -6.0f, -8.0f, -6.0f, 12.0f, 16.0f, 12.0f, 0.02f, 0.02f, 0.02f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 18.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -5.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -1.0f, -0.5f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 0.0f, -4.0f, -7.0f, 0.0f, 8.0f, 7.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {51.0f, 0.0f, -0.5f, 0.0f, 8.0f, 1.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -3.0f, -3.0f, 8.0f, 7.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 13.0f, -1.0f, 2.0f, -7.0f, 2.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 20.0f, -0.5f, -4.0f, 0.0f, 1.0f, 4.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {48.0f, 20.0f, -0.5f, -4.0f, 0.0f, 1.0f, 4.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 19.0f, -2.0f, -2.5f, 0.0f, 4.0f, 5.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {19.0f, 20.0f, -5.0f, -0.5f, 0.0f, 10.0f, 1.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -3.0f, -2.5f, -4.0f, 6.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {42.0f, 0.0f, -0.5f, -1.0f, 1.0f, 1.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -3.5f, -4.0f, 6.0f, 5.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -1.0f, -1.0f, -2.0f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {34.0f, 18.0f, -0.5f, -1.5f, -0.5f, 1.0f, 3.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 18.0f, -0.5f, -1.5f, -0.5f, 1.0f, 3.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 13.0f, -2.0f, -1.5f, 0.0f, 4.0f, 3.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 13.0f, -4.0f, -0.5f, -1.0f, 8.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {7.0f, 37.0f, -9.5f, 3.0f, -10.0f, 19.0f, 20.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {31.0f, 1.0f, -5.5f, 3.0f, -13.0f, 11.0f, 18.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {70.0f, 33.0f, -4.5f, 3.0f, -14.0f, 9.0f, 18.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {3.0f, 0.0f, -3.0f, -1.0f, -3.0f, 6.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {27.0f, 24.0f, 0.0f, 0.0f, -2.0f, 13.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 12.0f, -2.0f, 0.0f, 0.0f, 4.0f, 1.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {27.0f, 30.0f, -13.0f, 0.0f, -2.0f, 13.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 23.0f, -2.0f, 0.0f, 0.0f, 4.0f, 1.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -1.0f, -2.0f, 4.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 6.0f, -1.5f, -2.0f, -3.0f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 7.0f, 0.0f, 0.0f, -0.5f, 2.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-1.0f, 1.0f, 0.0f, 0.0f, -0.5f, 2.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 6.0f, -2.0f, 0.0f, -0.5f, 2.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-1.0f, 0.0f, -2.0f, 0.0f, -0.5f, 2.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 11.0f, -4.0f, -2.0f, -9.0f, 8.0f, 4.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {2.0f, 17.0f, 0.0f, -3.0f, -8.0f, 0.0f, 5.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 1.0f, -4.0f, -3.0f, -5.0f, 8.0f, 5.0f, 5.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {0.0f, 40.0f, -3.0f, -5.0f, 0.0f, 3.0f, 7.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {11.0f, 40.0f, 0.0f, -5.0f, 0.0f, 3.0f, 7.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {3.0f, 37.0f, -4.0f, -3.0f, 0.0f, 8.0f, 3.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {2.0f, 13.0f, -1.0f, 0.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {2.0f, 13.0f, -1.0f, 0.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {2.0f, 13.0f, -2.0f, 0.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {2.0f, 13.0f, -2.0f, 0.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {2.0f, 19.0f, 0.0f, -3.0f, 0.0f, 0.0f, 5.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -0.75f, -2.75f, 4.0f, 2.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 12.0f, 0.0f, -1.75f, -2.75f, 0.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 8.0f, -3.0f, -2.0f, -4.0f, 6.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 8.0f, 0.0f, -3.5f, 0.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 3.0f, -3.0f, -3.5f, 0.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -3.0f, -3.0f, 0.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 13.0f, 0.0f, 0.0f, -0.5f, 3.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 14.0f, 0.0f, 0.0f, -0.5f, 3.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 16.0f, -3.0f, 0.0f, -0.5f, 3.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 14.0f, 0.0f, 0.0f, -0.5f, 3.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {10.0f, 9.0f, 0.0f, -1.5f, -1.0f, 0.0f, 3.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.5f, -1.0f, 0.0f, 3.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 2.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.5f, -7.0f, -4.5f, 9.0f, 8.0f, 8.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 17.0f, -3.0f, -3.0f, -1.5f, 6.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 17.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 25.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {18.0f, 24.0f, -2.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {18.0f, 17.0f, -1.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 36.0f, -3.0f, -1.2f, -1.49f, 5.9f, 2.0f, 2.9f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 25.0f, -2.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 29.0f, -1.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 1, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.5f, -7.0f, -4.5f, 9.0f, 8.0f, 8.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 17.0f, -3.0f, -3.0f, -1.5f, 6.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 17.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 25.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {18.0f, 24.0f, -2.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {18.0f, 17.0f, -1.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 36.0f, -3.0f, -1.2f, -1.49f, 5.9f, 2.0f, 2.9f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 25.0f, -2.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 29.0f, -1.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 1, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.5f, -7.0f, -4.5f, 9.0f, 8.0f, 8.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 17.0f, -3.0f, -3.0f, -1.5f, 6.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 17.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {30.0f, 25.0f, -1.0f, 0.0f, -1.53f, 2.0f, 5.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {18.0f, 24.0f, -2.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {18.0f, 17.0f, -1.0f, -0.2f, -2.0f, 3.0f, 4.0f, 3.0f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 36.0f, -3.0f, -1.2f, -1.49f, 5.9f, 2.0f, 2.9f, -0.2f, 0.20000002f, 0.20000002f, 0, 1.0f, 1.0f, 63},
    {0.0f, 25.0f, -2.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 0, 1.0f, 1.0f, 63},
    {0.0f, 29.0f, -1.0f, 2.9f, -2.0f, 3.0f, 1.0f, 3.0f, -0.1f, 0.5f, 0.3f, 1, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 1.5f, 1.5f, 1.5f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -1.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 16.0f, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.4f, 0.4f, 0.4f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 1, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.9f, 0.9f, 0.9f, 0, 1.0f, 1.0f, 63},
    {0.0f, 40.0f, -9.0f, -2.0f, -6.0f, 18.0f, 12.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 70.0f, -4.5f, 10.0f, -3.0f, 9.0f, 5.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -12.0f, -5.5f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -1.0f, -5.0f, -7.5f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {60.0f, 58.0f, 9.0f, -2.5f, -3.0f, 4.0f, 30.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {60.0f, 0.0f, -3.5f, -3.0f, -3.0f, 6.0f, 16.0f, 5.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {60.0f, 21.0f, -13.0f, -2.5f, -3.0f, 4.0f, 30.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {37.0f, 0.0f, -3.5f, -3.0f, -3.0f, 6.0f, 16.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -1.0f, 0.0f, -1.0f, 12.0f, 2.0f, 2.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 36.0f, -6.0f, -12.0f, -6.0f, 12.0f, 12.0f, 12.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -1.0f, 0.0f, -1.0f, 12.0f, 2.0f, 2.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -5.0f, -10.0f, -5.0f, 10.0f, 10.0f, 10.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -8.0f, -8.0f, -8.0f, 16.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 13.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 11.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 11.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 10.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 12.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -5.0f, 0.0f, -1.5f, 10.0f, 8.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 11.0f, -3.0f, 0.0f, -1.5f, 6.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 18.0f, -3.0f, 0.0f, -1.5f, 6.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.5f, 0.0f, -1.0f, 3.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 4.0f, -2.0f, 0.0f, -1.0f, 4.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -3.0f, 0.0f, -1.5f, 6.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -1.5f, 0.0f, -1.5f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -1.0f, 0.0f, -1.5f, 2.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {11.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {13.0f, 4.0f, -0.5f, 0.0f, -1.0f, 1.0f, 1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, 0.0f, -1.0f, 4.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 5.0f, -3.0f, 0.0f, -2.5f, 6.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 14.0f, -1.5f, 0.0f, -0.5f, 3.0f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -0.5f, 0.0f, -0.5f, 1.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 8.0f, -3.0f, -2.0f, -8.0f, 5.0f, 3.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -2.0f, -5.0f, 7.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 12.0f, 0.0f, 0.0f, 0.0f, 6.0f, 2.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 24.0f, 0.0f, 0.0f, 0.0f, 13.0f, 1.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {23.0f, 12.0f, -6.0f, 0.0f, 0.0f, 6.0f, 2.0f, 9.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {16.0f, 24.0f, -13.0f, 0.0f, 0.0f, 13.0f, 1.0f, 9.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {3.0f, 20.0f, -2.0f, 0.0f, 0.0f, 3.0f, 2.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {4.0f, 29.0f, -1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 19.0f, -5.0f, -13.0f, -7.0f, 14.0f, 14.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {39.0f, 0.0f, -4.0f, -25.0f, -7.0f, 12.0f, 12.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.5f, -3.0f, -3.0f, 7.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 44.0f, -2.5f, 1.0f, -6.0f, 5.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, -4.5f, -4.0f, -1.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, 2.5f, -4.0f, -1.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {50.0f, 40.0f, -2.0f, 0.0f, -2.0f, 4.0f, 10.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 40.0f, -2.0f, 0.0f, -2.0f, 4.0f, 10.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {50.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -4.0f, -3.5f, -6.0f, 8.0f, 7.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -2.625f, -4.25f, 6.0f, 5.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 3.0f, -2.0f, 0.375f, -6.25f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -4.0f, -3.625f, -2.75f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {26.0f, 0.0f, 2.0f, -3.625f, -2.75f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 28.0f, -1.5f, -0.5f, -1.5f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 34.0f, -1.5f, -0.5f, -1.5f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, -1.5f, -0.5f, -1.5f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 34.0f, -1.5f, -0.5f, -1.5f, 3.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 1.0f, -8.0f, -7.0f, -13.0f, 16.0f, 14.0f, 26.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {90.0f, 33.0f, 0.0f, 0.0f, -9.0f, 0.0f, 10.0f, 19.0f, 0.001f, 0.001f, 0.001f, 0, 1.0f, 1.0f, 63},
    {61.0f, 1.0f, -7.0f, -3.0f, -19.0f, 14.0f, 6.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 6.0f, 0.0f, -1.0f, -2.0f, 6.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 13.0f, -1.0f, -11.0f, -1.0f, 2.0f, 11.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {1.0f, 1.0f, -6.0f, -1.0f, -2.0f, 6.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {10.0f, 13.0f, -1.0f, -11.0f, -1.0f, 2.0f, 11.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {41.0f, 42.0f, -3.0f, 0.0f, -3.0f, 6.0f, 14.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 45.0f, -2.5f, 0.0f, -2.5f, 5.0f, 11.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {66.0f, 42.0f, -3.0f, 0.0f, -3.0f, 6.0f, 14.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {21.0f, 45.0f, -2.5f, 0.0f, -2.5f, 5.0f, 11.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -4.0f, -14.0f, -7.0f, 8.0f, 8.0f, 14.0f, 0.02f, 0.02f, 0.02f, 0, 1.0f, 1.0f, 63},
    {24.0f, 39.0f, 0.0f, -18.0f, -8.0f, 0.0f, 6.0f, 11.0f, 0.02f, 0.02f, 0.02f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -5.0f, -2.2605f, -10.547f, 10.0f, 4.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 29.0f, -7.0f, -4.0981f, -8.4879f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 29.0f, 5.0f, -4.0981f, -8.4879f, 2.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -0.9f, -0.5f, -2.0f, 6.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {32.0f, 5.0f, -5.1f, -0.5f, -2.0f, 6.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 38.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 47.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 47.0f, -1.5f, 0.0f, -1.5f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, -8.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 22.0f, 4.0f, -2.0f, -2.0f, 4.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {40.0f, 38.0f, -4.0f, 2.0f, -2.0f, 8.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 20.0f, -4.0f, 0.0f, -3.0f, 8.0f, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 38.0f, -4.0f, 0.0f, -3.0f, 8.0f, 20.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -10.0f, -4.0f, 8.0f, 10.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 64.0f, 0.0f, 0.0f, 0.0f, 10.0f, 2.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 76.0f, 0.0f, 0.0f, 0.0f, 7.0f, 4.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 87.0f, 0.0f, 0.0f, 0.0f, 4.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 95.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 1.0f, 0.25f, 0.25f, 0.25f, 0, 1.0f, 1.0f, 63},
    {30.0f, 47.0f, -8.0f, -8.0f, -6.0f, 16.0f, 16.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 0.0f, -1.0f, -1.0f, -6.0f, 2.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 0.0f, 3.0f, -6.75f, 1.0f, 1.0f, 1.0f, -0.25f, -0.25f, -0.25f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {18.0f, 14.0f, -3.0f, -2.0f, -3.0f, 6.0f, 9.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -2.0f, -3.0f, -2.0f, 6.0f, 6.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 14.0f, -2.0f, -5.0f, 0.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 14.0f, 2.0f, -5.0f, 0.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 10.0f, -0.5f, -0.001f, -5.0f, 3.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, 0.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, 0.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, 0.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, 0.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {9.0f, 18.0f, 0.0f, 0.0f, -1.0f, 2.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {21.0f, 0.0f, -3.0f, -3.0f, -3.0f, 8.0f, 6.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -3.0f, -2.0f, -4.0f, 6.0f, 4.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 12.0f, -2.99f, -3.25f, -3.0f, 6.0f, 5.0f, 5.0f, 0.025f, 0.025f, 0.025f, 0, 1.0f, 1.0f, 63},
    {17.0f, 12.0f, -1.5f, -0.24f, -5.0f, 3.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 5.0f, -1.0f, -1.0f, -0.5f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 5.0f, -1.0f, -1.0f, -0.5f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 22.0f, -1.0f, 0.0f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, -1.0f, 0.0f, -1.0f, 2.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {22.0f, 16.0f, -1.0f, -5.7f, -1.0f, 2.0f, 6.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 16.0f, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, -0.5f, -0.5f, -0.5f, 0, 1.0f, 1.0f, 63},
    {56.0f, 0.0f, -1.0f, -2.0f, -1.0f, 2.0f, 30.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {56.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 30.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {56.0f, 0.0f, -1.0f, -2.0f, -1.0f, 2.0f, 30.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {56.0f, 0.0f, -1.0f, 0.0f, -1.0f, 2.0f, 30.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -3.0f, 17.0f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 4.0f, 1.25f, 18.0f, -3.5f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 8.0f, 0.0f, 21.0f, -3.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -3.25f, 18.0f, -3.5f, 2.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, 16.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, 16.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 9.0f, -4.0f, 17.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 18.0f, -4.0f, 18.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 27.0f, -4.0f, 19.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, 20.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 9.0f, -4.0f, 21.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 18.0f, -4.0f, 22.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 27.0f, -4.0f, 23.0f, -4.0f, 8.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 40.0f, -2.0f, 18.0f, -2.0f, 4.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -4.0f, -4.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 3.0f, 10.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 1.5f, 0.5f, 11.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 4.0f, 0.5f, 11.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 6.5f, 0.5f, 11.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -4.0f, -4.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -10.0f, 3.9f, -0.5f, 20.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {12.0f, 22.0f, 0.0f, 0.0f, 0.0f, 3.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -4.0f, -4.0f, 6.0f, 6.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 3.0f, 10.0f, 3.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 1.5f, 0.5f, 11.0f, 2.0f, 2.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 4.0f, 0.5f, 11.0f, 2.0f, 2.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {24.0f, 22.0f, -4.0f, 6.5f, 0.5f, 11.0f, 2.0f, 2.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -4.0f, -4.0f, 6.0f, 6.0f, 6.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -10.0f, 3.9f, -0.5f, 20.0f, 3.0f, 3.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {12.0f, 22.0f, 0.0f, 0.0f, 0.0f, 3.0f, 6.0f, 3.0f, 0.5f, 0.5f, 0.5f, 0, 1.0f, 1.0f, 63},
    {0.0f, 35.0f, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -12.0f, -16.0f, -16.0f, 24.0f, 24.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {220.0f, 53.0f, -1.0f, -22.0f, -10.0f, 2.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {220.0f, 53.0f, -1.0f, -22.0f, 10.0f, 2.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {220.0f, 53.0f, -1.0f, -22.0f, 30.0f, 2.0f, 6.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 104.0f, -4.0f, -4.0f, -4.0f, 8.0f, 24.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {226.0f, 138.0f, -3.0f, -1.0f, -3.0f, 6.0f, 24.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {144.0f, 104.0f, -4.0f, 0.0f, -12.0f, 8.0f, 4.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -8.0f, -4.0f, -8.0f, 16.0f, 32.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {196.0f, 0.0f, -6.0f, -2.0f, 0.0f, 12.0f, 32.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 0.0f, -9.0f, 0.0f, -20.0f, 18.0f, 6.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 88.0f, 0.0f, -4.0f, -4.0f, 56.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {-56.0f, 88.0f, 0.0f, 0.0f, 2.0f, 56.0f, 0.0f, 56.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {112.0f, 136.0f, 0.0f, -2.0f, -2.0f, 56.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {-56.0f, 144.0f, 0.0f, 0.0f, 2.0f, 56.0f, 0.0f, 56.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {112.0f, 104.0f, -4.0f, -4.0f, -4.0f, 8.0f, 24.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {226.0f, 138.0f, -3.0f, -1.0f, -3.0f, 6.0f, 24.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {144.0f, 104.0f, -4.0f, 0.0f, -12.0f, 8.0f, 4.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -8.0f, -4.0f, -8.0f, 16.0f, 32.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {196.0f, 0.0f, -6.0f, -2.0f, 0.0f, 12.0f, 32.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 0.0f, -9.0f, 0.0f, -20.0f, 18.0f, 6.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 88.0f, -56.0f, -4.0f, -4.0f, 56.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-56.0f, 88.0f, -56.0f, 0.0f, 2.0f, 56.0f, 0.0f, 56.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 136.0f, -56.0f, -2.0f, -2.0f, 56.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {-56.0f, 144.0f, -56.0f, 0.0f, 2.0f, 56.0f, 0.0f, 56.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {176.0f, 44.0f, -6.0f, -1.0f, -24.0f, 12.0f, 5.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {112.0f, 30.0f, -8.0f, -8.0f, -10.0f, 16.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -5.0f, -12.0f, -4.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {112.0f, 0.0f, -5.0f, -3.0f, -22.0f, 2.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, 3.0f, -12.0f, -4.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {112.0f, 0.0f, 3.0f, -3.0f, -22.0f, 2.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {176.0f, 65.0f, -6.0f, 0.0f, -16.0f, 12.0f, 4.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {192.0f, 104.0f, -5.0f, -5.0f, -5.0f, 10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {48.0f, 0.0f, -1.0f, -9.0f, -3.0f, 2.0f, 4.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -6.0f, 10.0f, -8.0f, 12.0f, 12.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, -8.0f, 10.0f, -6.0f, 2.0f, 12.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, 6.0f, 10.0f, -6.0f, 2.0f, 12.0f, 12.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {16.0f, 40.0f, -6.0f, 8.0f, -6.0f, 12.0f, 2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 40.0f, -6.0f, 22.0f, -6.0f, 12.0f, 2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 0.0f, -1.0f, 15.0f, 0.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 0.0f, -2.0f, 14.0f, 7.0f, 4.0f, 4.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 54.0f, 0.0f, 14.0f, 0.0f, 3.0f, 3.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {41.0f, 32.0f, 0.0f, 14.0f, 0.0f, 2.0f, 2.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {25.0f, 19.0f, 1.0f, 10.5f, 3.0f, 1.0f, 9.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -6.0f, 10.0f, -8.0f, 12.0f, 12.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, -8.0f, 10.0f, -6.0f, 2.0f, 12.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, 6.0f, 10.0f, -6.0f, 2.0f, 12.0f, 12.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {16.0f, 40.0f, -6.0f, 8.0f, -6.0f, 12.0f, 2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {16.0f, 40.0f, -6.0f, 22.0f, -6.0f, 12.0f, 2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {8.0f, 0.0f, -1.0f, 15.0f, 0.0f, 2.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -1.0f, -4.5f, -1.0f, 2.0f, 9.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {40.0f, 0.0f, -2.0f, 14.0f, 7.0f, 4.0f, 4.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 54.0f, 0.0f, 14.0f, 0.0f, 3.0f, 3.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {41.0f, 32.0f, 0.0f, 14.0f, 0.0f, 2.0f, 2.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {25.0f, 19.0f, 1.0f, 10.5f, 3.0f, 1.0f, 9.0f, 9.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -9.0f, -13.0f, -4.0f, 18.0f, 21.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 32.0f, -8.0f, -16.0f, -5.0f, 16.0f, 16.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {58.0f, 0.0f, 0.0f, -13.0f, 0.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 32.0f, -16.0f, -13.0f, 0.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 58.0f, -4.0f, 0.0f, -4.0f, 8.0f, 28.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {90.0f, 11.0f, -7.0f, -11.0f, -0.1f, 9.0f, 21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 1.0f, 63},
    {44.0f, 50.0f, -4.0f, 0.0f, -4.0f, 8.0f, 28.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {90.0f, 11.0f, -2.0f, -11.0f, -0.1f, 9.0f, 21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 76.0f, -2.9f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 48.0f, -3.1f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 32.0f, -8.0f, -16.0f, -5.0f, 16.0f, 16.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 58.0f, -4.0f, 0.0f, -4.0f, 8.0f, 28.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {44.0f, 50.0f, -4.0f, 0.0f, -4.0f, 8.0f, 28.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 76.0f, -2.9f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 48.0f, -3.1f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -9.0f, -13.0f, -4.0f, 18.0f, 21.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 76.0f, -2.9f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {76.0f, 48.0f, -3.1f, 0.0f, -3.0f, 6.0f, 13.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {58.0f, 0.0f, 0.0f, -13.0f, 0.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {52.0f, 32.0f, -16.0f, -13.0f, 0.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -9.0f, -13.0f, -4.0f, 18.0f, 21.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, -8.0f, -8.0f, -8.0f, 16.0f, 8.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 52.0f, -3.0f, 0.0f, -3.0f, 6.0f, 6.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -8.0f, -16.0f, -8.0f, 16.0f, 12.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 28.0f, -8.0f, -8.0f, -8.0f, 16.0f, 8.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -8.0f, -16.0f, -8.0f, 16.0f, 12.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 16.0f, -6.0f, 0.0f, -6.0f, 12.0f, 4.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {32.0f, 0.0f, -4.0f, -4.0f, -4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 0.0f, -4.0f, -4.0f, -1.0f, 8.0f, 8.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {0.0f, 10.0f, -1.0f, -4.0f, -4.0f, 2.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
    {20.0f, 0.0f, -4.0f, -1.0f, -4.0f, 8.0f, 2.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 1.0f, 63},
};
static const EmPart EM_PARTS[] = {
    {"root", -1, 0, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 0, 0, 1, {0.0f, 11.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 0, 1, 2, {0.0f, 12.0f, -6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 0, 3, 1, {3.0f, 18.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 0, 4, 1, {3.0f, 18.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 0, 5, 1, {-3.0f, 18.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 0, 6, 1, {-3.0f, 18.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 7, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 7, 7, 1, {0.0f, 19.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 7, 8, 2, {0.0f, 19.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 7, 10, 1, {2.5f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 7, 11, 1, {2.5f, 22.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 7, 12, 1, {-2.5f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 7, 13, 1, {-2.5f, 22.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 14, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 14, 14, 2, {0.0f, 11.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 14, 16, 2, {0.0f, 12.0f, -6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 14, 18, 1, {3.0f, 18.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 14, 19, 1, {3.0f, 18.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 14, 20, 1, {-3.0f, 18.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 14, 21, 1, {-3.0f, 18.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 22, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 21, 22, 2, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 21, 24, 4, {0.0f, 4.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 21, 28, 1, {4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 21, 29, 1, {4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 21, 30, 1, {-4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 21, 31, 1, {-4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 32, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 28, 32, 1, {3.0f, 19.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 28, 33, 4, {0.0f, 13.569f, -5.1667f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 28, 37, 1, {2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 28, 38, 1, {2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 28, 39, 1, {-2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 28, 40, 1, {-2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 41, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 35, 41, 2, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 35, 43, 6, {0.0f, 4.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 35, 49, 1, {4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 35, 50, 1, {4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 35, 51, 1, {-4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 35, 52, 1, {-4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 53, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 42, 53, 1, {3.0f, 19.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 42, 54, 4, {0.0f, 13.569f, -5.1667f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 42, 58, 1, {2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 42, 59, 1, {2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 42, 60, 1, {-2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 42, 61, 1, {-2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 62, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 49, 62, 3, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 49, 65, 2, {0.0f, 4.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_horn", 51, 67, 1, {5.5f, -2.5f, -5.0f, 1.5708f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_horn", 51, 68, 1, {-4.5f, -2.5f, -3.5f, 1.5708f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 49, 69, 1, {4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 49, 70, 1, {4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 49, 71, 1, {-4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 49, 72, 1, {-4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 73, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 58, 73, 1, {3.0f, 19.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 58, 74, 4, {0.0f, 13.569f, -5.1667f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 58, 78, 1, {2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 58, 79, 1, {2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 58, 80, 1, {-2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 58, 81, 1, {-2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 82, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 65, 82, 2, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 65, 84, 4, {0.0f, 4.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 65, 88, 1, {4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 65, 89, 1, {4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 65, 90, 1, {-4.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 65, 91, 1, {-4.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 92, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 72, 92, 1, {3.0f, 19.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 72, 93, 4, {0.0f, 13.569f, -5.1667f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 72, 97, 1, {2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 72, 98, 1, {2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 72, 99, 1, {-2.5f, 18.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 72, 100, 1, {-2.5f, 18.0f, 3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 101, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 79, 101, 1, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 79, 102, 1, {0.0f, 6.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 79, 103, 1, {3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 79, 104, 1, {3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 79, 105, 1, {-3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 79, 106, 1, {-3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 107, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 86, 107, 1, {0.0f, 17.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 86, 108, 1, {0.0f, 15.5f, -2.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 86, 109, 1, {2.0f, 19.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 86, 110, 1, {2.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 86, 111, 1, {-2.0f, 19.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 86, 112, 1, {-2.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 113, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 93, 113, 1, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 93, 114, 1, {0.0f, 6.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 93, 115, 1, {3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 93, 116, 1, {3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 93, 117, 1, {-3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 93, 118, 1, {-3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 119, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 100, 119, 1, {0.0f, 17.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 100, 120, 1, {0.0f, 15.5f, -2.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 100, 121, 1, {2.0f, 19.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 100, 122, 1, {2.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 100, 123, 1, {-2.0f, 19.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 100, 124, 1, {-2.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 125, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 107, 125, 1, {0.0f, 5.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 107, 126, 1, {0.0f, 6.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 107, 127, 1, {3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 107, 128, 1, {3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 107, 129, 1, {-3.0f, 12.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 107, 130, 1, {-3.0f, 12.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 131, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 114, 131, 1, {0.0f, 16.0f, 0.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 114, 132, 1, {0.0f, 15.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"beak", 116, 133, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"red_thing", 116, 134, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 114, 135, 1, {1.0f, 19.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing", 114, 136, 1, {4.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 114, 137, 1, {-2.0f, 19.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_wing", 114, 138, 1, {-4.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 139, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 123, 139, 2, {0.0f, 20.25f, -1.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 123, 141, 2, {1.0f, 22.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing", 123, 143, 1, {-2.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 123, 144, 2, {-1.0f, 22.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_wing", 123, 146, 1, {2.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 147, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 129, 147, 2, {0.0f, 16.0f, 0.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 129, 149, 2, {0.0f, 15.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"beak", 131, 151, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"red_thing", 131, 152, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 129, 153, 1, {1.0f, 19.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing", 129, 154, 1, {4.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 129, 155, 1, {-2.0f, 19.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_wing", 129, 156, 1, {-4.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 157, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 138, 157, 1, {0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 138, 158, 1, {0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 138, 159, 1, {2.0f, 18.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 138, 160, 1, {2.0f, 18.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 138, 161, 1, {-2.0f, 18.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 138, 162, 1, {-2.0f, 18.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 163, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 145, 163, 1, {0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 145, 164, 1, {0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 145, 165, 1, {2.0f, 18.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 145, 166, 1, {2.0f, 18.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 145, 167, 1, {-2.0f, 18.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 145, 168, 1, {-2.0f, 18.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 169, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body0", 152, 169, 1, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body1", 152, 170, 1, {0.0f, 15.0f, 9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 152, 171, 1, {0.0f, 15.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 152, 172, 1, {4.0f, 15.0f, -1.0f, 0.0f, 0.7853982f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 152, 173, 1, {4.0f, 15.0f, 2.0f, 0.0f, -0.7853982f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"left_middle_front_leg", 152, 174, 1, {4.0f, 15.0f, 0.0f, 0.0f, 0.3926991f, 0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"left_middle_hind_leg", 152, 175, 1, {4.0f, 15.0f, 1.0f, 0.0f, -0.3926991f, 0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 152, 176, 1, {-4.0f, 15.0f, -1.0f, 0.0f, -0.7853982f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 152, 177, 1, {-4.0f, 15.0f, 2.0f, 0.0f, 0.7853982f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_middle_front_leg", 152, 178, 1, {-4.0f, 15.0f, 0.0f, 0.0f, -0.3926991f, -0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"right_middle_hind_leg", 152, 179, 1, {-4.0f, 15.0f, 1.0f, 0.0f, 0.3926991f, -0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 180, 0, {0.0f, 7.2048006f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f}},
    {"body0", 164, 180, 1, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body1", 164, 181, 1, {0.0f, 15.0f, 9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 164, 182, 1, {0.0f, 15.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 164, 183, 1, {4.0f, 15.0f, -1.0f, 0.0f, 0.7853982f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 164, 184, 1, {4.0f, 15.0f, 2.0f, 0.0f, -0.7853982f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"left_middle_front_leg", 164, 185, 1, {4.0f, 15.0f, 0.0f, 0.0f, 0.3926991f, 0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"left_middle_hind_leg", 164, 186, 1, {4.0f, 15.0f, 1.0f, 0.0f, -0.3926991f, 0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 164, 187, 1, {-4.0f, 15.0f, -1.0f, 0.0f, -0.7853982f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 164, 188, 1, {-4.0f, 15.0f, 2.0f, 0.0f, 0.7853982f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_middle_front_leg", 164, 189, 1, {-4.0f, 15.0f, 0.0f, 0.0f, -0.3926991f, -0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"right_middle_hind_leg", 164, 190, 1, {-4.0f, 15.0f, 1.0f, 0.0f, 0.3926991f, -0.58119464f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 191, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 176, 191, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 176, 192, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 178, 193, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 176, 194, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 176, 195, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 176, 196, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 176, 197, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 198, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 184, 198, 1, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 184, 199, 2, {0.0f, 15.25f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 186, 201, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 184, 201, 1, {3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 184, 202, 1, {1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 184, 203, 1, {-3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 184, 204, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 205, 0, {0.0f, -1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0625f, 1.0625f, 1.0625f}},
    {"body", 192, 205, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 192, 206, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 194, 207, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 192, 208, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 192, 209, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 192, 210, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 192, 211, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 212, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 200, 212, 1, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 200, 213, 2, {0.0f, 15.25f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 202, 215, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 200, 215, 1, {3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 200, 216, 1, {1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 200, 217, 1, {-3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 200, 218, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 219, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 208, 219, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 208, 220, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 210, 221, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 208, 222, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 208, 223, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 208, 224, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 208, 225, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 226, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 216, 226, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 216, 227, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 218, 228, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 216, 229, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 216, 230, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 216, 231, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 216, 232, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 233, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 224, 233, 1, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 224, 234, 2, {0.0f, 15.25f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 226, 236, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 224, 236, 1, {3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 224, 237, 1, {1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 224, 238, 1, {-3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 224, 239, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 240, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 232, 240, 1, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 232, 241, 2, {0.0f, 15.25f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 234, 243, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 232, 243, 1, {3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 232, 244, 1, {1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 232, 245, 1, {-3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 232, 246, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 247, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 240, 247, 2, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 240, 249, 2, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 242, 251, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 243, 252, 1, {0.0f, 0.0f, 0.0f, -1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 240, 253, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 240, 254, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 240, 255, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 240, 256, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 257, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 249, 257, 2, {0.0f, 18.75f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 249, 259, 1, {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 251, 260, 1, {0.0f, -4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 251, 261, 1, {0.0f, -4.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 251, 262, 1, {0.0f, -1.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 249, 263, 1, {3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 249, 264, 1, {1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 249, 265, 1, {-3.0f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 249, 266, 1, {-1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 267, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 259, 267, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 259, 268, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 261, 269, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 259, 270, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 259, 271, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 259, 272, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 259, 273, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 274, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 267, 274, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 267, 275, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 269, 276, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 267, 277, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 267, 278, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 267, 279, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 267, 280, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 281, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 275, 281, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 275, 282, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 277, 283, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 275, 284, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 275, 285, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 275, 286, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 275, 287, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 288, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 283, 288, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 283, 289, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 285, 290, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"mushrooms", 285, 291, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"brown_mushroom_1", 287, 291, 1, {-3.0f, -8.0f, -3.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"brown_mushroom_2", 287, 292, 1, {-3.0f, -8.0f, -3.0f, 0.0f, 2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"brown_mushroom_3", 287, 293, 1, {-2.0f, -1.0f, 4.0f, -1.5707964f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"brown_mushroom_4", 287, 294, 1, {-2.0f, -1.0f, 4.0f, -1.5707964f, 0.0f, 2.3561945f, 1.0f, 1.0f, 1.0f}},
    {"red_mushroom_1", 287, 295, 1, {3.0f, -8.0f, 3.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"red_mushroom_2", 287, 296, 1, {3.0f, -8.0f, 3.0f, 0.0f, 2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 283, 297, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 283, 298, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 283, 299, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 283, 300, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 301, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 298, 301, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 298, 302, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 300, 303, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 298, 304, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 298, 305, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 298, 306, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 298, 307, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 308, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 306, 308, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 306, 309, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 308, 310, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 306, 311, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 306, 312, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 306, 313, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 306, 314, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 315, 0, {0.0f, 1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9375f, 0.9375f, 0.9375f}},
    {"arms", 314, 315, 3, {0.0f, 3.0f, -1.0f, -0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 314, 318, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 316, 319, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 314, 320, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 318, 321, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 319, 322, 1, {0.0f, 0.0f, 0.0f, -1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 318, 323, 1, {0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 314, 324, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 314, 325, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 326, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"arms", 324, 326, 0, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"middlearm_r1", 325, 326, 1, {0.0f, 0.9024f, -1.8175f, -1.0472f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hand", 325, 327, 2, {-3.0f, 1.4025f, -0.9599f, -1.0472f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bb_main", 324, 329, 1, {0.5f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 324, 330, 1, {0.0f, 18.75f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 324, 331, 1, {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 330, 332, 1, {0.0f, -4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 330, 333, 1, {0.0f, -4.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 330, 334, 1, {0.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 324, 335, 1, {1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 324, 336, 1, {-1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 337, 0, {0.0f, 1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9375f, 0.9375f, 0.9375f}},
    {"arms", 336, 337, 3, {0.0f, 3.0f, -1.0f, -0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 336, 340, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 338, 341, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 336, 342, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 340, 342, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 341, 342, 0, {0.0f, 0.0f, 0.0f, -1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 340, 342, 0, {0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 336, 342, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 336, 343, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 344, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"arms", 346, 344, 0, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"middlearm_r1", 347, 344, 1, {0.0f, 0.9024f, -1.8175f, -1.0472f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hand", 347, 345, 2, {-3.0f, 1.4025f, -0.9599f, -1.0472f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bb_main", 346, 347, 1, {0.5f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 346, 348, 1, {0.0f, 18.75f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 346, 349, 0, {0.0f, 16.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 352, 349, 0, {0.0f, -4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 352, 349, 0, {0.0f, -4.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 352, 349, 0, {0.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 346, 349, 1, {1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 346, 350, 1, {-1.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 351, 0, {0.0f, 1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9375f, 0.9375f, 0.9375f}},
    {"arms", 358, 351, 3, {0.0f, 3.0f, -1.0f, -0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 358, 354, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 360, 355, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 358, 356, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 362, 357, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 363, 358, 1, {0.0f, 0.0f, 0.0f, -1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 362, 359, 1, {0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 358, 360, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 358, 361, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 362, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9f, 0.9f, 0.9f}},
    {"back", 368, 362, 1, {-11.0f, 0.0f, 0.0f, 0.7853982f, 0.0f, 0.0f, 0.8f, 0.8f, 0.8f}},
    {"cross_1", 368, 363, 1, {0.0f, 0.0f, 0.0f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cross_2", 368, 364, 1, {0.0f, 0.0f, 0.0f, 2.3561945f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 365, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"pole", 372, 365, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"base", 373, 366, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_spike", 373, 367, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"middle_spike", 373, 368, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_spike", 373, 369, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 370, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 378, 370, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"wind", 379, 370, 2, {0.0f, 0.0f, 0.0f, 0.0f, -0.7854f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"wind_charge", 379, 372, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 373, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 382, 373, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 382, 374, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 382, 375, 1, {1.0f, 23.0f, 0.0f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"nose", 382, 376, 1, {0.0f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 382, 377, 1, {-1.0f, 23.0f, 0.0f, 0.0f, 0.0f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"tail_fin", 382, 378, 1, {0.0f, 22.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_fin", 382, 379, 1, {0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 380, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body_back", 390, 380, 1, {0.0f, 20.0f, 0.8000002f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 391, 381, 1, {0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_back_fin", 391, 382, 1, {0.0f, -4.5f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body_front", 390, 383, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_front_fin", 394, 384, 1, {0.0f, -4.5f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 390, 385, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 390, 386, 1, {1.5f, 21.5f, -7.2f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 390, 387, 1, {-1.5f, 21.5f, -7.2f, 0.0f, 0.0f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 388, 0, {0.0f, 12.008f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f}},
    {"body_back", 399, 388, 1, {0.0f, 20.0f, 0.8000002f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 400, 389, 1, {0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_back_fin", 400, 390, 1, {0.0f, -4.5f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body_front", 399, 391, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_front_fin", 403, 392, 1, {0.0f, -4.5f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 399, 393, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 399, 394, 1, {1.5f, 21.5f, -7.2f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 399, 395, 1, {-1.5f, 21.5f, -7.2f, 0.0f, 0.0f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 396, 0, {0.0f, -12.008f, 0.0f, 0.0f, 0.0f, 0.0f, 1.5f, 1.5f, 1.5f}},
    {"body_back", 408, 396, 1, {0.0f, 20.0f, 0.8000002f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 409, 397, 1, {0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_back_fin", 409, 398, 1, {0.0f, -4.5f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body_front", 408, 399, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_front_fin", 412, 400, 1, {0.0f, -4.5f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 408, 401, 1, {0.0f, 20.0f, -7.2f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 408, 402, 1, {1.5f, 21.5f, -7.2f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 408, 403, 1, {-1.5f, 21.5f, -7.2f, 0.0f, 0.0f, -0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 404, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 417, 404, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_back_fin", 417, 405, 1, {0.0f, 22.0f, 4.0f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_front_fin", 417, 406, 1, {0.0f, 22.0f, -4.0f, -0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_middle_fin", 417, 407, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_back_fin", 417, 408, 1, {4.0f, 22.0f, 4.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_blue_fin", 417, 409, 1, {4.0f, 15.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_fin", 417, 410, 1, {4.0f, 22.0f, -4.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_back_fin", 417, 411, 1, {-4.0f, 22.0f, 4.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_blue_fin", 417, 412, 1, {-4.0f, 15.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_fin", 417, 413, 1, {-4.0f, 22.0f, -4.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_back_fin", 417, 414, 1, {0.0f, 14.0f, 4.0f, -0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_front_fin", 417, 415, 1, {0.0f, 14.0f, -4.0f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_middle_fin", 417, 416, 1, {0.0f, 14.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 417, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 431, 417, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_back_fin", 431, 418, 1, {-2.5f, 22.0f, 2.5f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_front_fin", 431, 419, 1, {0.0f, 22.0f, -2.5f, -0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_back_fin", 431, 420, 1, {2.5f, 22.0f, 2.5f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_blue_fin", 431, 421, 1, {2.5f, 18.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_fin", 431, 422, 1, {2.5f, 22.0f, -2.5f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_back_fin", 431, 423, 1, {-2.5f, 22.0f, 2.5f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_blue_fin", 431, 424, 1, {-2.5f, 18.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_fin", 431, 425, 1, {-2.5f, 22.0f, -2.5f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_back_fin", 431, 426, 1, {0.0f, 17.0f, 2.5f, -0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_front_fin", 431, 427, 1, {0.0f, 17.0f, -2.5f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 428, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 443, 428, 1, {0.0f, 22.0f, 1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 443, 429, 1, {0.0f, 23.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_eye", 443, 430, 1, {0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 443, 431, 1, {1.5f, 22.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_eye", 443, 432, 1, {0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 443, 433, 1, {-1.5f, 22.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 434, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 450, 434, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 450, 435, 1, {1.0f, 22.5f, 0.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 450, 436, 1, {-1.0f, 22.5f, 0.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 450, 437, 1, {0.0f, 22.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_fin", 450, 438, 1, {0.0f, 20.5f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 439, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 456, 439, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 456, 440, 1, {1.0f, 22.5f, 0.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 456, 441, 1, {-1.0f, 22.5f, 0.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 456, 442, 1, {0.0f, 22.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_fin", 456, 443, 1, {0.0f, 20.5f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 444, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 462, 444, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_fin", 462, 445, 1, {0.0f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 462, 446, 1, {1.0f, 20.0f, 0.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 462, 447, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 462, 448, 1, {0.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_fin", 462, 449, 1, {0.0f, 16.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 450, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 469, 450, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bottom_fin", 469, 451, 1, {0.0f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 469, 452, 1, {1.0f, 20.0f, 0.0f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 469, 453, 1, {-1.0f, 20.0f, 0.0f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 469, 454, 1, {0.0f, 19.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_fin", 469, 455, 1, {0.0f, 16.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 456, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 476, 456, 1, {0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle0", 476, 457, 1, {5.0f, 15.0f, 0.0f, 0.0f, 1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle1", 476, 458, 1, {3.535534f, 15.0f, 3.535534f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle2", 476, 459, 1, {3.061617e-16f, 15.0f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle3", 476, 460, 1, {-3.535534f, 15.0f, 3.535534f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle4", 476, 461, 1, {-5.0f, 15.0f, 6.123234e-16f, 0.0f, -1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle5", 476, 462, 1, {-3.535534f, 15.0f, -3.535534f, 0.0f, -2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle6", 476, 463, 1, {-9.18485e-16f, 15.0f, -5.0f, 0.0f, -3.1415927f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle7", 476, 464, 1, {3.535534f, 15.0f, -3.535534f, 0.0f, -3.9269907f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 465, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 486, 465, 1, {0.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle0", 486, 466, 1, {3.0f, 18.5f, 0.0f, 0.0f, 1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle1", 486, 467, 1, {2.1213202f, 18.5f, 2.1213202f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle2", 486, 468, 1, {1.8369703e-16f, 18.5f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle3", 486, 469, 1, {-2.1213202f, 18.5f, 2.1213202f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle4", 486, 470, 1, {-3.0f, 18.5f, 3.6739406e-16f, 0.0f, -1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle5", 486, 471, 1, {-2.1213202f, 18.5f, -2.1213202f, 0.0f, -2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle6", 486, 472, 1, {-5.5109107e-16f, 18.5f, -3.0f, 0.0f, -3.1415927f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle7", 486, 473, 1, {2.1213202f, 18.5f, -2.1213202f, 0.0f, -3.9269907f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 474, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 496, 474, 1, {0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle0", 496, 475, 1, {5.0f, 15.0f, 0.0f, 0.0f, 1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle1", 496, 476, 1, {3.535534f, 15.0f, 3.535534f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle2", 496, 477, 1, {3.061617e-16f, 15.0f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle3", 496, 478, 1, {-3.535534f, 15.0f, 3.535534f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle4", 496, 479, 1, {-5.0f, 15.0f, 6.123234e-16f, 0.0f, -1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle5", 496, 480, 1, {-3.535534f, 15.0f, -3.535534f, 0.0f, -2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle6", 496, 481, 1, {-9.18485e-16f, 15.0f, -5.0f, 0.0f, -3.1415927f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle7", 496, 482, 1, {3.535534f, 15.0f, -3.535534f, 0.0f, -3.9269907f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 483, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 506, 483, 1, {0.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle0", 506, 484, 1, {3.0f, 18.5f, 0.0f, 0.0f, 1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle1", 506, 485, 1, {2.1213202f, 18.5f, 2.1213202f, 0.0f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle2", 506, 486, 1, {1.8369703e-16f, 18.5f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle3", 506, 487, 1, {-2.1213202f, 18.5f, 2.1213202f, 0.0f, -0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle4", 506, 488, 1, {-3.0f, 18.5f, 3.6739406e-16f, 0.0f, -1.5707964f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle5", 506, 489, 1, {-2.1213202f, 18.5f, -2.1213202f, 0.0f, -2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle6", 506, 490, 1, {-5.5109107e-16f, 18.5f, -3.0f, 0.0f, -3.1415927f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle7", 506, 491, 1, {2.1213202f, 18.5f, -2.1213202f, 0.0f, -3.9269907f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 492, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 516, 492, 1, {0.0f, 22.0f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 517, 493, 1, {0.0f, 0.0f, 0.0f, 1.0471976f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 517, 494, 1, {0.0f, -4.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 519, 495, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 517, 496, 1, {2.0f, -2.0f, 4.0f, 1.0471976f, 0.0f, 2.0943952f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 517, 497, 1, {-2.0f, -2.0f, 4.0f, 1.0471976f, 0.0f, -2.0943952f, 1.0f, 1.0f, 1.0f}},
    {"tail", 517, 498, 1, {0.0f, -2.5f, 11.0f, -0.10471976f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail_fin", 523, 499, 1, {0.0f, 0.0f, 9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 500, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 525, 500, 1, {0.0f, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"back_fin", 526, 501, 1, {0.0f, -1.0f, -2.7f, 0.8727f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 526, 502, 1, {0.0f, 1.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 528, 503, 1, {0.0f, 0.5f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_fin", 526, 504, 1, {1.8f, 0.85f, -2.6f, 0.8727f, 0.0f, 1.7017f, 1.0f, 1.0f, 1.0f}},
    {"right_fin", 526, 505, 1, {-1.8f, 0.85f, -2.6f, 0.8727f, 0.0f, -1.7017f, 1.0f, 1.0f, 1.0f}},
    {"tail", 526, 506, 1, {0.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail_fin", 532, 507, 1, {0.0f, 0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 508, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 534, 508, 2, {0.0f, 11.0f, -10.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"egg_belly", 534, 510, 1, {0.0f, 11.0f, -10.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 534, 511, 1, {0.0f, 19.0f, -10.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 534, 512, 1, {5.0f, 21.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 534, 513, 1, {3.5f, 22.0f, 11.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 534, 514, 1, {-5.0f, 21.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 534, 515, 1, {-3.5f, 22.0f, 11.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 516, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 542, 516, 1, {0.0f, 22.9f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 542, 517, 1, {0.0f, 22.9f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 542, 518, 1, {2.0f, 23.9f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 542, 519, 1, {2.0f, 23.9f, 2.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 542, 520, 1, {-2.0f, 23.9f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 542, 521, 1, {-2.0f, 23.9f, 2.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 522, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 549, 522, 2, {0.0f, 19.5f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 550, 524, 1, {0.0f, 0.0f, -9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_gills", 551, 525, 1, {-4.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_gills", 551, 526, 1, {4.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_gills", 551, 527, 1, {0.0f, -3.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 550, 528, 1, {3.5f, 1.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 550, 529, 1, {3.5f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 550, 530, 1, {-3.5f, 1.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 550, 531, 1, {-3.5f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 550, 532, 1, {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 533, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", 560, 533, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 561, 533, 2, {0.0f, -1.25f, 1.75f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 562, 535, 1, {0.0f, 0.25f, -2.75f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_gills", 563, 536, 1, {3.0f, -0.5f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_gills", 563, 537, 1, {-3.0f, -0.5f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"top_gills", 563, 538, 1, {0.0f, -2.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 562, 539, 1, {2.0f, 0.25f, -1.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 562, 540, 1, {2.0f, 0.25f, 1.75f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 562, 541, 1, {-2.0f, 0.25f, -1.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 562, 542, 0, {-2.0f, 0.25f, 1.75f, 0.0f, 1.5708f, 1.5708f, 1.0f, 1.0f, 1.0f}},
    {"right_leg_r1", 570, 542, 1, {0.0f, 0.0f, 0.0f, -1.5708f, 0.0f, 1.5708f, 1.0f, 1.0f, 1.0f}},
    {"tail", 562, 543, 1, {0.0f, -0.25f, 3.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 544, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 573, 544, 1, {0.0f, 22.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 573, 545, 1, {0.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 546, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 576, 546, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 576, 546, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 578, 547, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 576, 548, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 576, 548, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 576, 548, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 576, 548, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 548, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 584, 548, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 584, 549, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 586, 549, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 584, 549, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 584, 550, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 584, 550, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 584, 551, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 551, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 592, 551, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 592, 552, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 594, 552, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 592, 552, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 592, 552, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 592, 553, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 592, 553, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 554, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 600, 554, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 600, 554, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 602, 554, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 600, 554, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 600, 554, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 600, 555, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 600, 555, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 556, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 608, 556, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 608, 556, 1, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 610, 557, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 608, 557, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 608, 557, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 608, 557, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 614, 557, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 608, 557, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 608, 557, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 617, 557, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 608, 557, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 557, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 620, 557, 1, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 620, 558, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 622, 558, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 620, 558, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 620, 558, 1, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 620, 559, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 626, 559, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 620, 559, 1, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 620, 560, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 629, 560, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 620, 560, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 560, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 632, 560, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 632, 560, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 634, 560, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 632, 560, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 632, 560, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 632, 560, 1, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 638, 561, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 632, 561, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 632, 561, 1, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 641, 562, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 632, 562, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 563, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 644, 563, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 644, 563, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 646, 563, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 644, 563, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 644, 563, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 644, 563, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 650, 563, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 644, 564, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 644, 564, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 653, 564, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 644, 565, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 565, 0, {0.0f, -1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0625f, 1.0625f, 1.0625f}},
    {"body", 656, 565, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 656, 565, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 658, 566, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 656, 567, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 656, 567, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 656, 567, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 656, 567, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 567, 0, {0.0f, -1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0625f, 1.0625f, 1.0625f}},
    {"body", 664, 567, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 664, 568, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 666, 568, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 664, 568, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 664, 569, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 664, 569, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 664, 570, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 570, 0, {0.0f, -1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0625f, 1.0625f, 1.0625f}},
    {"body", 672, 570, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 672, 571, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 674, 571, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 672, 571, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 672, 571, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 672, 572, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 672, 572, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 573, 0, {0.0f, -1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0625f, 1.0625f, 1.0625f}},
    {"body", 680, 573, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 680, 573, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 682, 573, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 680, 573, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 680, 573, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 680, 574, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 680, 574, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 575, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 688, 575, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 688, 575, 1, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 690, 576, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 688, 576, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 688, 576, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 688, 576, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 694, 576, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 688, 576, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 688, 576, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 697, 576, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 688, 576, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 576, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 700, 576, 1, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 700, 577, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 702, 577, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 700, 577, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 700, 577, 1, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 700, 578, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 706, 578, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 700, 578, 1, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 700, 579, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 709, 579, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 700, 579, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 579, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 712, 579, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 712, 579, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 714, 579, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 712, 579, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 712, 579, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 712, 579, 1, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 718, 580, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 712, 580, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 712, 580, 1, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 721, 581, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 712, 581, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 582, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 724, 582, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 724, 582, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 726, 582, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 724, 582, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 724, 582, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 724, 582, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 730, 582, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 724, 583, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 724, 583, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 733, 583, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 724, 584, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 584, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 736, 584, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 736, 584, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 738, 585, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 736, 586, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 736, 586, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 736, 586, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 736, 586, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 586, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 744, 586, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 744, 587, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 746, 587, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 744, 587, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 744, 588, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 744, 588, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 744, 589, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 589, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 752, 589, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 752, 590, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 754, 590, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 752, 590, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 752, 590, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 752, 591, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 752, 591, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 592, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 760, 592, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 760, 592, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 762, 592, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 760, 592, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 760, 592, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 760, 593, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 760, 593, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 594, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 768, 594, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 768, 594, 1, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 770, 595, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 768, 595, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 768, 595, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 768, 595, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 774, 595, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 768, 595, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 768, 595, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 777, 595, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 768, 595, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 595, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 780, 595, 1, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 780, 596, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 782, 596, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 780, 596, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 780, 596, 1, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 780, 597, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 786, 597, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 780, 597, 1, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 780, 598, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 789, 598, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 780, 598, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 598, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 792, 598, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 792, 598, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 794, 598, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 792, 598, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 792, 598, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 792, 598, 1, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 798, 599, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 792, 599, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 792, 599, 1, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 801, 600, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 792, 600, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 601, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 804, 601, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 804, 601, 0, {0.0f, 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 806, 601, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_body", 804, 601, 0, {0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 804, 601, 0, {3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 804, 601, 0, {1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_foot", 810, 601, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 804, 602, 0, {-3.5f, 15.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 804, 602, 0, {-1.5f, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_foot", 813, 602, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"waist", 804, 603, 0, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 603, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 816, 603, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 816, 603, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 818, 604, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 816, 605, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 816, 605, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 816, 605, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 816, 605, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 605, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 824, 605, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 824, 606, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 826, 606, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 824, 606, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 824, 607, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 824, 607, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 824, 608, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 608, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 832, 608, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 832, 609, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 834, 609, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 832, 609, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 832, 609, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 832, 610, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 832, 610, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 611, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 840, 611, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 840, 611, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 842, 611, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 840, 611, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 840, 611, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 840, 612, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 840, 612, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 613, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 848, 613, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 848, 613, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 850, 614, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 848, 615, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 848, 615, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 848, 615, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 848, 615, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 615, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 856, 615, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 856, 616, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 858, 616, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 856, 616, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 856, 617, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 856, 617, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 856, 618, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 618, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 864, 618, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 864, 619, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 866, 619, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 864, 619, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 864, 619, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 864, 620, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 864, 620, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 621, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 872, 621, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 872, 621, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 874, 621, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 872, 621, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 872, 621, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 872, 622, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 872, 622, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 623, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 880, 623, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 880, 623, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 882, 624, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 880, 625, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 880, 625, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 880, 625, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 880, 625, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 625, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 888, 625, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 888, 626, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 890, 626, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 888, 626, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 888, 627, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 888, 627, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 888, 628, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 628, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 896, 628, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 896, 629, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 898, 629, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 896, 629, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 896, 629, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 896, 630, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 896, 630, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 631, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 904, 631, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 904, 631, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 906, 631, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 904, 631, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 904, 631, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 904, 632, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 904, 632, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 633, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 912, 633, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 912, 633, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 914, 634, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 912, 635, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 912, 635, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 912, 635, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 912, 635, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 635, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 920, 635, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 920, 636, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 922, 636, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 920, 636, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 920, 637, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 920, 637, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 920, 638, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 638, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 928, 638, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 928, 639, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 930, 639, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 928, 639, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 928, 639, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 928, 640, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 928, 640, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 641, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 936, 641, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 936, 641, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 938, 641, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 936, 641, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 936, 641, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 936, 642, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 936, 642, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 643, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 944, 643, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 945, 643, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 944, 643, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 947, 644, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 944, 645, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 949, 645, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 944, 645, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 951, 645, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 944, 645, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 953, 645, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 944, 645, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 955, 645, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 645, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 957, 645, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 958, 646, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 957, 646, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 960, 646, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 957, 646, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 962, 647, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 957, 647, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 964, 647, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 957, 647, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 966, 648, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 957, 648, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 968, 648, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 648, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 970, 648, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 971, 649, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 970, 649, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 973, 649, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 970, 649, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 975, 649, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 970, 649, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 977, 650, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 970, 650, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 979, 650, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 970, 650, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 981, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 983, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 984, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 983, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 986, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 983, 651, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 988, 651, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 983, 651, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 990, 652, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 983, 652, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 992, 652, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 983, 652, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 994, 653, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 653, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 996, 653, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 997, 653, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 996, 653, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 999, 654, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 996, 655, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 1001, 655, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 996, 655, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 1003, 655, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 996, 655, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 1005, 655, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 996, 655, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 1007, 655, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 655, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1009, 655, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 1010, 656, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1009, 656, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 1012, 656, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1009, 656, 1, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 1014, 657, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1009, 657, 0, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 1016, 657, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1009, 657, 1, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 1018, 658, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1009, 658, 0, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 1020, 658, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 658, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1022, 658, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 1023, 659, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1022, 659, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 1025, 659, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1022, 659, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 1027, 659, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1022, 659, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 1029, 660, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1022, 660, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 1031, 660, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1022, 660, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 1033, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1035, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 1036, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1035, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 1038, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1035, 661, 0, {5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_sleeve", 1040, 661, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1035, 661, 1, {1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_pants", 1042, 662, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1035, 662, 0, {-5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_sleeve", 1044, 662, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1035, 662, 1, {-1.9f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_pants", 1046, 663, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 663, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1048, 663, 2, {0.0f, -7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1048, 665, 2, {0.0f, -7.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1048, 667, 1, {0.0f, -7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1048, 668, 1, {5.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1048, 669, 1, {0.0f, -7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1048, 670, 1, {-4.0f, 11.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 671, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1055, 671, 1, {0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1055, 672, 1, {5.0f, 6.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
    {"lower_body", 1055, 673, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1055, 674, 1, {-5.0f, 6.0f, -1.0f, 0.0f, 3.1415927f, -1.0f, 1.0f, 1.0f, 1.0f}},
    {"upper_body", 1055, 675, 1, {0.0f, 13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 676, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1061, 676, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part0", 1061, 677, 1, {9.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part1", 1061, 678, 1, {1.1021821e-15f, -1.1224087f, 9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part10", 1061, 679, 1, {-4.455076f, 11.34671f, -2.269867f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part11", 1061, 680, 1, {2.269867f, 10.614307f, -4.455076f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part2", 1061, 681, 1, {-9.0f, -1.4596672f, 1.1021821e-15f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part3", 1061, 682, 1, {0.0f, -1.9292085f, -9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part4", 1061, 683, 1, {4.9497476f, 1.5839192f, 4.9497476f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part5", 1061, 684, 1, {-4.9497476f, 1.1989107f, 4.9497476f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part6", 1061, 685, 1, {-4.9497476f, 1.0100093f, -4.9497476f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part7", 1061, 686, 1, {4.9497476f, 1.0635324f, -4.9497476f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part8", 1061, 687, 1, {4.455076f, 11.960163f, 2.269867f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"part9", 1061, 688, 1, {-2.269867f, 11.893008f, 4.455076f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 689, 0, {0.0f, -84.056f, 0.0f, 0.0f, 0.0f, 0.0f, 4.5f, 4.5f, 4.5f}},
    {"body", 1075, 689, 1, {0.0f, 17.6f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle0", 1075, 690, 1, {-3.75f, 24.6f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle1", 1075, 691, 1, {1.25f, 24.6f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle2", 1075, 692, 1, {6.25f, 24.6f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle3", 1075, 693, 1, {-6.25f, 24.6f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle4", 1075, 694, 1, {-1.25f, 24.6f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle5", 1075, 695, 1, {3.75f, 24.6f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle6", 1075, 696, 1, {-3.75f, 24.6f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle7", 1075, 697, 1, {1.25f, 24.6f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tentacle8", 1075, 698, 1, {6.25f, 24.6f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 699, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"layer0", 1086, 699, 1, {0.0f, 16.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"layer1", 1086, 700, 1, {0.0f, 20.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"layer2", 1086, 701, 1, {0.0f, 19.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment0", 1086, 702, 1, {0.0f, 22.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment1", 1086, 703, 1, {0.0f, 21.0f, -1.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment2", 1086, 704, 1, {0.0f, 20.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment3", 1086, 705, 1, {0.0f, 21.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment4", 1086, 706, 1, {0.0f, 22.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment5", 1086, 707, 1, {0.0f, 23.0f, 9.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment6", 1086, 708, 1, {0.0f, 23.0f, 11.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 709, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment0", 1097, 709, 1, {0.0f, 21.0f, -3.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment1", 1097, 710, 1, {0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment2", 1097, 711, 1, {0.0f, 21.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"segment3", 1097, 712, 1, {0.0f, 22.0f, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 713, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1102, 713, 1, {0.0f, 0.0f, 0.0f, -0.1f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1103, 714, 1, {0.0f, 1.0f, -7.0f, 0.2f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing_base", 1103, 715, 1, {2.0f, -2.0f, -8.0f, 0.0f, 0.0f, 0.1f, 1.0f, 1.0f, 1.0f}},
    {"left_wing_tip", 1105, 716, 1, {6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 1.0f, 1.0f, 1.0f}},
    {"right_wing_base", 1103, 717, 1, {-3.0f, -2.0f, -8.0f, 0.0f, 0.0f, -0.1f, 1.0f, 1.0f, 1.0f}},
    {"right_wing_tip", 1107, 718, 1, {-6.0f, 0.0f, 0.0f, 0.0f, 0.0f, -0.1f, 1.0f, 1.0f, 1.0f}},
    {"tail_base", 1103, 719, 1, {0.0f, -2.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail_tip", 1109, 720, 1, {0.0f, 0.5f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 721, 0, {0.0f, -4.803201f, 0.0f, 0.0f, 0.0f, 0.0f, 1.2f, 1.2f, 1.2f}},
    {"body", 1111, 721, 2, {-2.0f, 9.0f, 12.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1111, 723, 4, {0.0f, 10.0f, -16.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1111, 727, 1, {3.5f, 14.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1111, 728, 1, {4.5f, 14.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1111, 729, 1, {-3.5f, 14.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1111, 730, 1, {-4.5f, 14.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 731, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1118, 731, 1, {0.0f, 17.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1118, 732, 4, {0.0f, 18.625f, -5.75f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1118, 736, 1, {2.5f, 21.5f, -4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1118, 737, 1, {2.5f, 21.5f, 4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1118, 738, 1, {-2.5f, 21.5f, -4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1118, 739, 1, {-2.5f, 21.5f, 4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 740, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1125, 740, 1, {0.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"mane", 1126, 741, 1, {0.0f, -14.0f, -7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1125, 742, 1, {0.0f, 2.0f, -12.0f, 0.87266463f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ear", 1128, 743, 1, {6.0f, -2.0f, -3.0f, 0.0f, 0.0f, 0.6981317f, 1.0f, 1.0f, 1.0f}},
    {"left_horn", 1128, 744, 1, {7.0f, 2.0f, -12.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ear", 1128, 745, 1, {-6.0f, -2.0f, -3.0f, 0.0f, 0.0f, -0.6981317f, 1.0f, 1.0f, 1.0f}},
    {"right_horn", 1128, 746, 1, {-7.0f, 2.0f, -12.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1125, 747, 1, {4.0f, 10.0f, -8.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1125, 748, 1, {5.0f, 13.0f, 10.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1125, 749, 1, {-4.0f, 10.0f, -8.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1125, 750, 1, {-5.0f, 13.0f, 10.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 751, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1137, 751, 2, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1137, 753, 3, {0.0f, 13.0f, -7.0f, 0.8727f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ear", 1139, 756, 1, {5.0f, -1.0f, -1.5f, 0.0f, 0.0f, 0.8727f, 1.0f, 1.0f, 1.0f}},
    {"right_ear", 1139, 757, 1, {-5.0f, -1.0f, -1.5f, 0.0f, 0.0f, -0.8727f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1137, 758, 1, {2.5f, 18.0f, -4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1137, 759, 1, {2.5f, 18.0f, 4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1137, 760, 1, {-2.5f, 18.0f, -4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1137, 761, 1, {-2.5f, 18.0f, 4.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 762, 0, {0.0f, 1.501f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9375f, 0.9375f, 0.9375f}},
    {"arms", 1146, 762, 3, {0.0f, 3.0f, -1.0f, -0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1146, 765, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jacket", 1148, 766, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1146, 767, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 1150, 768, 1, {-5.0f, -10.03125f, -5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat2", 1151, 769, 1, {1.75f, -4.0f, 2.0f, -0.05235988f, 0.0f, 0.02617994f, 1.0f, 1.0f, 1.0f}},
    {"hat3", 1152, 770, 1, {1.75f, -4.0f, 2.0f, -0.10471976f, 0.0f, 0.05235988f, 1.0f, 1.0f, 1.0f}},
    {"hat4", 1153, 771, 1, {1.75f, -2.0f, 2.0f, -0.20943952f, 0.0f, 0.10471976f, 1.0f, 1.0f, 1.0f}},
    {"hat_rim", 1151, 772, 1, {0.0f, 0.0f, 0.0f, -1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"nose", 1150, 773, 1, {0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"mole", 1156, 774, 1, {0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1146, 775, 1, {2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1146, 776, 1, {-2.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 777, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1160, 777, 1, {0.0f, 14.0f, 2.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1160, 778, 0, {-1.0f, 13.5f, -7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"real_head", 1162, 778, 4, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1160, 782, 1, {0.5f, 16.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1160, 783, 1, {0.5f, 16.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1160, 784, 1, {-2.5f, 16.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1160, 785, 1, {-2.5f, 16.0f, 7.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 1160, 786, 0, {-1.0f, 12.0f, 8.0f, 0.62831855f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"real_tail", 1168, 786, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"upper_body", 1160, 787, 1, {-1.0f, 14.0f, -3.0f, 1.5707964f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 788, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1171, 788, 1, {0.0f, 19.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1171, 789, 2, {0.0f, 18.25f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ear", 1173, 791, 1, {2.0f, -4.25f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ear", 1173, 792, 1, {-2.0f, -4.25f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1171, 793, 1, {1.5f, 21.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1171, 794, 1, {1.5f, 21.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1171, 795, 1, {-1.5f, 21.0f, -3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1171, 796, 1, {-1.5f, 21.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 1171, 797, 0, {0.0f, 19.0f, 3.0f, -0.5236f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail_r1", 1180, 797, 1, {0.0f, -0.6f, 0.2f, -3.1f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 798, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1182, 798, 1, {0.0f, -14.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1182, 799, 1, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"hat", 1184, 800, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1182, 801, 1, {5.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1182, 802, 1, {2.0f, -5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1182, 803, 1, {-5.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1182, 804, 1, {-2.0f, -5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 805, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube", 1190, 805, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_eye", 1190, 806, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"mouth", 1190, 807, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_eye", 1190, 808, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 809, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube", 1195, 809, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 810, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube0", 1197, 810, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube1", 1197, 811, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube2", 1197, 812, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube3", 1197, 813, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube4", 1197, 814, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube5", 1197, 815, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube6", 1197, 816, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"cube7", 1197, 817, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inside_cube", 1197, 818, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 819, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"center_head", 1207, 819, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_head", 1207, 820, 1, {10.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"ribcage", 1207, 821, 4, {-2.0f, 6.9f, -0.5f, 0.20420352f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_head", 1207, 825, 1, {-8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"shoulders", 1207, 826, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 1207, 827, 1, {-2.0f, 16.692408f, 1.5270092f, 0.83252203f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 828, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"center_head", 1214, 828, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_head", 1214, 829, 1, {10.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"ribcage", 1214, 830, 4, {-2.0f, 6.9f, -0.5f, 0.20420352f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_head", 1214, 834, 1, {-8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"shoulders", 1214, 835, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail", 1214, 836, 1, {-2.0f, 16.692408f, 1.5270092f, 0.83252203f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 837, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1221, 837, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 838, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1223, 838, 4, {0.0f, 20.0f, 8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg", 1224, 842, 1, {12.0f, 0.0f, -6.0f, 1.3f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_leg_tip", 1225, 843, 1, {0.0f, 20.0f, -1.0f, -0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_front_foot", 1226, 844, 1, {0.0f, 23.0f, 0.0f, 0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg", 1224, 845, 1, {16.0f, -4.0f, 34.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_leg_tip", 1228, 846, 1, {0.0f, 32.0f, -4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_hind_foot", 1229, 847, 1, {0.0f, 31.0f, 4.0f, 0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing", 1224, 848, 2, {12.0f, -15.0f, -6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_wing_tip", 1231, 850, 2, {56.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg", 1224, 852, 1, {-12.0f, 0.0f, -6.0f, 1.3f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_leg_tip", 1233, 853, 1, {0.0f, 20.0f, -1.0f, -0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_front_foot", 1234, 854, 1, {0.0f, 23.0f, 0.0f, 0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg", 1224, 855, 1, {-16.0f, -4.0f, 34.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_leg_tip", 1236, 856, 1, {0.0f, 32.0f, -4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_hind_foot", 1237, 857, 1, {0.0f, 31.0f, 4.0f, 0.75f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_wing", 1224, 858, 2, {-12.0f, -15.0f, -6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_wing_tip", 1239, 860, 2, {-56.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1223, 862, 6, {0.0f, 20.0f, -62.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"jaw", 1241, 868, 1, {0.0f, 4.0f, -8.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"neck0", 1223, 869, 2, {0.0f, 20.0f, -12.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"neck1", 1223, 871, 2, {0.0f, 20.0f, -22.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"neck2", 1223, 873, 2, {0.0f, 20.0f, -32.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"neck3", 1223, 875, 2, {0.0f, 20.0f, -42.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"neck4", 1223, 877, 2, {0.0f, 20.0f, -52.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail0", 1223, 879, 2, {0.0f, 10.0f, 60.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail1", 1223, 881, 2, {0.0f, 10.0f, 70.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail10", 1223, 883, 2, {0.0f, 10.0f, 160.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail11", 1223, 885, 2, {0.0f, 10.0f, 170.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail2", 1223, 887, 2, {0.0f, 10.0f, 80.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail3", 1223, 889, 2, {0.0f, 10.0f, 90.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail4", 1223, 891, 2, {0.0f, 10.0f, 100.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail5", 1223, 893, 2, {0.0f, 10.0f, 110.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail6", 1223, 895, 2, {0.0f, 10.0f, 120.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail7", 1223, 897, 2, {0.0f, 10.0f, 130.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail8", 1223, 899, 2, {0.0f, 10.0f, 140.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail9", 1223, 901, 2, {0.0f, 10.0f, 150.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 903, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1260, 903, 5, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"eye", 1261, 908, 1, {0.0f, 0.0f, -8.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike0", 1261, 909, 1, {0.0f, 7.92f, 8.08f, 5.4977875f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike1", 1261, 910, 1, {0.0f, 7.9567738f, -8.043226f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike10", 1261, 911, 1, {7.932871f, 23.93287f, 0.0f, 0.0f, 0.0f, 2.3561945f, 1.0f, 1.0f, 1.0f}},
    {"spike11", 1261, 912, 1, {-8.000353f, 24.000353f, 0.0f, 0.0f, 0.0f, 3.926991f, 1.0f, 1.0f, 1.0f}},
    {"spike2", 1261, 913, 1, {7.9667134f, 8.033287f, 0.0f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"spike3", 1261, 914, 1, {-7.9208007f, 8.079199f, 0.0f, 0.0f, 0.0f, 5.4977875f, 1.0f, 1.0f, 1.0f}},
    {"spike4", 1261, 915, 1, {-7.9477057f, 16.0f, -7.9477057f, 1.5707964f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike5", 1261, 916, 1, {8.022686f, 16.0f, -8.022686f, 1.5707964f, 5.4977875f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike6", 1261, 917, 1, {8.076813f, 16.0f, 8.076813f, 1.5707964f, 3.926991f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike7", 1261, 918, 1, {-8.060315f, 16.0f, 8.060315f, 1.5707964f, 2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike8", 1261, 919, 1, {0.0f, 23.988361f, 7.9883604f, 3.926991f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike9", 1261, 920, 1, {0.0f, 23.92711f, -7.9271107f, 2.3561945f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail0", 1261, 921, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail1", 1275, 922, 1, {-1.5f, 0.5f, 14.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail2", 1276, 923, 2, {0.5f, 0.5f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 925, 0, {0.0f, -32.4216f, 0.0f, 0.0f, 0.0f, 0.0f, 2.35f, 2.35f, 2.35f}},
    {"head", 1278, 925, 5, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"eye", 1279, 930, 1, {0.0f, 0.0f, -8.25f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike0", 1279, 931, 1, {0.0f, 7.92f, 8.08f, 5.4977875f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike1", 1279, 932, 1, {0.0f, 7.9567738f, -8.043226f, 0.7853982f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike10", 1279, 933, 1, {7.932871f, 23.93287f, 0.0f, 0.0f, 0.0f, 2.3561945f, 1.0f, 1.0f, 1.0f}},
    {"spike11", 1279, 934, 1, {-8.000353f, 24.000353f, 0.0f, 0.0f, 0.0f, 3.926991f, 1.0f, 1.0f, 1.0f}},
    {"spike2", 1279, 935, 1, {7.9667134f, 8.033287f, 0.0f, 0.0f, 0.0f, 0.7853982f, 1.0f, 1.0f, 1.0f}},
    {"spike3", 1279, 936, 1, {-7.9208007f, 8.079199f, 0.0f, 0.0f, 0.0f, 5.4977875f, 1.0f, 1.0f, 1.0f}},
    {"spike4", 1279, 937, 1, {-7.9477057f, 16.0f, -7.9477057f, 1.5707964f, 0.7853982f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike5", 1279, 938, 1, {8.022686f, 16.0f, -8.022686f, 1.5707964f, 5.4977875f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike6", 1279, 939, 1, {8.076813f, 16.0f, 8.076813f, 1.5707964f, 3.926991f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike7", 1279, 940, 1, {-8.060315f, 16.0f, 8.060315f, 1.5707964f, 2.3561945f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike8", 1279, 941, 1, {0.0f, 23.988361f, 7.9883604f, 3.926991f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"spike9", 1279, 942, 1, {0.0f, 23.92711f, -7.9271107f, 2.3561945f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail0", 1279, 943, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail1", 1293, 944, 1, {-1.5f, 0.5f, 14.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"tail2", 1294, 945, 2, {0.5f, 0.5f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 947, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 1296, 947, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1297, 947, 1, {0.0f, -21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1298, 948, 1, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_tendril", 1299, 949, 1, {8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_tendril", 1299, 950, 1, {-8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1298, 951, 1, {13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ribcage", 1298, 952, 1, {7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1298, 953, 1, {-13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ribcage", 1298, 954, 1, {-7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1297, 955, 1, {5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1297, 956, 1, {-5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 957, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 1308, 957, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1309, 957, 0, {0.0f, -21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1310, 957, 1, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_tendril", 1311, 958, 0, {8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_tendril", 1311, 958, 0, {-8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1310, 958, 1, {13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ribcage", 1310, 959, 0, {7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1310, 959, 1, {-13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ribcage", 1310, 960, 0, {-7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1309, 960, 1, {5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1309, 961, 1, {-5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 962, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 1320, 962, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1321, 962, 1, {0.0f, -21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1322, 963, 0, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_tendril", 1323, 963, 0, {8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_tendril", 1323, 963, 0, {-8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1322, 963, 0, {13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ribcage", 1322, 963, 0, {7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1322, 963, 0, {-13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ribcage", 1322, 963, 0, {-7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1321, 963, 1, {5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1321, 964, 1, {-5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 965, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 1332, 965, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1333, 965, 0, {0.0f, -21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1334, 965, 0, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_tendril", 1335, 965, 1, {8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_tendril", 1335, 966, 1, {-8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1334, 967, 0, {13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ribcage", 1334, 967, 0, {7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1334, 967, 0, {-13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ribcage", 1334, 967, 0, {-7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1333, 967, 0, {5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1333, 967, 0, {-5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 967, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"bone", 1344, 967, 0, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"body", 1345, 967, 1, {0.0f, -21.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1346, 968, 0, {0.0f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_tendril", 1347, 968, 0, {8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_tendril", 1347, 968, 0, {-8.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_arm", 1346, 968, 0, {13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_ribcage", 1346, 968, 0, {7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_arm", 1346, 968, 0, {-13.0f, -13.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_ribcage", 1346, 968, 0, {-7.0f, -2.0f, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"left_leg", 1345, 968, 0, {5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"right_leg", 1345, 968, 0, {-5.9f, -13.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 968, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"base", 1356, 968, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"head", 1356, 969, 1, {0.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"lid", 1356, 970, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 971, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"base", 1360, 971, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"lid", 1360, 972, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"root", -1, 973, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"base", 1363, 973, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"outer_glass", 1363, 974, 1, {0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"inner_glass", 1365, 975, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.875f, 0.875f, 0.875f}},
    {"cube", 1366, 976, 1, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.765625f, 0.765625f, 0.765625f}},
    {"root", -1, 977, 0, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
    {"main", 1368, 977, 3, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
};
static const EmLayer EM_LAYERS[] = {
    {"pig#main", 64, 64, 0, 7},
    {"pig_baby#main", 32, 32, 7, 7},
    {"cold_pig#main", 64, 64, 14, 7},
    {"cow#main", 64, 64, 21, 7},
    {"cow_baby#main", 64, 64, 28, 7},
    {"warm_cow#main", 64, 64, 35, 7},
    {"warm_cow_baby#main", 64, 64, 42, 7},
    {"cold_cow#main", 64, 64, 49, 9},
    {"cold_cow_baby#main", 64, 64, 58, 7},
    {"mooshroom#main", 64, 64, 65, 7},
    {"mooshroom_baby#main", 64, 64, 72, 7},
    {"sheep#main", 64, 32, 79, 7},
    {"sheep_baby#main", 64, 32, 86, 7},
    {"sheep#wool", 64, 32, 93, 7},
    {"sheep_baby#wool", 64, 32, 100, 7},
    {"sheep#wool_undercoat", 64, 32, 107, 7},
    {"chicken#main", 64, 32, 114, 9},
    {"chicken_baby#main", 16, 16, 123, 6},
    {"cold_chicken#main", 64, 32, 129, 9},
    {"creeper#main", 64, 32, 138, 7},
    {"creeper#armor", 64, 32, 145, 7},
    {"spider#main", 64, 32, 152, 12},
    {"cave_spider#main", 64, 32, 164, 12},
    {"zombie#main", 64, 64, 176, 8},
    {"zombie_baby#main", 64, 64, 184, 8},
    {"husk#main", 64, 64, 192, 8},
    {"husk_baby#main", 64, 64, 200, 8},
    {"drowned#main", 64, 64, 208, 8},
    {"drowned#outer", 64, 64, 216, 8},
    {"drowned_baby#main", 64, 64, 224, 8},
    {"drowned_baby#outer", 64, 64, 232, 8},
    {"zombie_villager#main", 64, 64, 240, 9},
    {"zombie_villager_baby#main", 64, 64, 249, 10},
    {"skeleton#main", 64, 32, 259, 8},
    {"stray#main", 64, 32, 267, 8},
    {"stray#outer", 64, 32, 275, 8},
    {"bogged#main", 64, 32, 283, 15},
    {"bogged#outer", 64, 32, 298, 8},
    {"wither_skeleton#main", 64, 32, 306, 8},
    {"villager#main", 64, 64, 314, 10},
    {"villager_baby#main", 64, 64, 324, 12},
    {"villager_no_hat#main", 64, 64, 336, 10},
    {"villager_baby_no_hat#main", 64, 64, 346, 12},
    {"wandering_trader#main", 64, 64, 358, 10},
    {"arrow#main", 32, 32, 368, 4},
    {"trident#main", 32, 32, 372, 6},
    {"wind_charge#main", 64, 32, 378, 4},
    {"cod#main", 32, 32, 382, 8},
    {"salmon#main", 32, 32, 390, 9},
    {"salmon_small#main", 32, 32, 399, 9},
    {"salmon_large#main", 32, 32, 408, 9},
    {"pufferfish_big#main", 32, 32, 417, 14},
    {"pufferfish_medium#main", 32, 32, 431, 12},
    {"pufferfish_small#main", 32, 32, 443, 7},
    {"tropical_fish_small#main", 32, 32, 450, 6},
    {"tropical_fish_small#pattern", 32, 32, 456, 6},
    {"tropical_fish_large#main", 32, 32, 462, 7},
    {"tropical_fish_large#pattern", 32, 32, 469, 7},
    {"squid#main", 64, 32, 476, 10},
    {"squid_baby#main", 32, 32, 486, 10},
    {"glow_squid#main", 64, 32, 496, 10},
    {"glow_squid_baby#main", 32, 32, 506, 10},
    {"dolphin#main", 64, 64, 516, 9},
    {"dolphin_baby#main", 64, 64, 525, 9},
    {"turtle#main", 128, 64, 534, 8},
    {"turtle_baby#main", 16, 16, 542, 7},
    {"axolotl#main", 64, 64, 549, 11},
    {"axolotl_baby#main", 32, 32, 560, 13},
    {"tadpole#main", 16, 16, 573, 3},
    {"zombie#helmet", 64, 32, 576, 8},
    {"zombie#chestplate", 64, 32, 584, 8},
    {"zombie#leggings", 64, 32, 592, 8},
    {"zombie#boots", 64, 32, 600, 8},
    {"zombie_baby#helmet", 64, 64, 608, 12},
    {"zombie_baby#chestplate", 64, 64, 620, 12},
    {"zombie_baby#leggings", 64, 64, 632, 12},
    {"zombie_baby#boots", 64, 64, 644, 12},
    {"husk#helmet", 64, 32, 656, 8},
    {"husk#chestplate", 64, 32, 664, 8},
    {"husk#leggings", 64, 32, 672, 8},
    {"husk#boots", 64, 32, 680, 8},
    {"husk_baby#helmet", 64, 64, 688, 12},
    {"husk_baby#chestplate", 64, 64, 700, 12},
    {"husk_baby#leggings", 64, 64, 712, 12},
    {"husk_baby#boots", 64, 64, 724, 12},
    {"drowned#helmet", 64, 32, 736, 8},
    {"drowned#chestplate", 64, 32, 744, 8},
    {"drowned#leggings", 64, 32, 752, 8},
    {"drowned#boots", 64, 32, 760, 8},
    {"drowned_baby#helmet", 64, 64, 768, 12},
    {"drowned_baby#chestplate", 64, 64, 780, 12},
    {"drowned_baby#leggings", 64, 64, 792, 12},
    {"drowned_baby#boots", 64, 64, 804, 12},
    {"skeleton#helmet", 64, 32, 816, 8},
    {"skeleton#chestplate", 64, 32, 824, 8},
    {"skeleton#leggings", 64, 32, 832, 8},
    {"skeleton#boots", 64, 32, 840, 8},
    {"stray#helmet", 64, 32, 848, 8},
    {"stray#chestplate", 64, 32, 856, 8},
    {"stray#leggings", 64, 32, 864, 8},
    {"stray#boots", 64, 32, 872, 8},
    {"bogged#helmet", 64, 32, 880, 8},
    {"bogged#chestplate", 64, 32, 888, 8},
    {"bogged#leggings", 64, 32, 896, 8},
    {"bogged#boots", 64, 32, 904, 8},
    {"wither_skeleton#helmet", 64, 32, 912, 8},
    {"wither_skeleton#chestplate", 64, 32, 920, 8},
    {"wither_skeleton#leggings", 64, 32, 928, 8},
    {"wither_skeleton#boots", 64, 32, 936, 8},
    {"player#helmet", 64, 32, 944, 13},
    {"player#chestplate", 64, 32, 957, 13},
    {"player#leggings", 64, 32, 970, 13},
    {"player#boots", 64, 32, 983, 13},
    {"player_slim#helmet", 64, 32, 996, 13},
    {"player_slim#chestplate", 64, 32, 1009, 13},
    {"player_slim#leggings", 64, 32, 1022, 13},
    {"player_slim#boots", 64, 32, 1035, 13},
    {"iron_golem#main", 128, 128, 1048, 7},
    {"snow_golem#main", 64, 64, 1055, 6},
    {"blaze#main", 64, 32, 1061, 14},
    {"ghast#main", 64, 32, 1075, 11},
    {"silverfish#main", 64, 32, 1086, 11},
    {"endermite#main", 64, 32, 1097, 5},
    {"phantom#main", 64, 64, 1102, 9},
    {"polar_bear#main", 128, 64, 1111, 7},
    {"polar_bear_baby#main", 64, 64, 1118, 7},
    {"hoglin#main", 128, 64, 1125, 12},
    {"hoglin_baby#main", 64, 64, 1137, 9},
    {"witch#main", 64, 128, 1146, 14},
    {"wolf#main", 64, 32, 1160, 11},
    {"wolf_baby#main", 32, 32, 1171, 11},
    {"enderman#main", 64, 32, 1182, 8},
    {"slime#main", 64, 32, 1190, 5},
    {"slime#outer", 64, 32, 1195, 2},
    {"magma_cube#main", 64, 64, 1197, 10},
    {"wither#main", 64, 64, 1207, 7},
    {"wither#armor", 64, 64, 1214, 7},
    {"wither_skull#main", 64, 64, 1221, 2},
    {"ender_dragon#main", 256, 256, 1223, 37},
    {"guardian#main", 64, 64, 1260, 18},
    {"elder_guardian#main", 64, 64, 1278, 18},
    {"warden#main", 128, 128, 1296, 12},
    {"warden#bioluminescent", 128, 128, 1308, 12},
    {"warden#pulsating_spots", 128, 128, 1320, 12},
    {"warden#tendrils", 128, 128, 1332, 12},
    {"warden#heart", 128, 128, 1344, 12},
    {"shulker#main", 64, 64, 1356, 4},
    {"shulker_box#main", 64, 64, 1360, 3},
    {"end_crystal#main", 64, 32, 1363, 5},
    {"shulker_bullet#main", 64, 32, 1368, 2},
};
static const EmKey EM_KEYS[] = {
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {-0.3926991f, 0.0f, 0.0f}, {-0.3926991f, 0.0f, 0.0f}, 1},
    {0.2083f, {0.3926991f, 0.0f, 0.0f}, {0.3926991f, 0.0f, 0.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.2083f, {0.0f, 1.0f, -2.0f}, {0.0f, 1.0f, -2.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {0.3926991f, 0.0f, 0.0f}, {0.3926991f, 0.0f, 0.0f}, 1},
    {0.25f, {-0.52665186f, 0.0f, 0.0f}, {-0.52665186f, 0.0f, 0.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.25f, {0.0f, 2.0f, -2.0f}, {0.0f, 2.0f, -2.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {-2.100699f, -0.71191055f, 0.36548972f}, {-2.100699f, -0.71191055f, 0.36548972f}, 1},
    {0.1667f, {-1.0674992f, 0.74802756f, 0.20113541f}, {-1.0674992f, 0.74802756f, 0.20113541f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {-4.0f, 0.0f, 5.0f}, {-4.0f, 0.0f, 5.0f}, 1},
    {0.1667f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {-2.100699f, 0.71191055f, -0.36548972f}, {-2.100699f, 0.71191055f, -0.36548972f}, 1},
    {0.1667f, {-1.5707964f, -0.7853982f, 0.0f}, {-1.5707964f, -0.7853982f, 0.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0417f, {4.0f, 0.0f, 5.0f}, {4.0f, 0.0f, 5.0f}, 1},
    {0.1667f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.3333f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.25f, {0.07215907f, 0.01653455f, 0.022155209f}, {0.07215907f, 0.01653455f, 0.022155209f}, 1},
    {0.5f, {0.87266463f, 0.0f, 0.0f}, {0.87266463f, 0.0f, 0.0f}, 1},
    {0.7083f, {0.9504028f, -0.23630622f, -0.31663468f}, {0.9504028f, -0.23630622f, -0.31663468f}, 1},
    {1.0417f, {1.0378499f, -0.19004017f, 0.6247476f}, {1.0378499f, -0.19004017f, 0.6247476f}, 1},
    {1.3333f, {1.4361024f, 0.0f, 0.0f}, {1.4361024f, 0.0f, 0.0f}, 1},
    {1.625f, {0.92914456f, 0.17535584f, -0.5188745f}, {0.92914456f, 0.17535584f, -0.5188745f}, 1},
    {2.2083f, {-0.30922678f, 0.0f, 0.0f}, {-0.30922678f, 0.0f, 0.0f}, 1},
    {2.5417f, {1.9597012f, 0.0f, 0.0f}, {1.9597012f, 0.0f, 0.0f}, 1},
    {2.6667f, {2.0257843f, 0.08928773f, -0.42762607f}, {2.0257843f, 0.08928773f, -0.42762607f}, 1},
    {2.8333f, {2.1216648f, -0.07282352f, 0.34168956f}, {2.1216648f, -0.07282352f, 0.34168956f}, 1},
    {3.0417f, {2.4184835f, 0.08928773f, -0.42762607f}, {2.4184835f, 0.08928773f, -0.42762607f}, 1},
    {3.25f, {2.5143638f, -0.07282352f, 0.34168956f}, {2.5143638f, -0.07282352f, 0.34168956f}, 1},
    {3.375f, {2.5705664f, 0.0f, 0.0f}, {2.5705664f, 0.0f, 0.0f}, 1},
    {3.625f, {2.5705664f, 0.0f, 0.0f}, {2.5705664f, 0.0f, 0.0f}, 1},
    {3.875f, {2.345063f, 0.15378322f, -0.15536432f}, {2.345063f, 0.15378322f, -0.15536432f}, 1},
    {4.0417f, {2.3048759f, -0.14589679f, 0.16938525f}, {2.3048759f, -0.14589679f, 0.16938525f}, 1},
    {4.25f, {2.345063f, 0.15378322f, -0.15536432f}, {2.345063f, 0.15378322f, -0.15536432f}, 1},
    {4.5f, {2.5743606f, 0.0f, 0.0f}, {2.5743606f, 0.0f, 0.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {0.0f, 16.48454f, -6.5784f}, {0.0f, 16.48454f, -6.5784f}, 1},
    {0.7083f, {0.0f, 16.48454f, -6.5784f}, {0.0f, 16.48454f, -6.5784f}, 1},
    {1.0417f, {0.0f, 16.97f, -7.11f}, {0.0f, 16.97f, -7.11f}, 1},
    {1.625f, {0.0f, 13.97f, -7.11f}, {0.0f, 13.97f, -7.11f}, 1},
    {2.2083f, {0.0f, 11.48454f, -0.5784f}, {0.0f, 11.48454f, -0.5784f}, 1},
    {2.5417f, {0.0f, 16.48454f, -6.5784f}, {0.0f, 16.48454f, -6.5784f}, 1},
    {2.6667f, {0.0f, 20.27f, -5.42f}, {0.0f, 20.27f, -5.42f}, 1},
    {3.375f, {0.0f, 21.48454f, -5.5784f}, {0.0f, 21.48454f, -5.5784f}, 1},
    {4.0417f, {0.0f, 22.48454f, -5.5784f}, {0.0f, 22.48454f, -5.5784f}, 1},
    {4.5f, {0.0f, 40.0f, -8.0f}, {0.0f, 40.0f, -8.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.6667f, {0.21816616f, 0.0f, 0.0f}, {0.21816616f, 0.0f, 0.0f}, 1},
    {1.2083f, {0.21816616f, 0.0f, 0.0f}, {0.21816616f, 0.0f, 0.0f}, 1},
    {1.75f, {0.7853982f, 0.0f, 0.0f}, {0.7853982f, 0.0f, 0.0f}, 1},
    {2.375f, {-0.3926991f, 0.0f, 0.0f}, {-0.3926991f, 0.0f, 0.0f}, 1},
    {2.5417f, {1.1780972f, 0.0f, 0.0f}, {1.1780972f, 0.0f, 0.0f}, 1},
    {4.375f, {1.1780972f, 0.0f, 0.0f}, {1.1780972f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {4.375f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.2917f, {-1.1151412f, -0.009077632f, 0.036563076f}, {-1.1151412f, -0.009077632f, 0.036563076f}, 1},
    {0.5f, {-1.1151412f, -0.009077632f, 0.036563076f}, {-1.1151412f, -0.009077632f, 0.036563076f}, 1},
    {0.7083f, {-1.0974381f, 0.26442802f, 0.17408699f}, {-1.0974381f, 0.26442802f, 0.17408699f}, 1},
    {0.9167f, {-1.5173267f, 0.3045645f, 0.0707354f}, {-1.5173267f, 0.3045645f, 0.0707354f}, 1},
    {1.1667f, {-1.5173267f, 0.3045645f, 0.0707354f}, {-1.5173267f, 0.3045645f, 0.0707354f}, 1},
    {1.4583f, {-1.5173267f, 0.3045645f, 0.0707354f}, {-1.5173267f, 0.3045645f, 0.0707354f}, 1},
    {1.6667f, {1.1012748f, 0.15421258f, -0.15206775f}, {1.1012748f, 0.15421258f, -0.15206775f}, 1},
    {1.8333f, {0.6213093f, 0.15421258f, -0.15206775f}, {0.6213093f, 0.15421258f, -0.15206775f}, 1},
    {2.2083f, {-2.6751487f, -0.0005153957f, 0.061496675f}, {-2.6751487f, -0.0005153957f, 0.061496675f}, 1},
    {2.5417f, {-1.5197897f, -0.00045814892f, 0.05466371f}, {-1.5197897f, -0.00045814892f, 0.05466371f}, 1},
    {4.375f, {-2.0943952f, 0.0f, 0.0f}, {-2.0943952f, 0.0f, 0.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {-0.28f, -5.0f, 10.0f}, {-0.28f, -5.0f, 10.0f}, 1},
    {0.7083f, {-1.51f, -4.35f, 4.33f}, {-1.51f, -4.35f, 4.33f}, 1},
    {0.9167f, {-0.6f, -3.61f, 4.63f}, {-0.6f, -3.61f, 4.63f}, 1},
    {1.1667f, {-0.6f, -3.61f, 0.63f}, {-0.6f, -3.61f, 0.63f}, 1},
    {1.6667f, {-2.85f, 0.1f, 3.33f}, {-2.85f, 0.1f, 3.33f}, 1},
    {2.2083f, {-1.0f, 0.0f, 4.0f}, {-1.0f, 0.0f, 4.0f}, 1},
    {4.375f, {0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 4.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {2.0067797f, 0.0f, 0.0f}, {2.0067797f, 0.0f, 0.0f}, 1},
    {0.7083f, {2.0067797f, 0.0f, 0.0f}, {2.0067797f, 0.0f, 0.0f}, 1},
    {3.3333f, {2.0067797f, 0.0f, 0.0f}, {2.0067797f, 0.0f, 0.0f}, 1},
    {3.5833f, {1.5707964f, 0.0f, 0.0f}, {1.5707964f, 0.0f, 0.0f}, 1},
    {3.8333f, {3.0106928f, 0.0f, 0.0f}, {3.0106928f, 0.0f, 0.0f}, 1},
    {4.0833f, {1.5707964f, 0.0f, 0.0f}, {1.5707964f, 0.0f, 0.0f}, 1},
    {4.2917f, {3.4470253f, 0.0f, 0.0f}, {3.4470253f, 0.0f, 0.0f}, 1},
    {4.5f, {1.5707964f, 0.0f, 0.0f}, {1.5707964f, 0.0f, 0.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {0.0f, 14.01f, -2.35f}, {0.0f, 14.01f, -2.35f}, 1},
    {0.7083f, {0.0f, 14.01f, -2.35f}, {0.0f, 14.01f, -2.35f}, 1},
    {3.3333f, {0.0f, 14.01f, -2.35f}, {0.0f, 14.01f, -2.35f}, 1},
    {3.5833f, {0.0f, 5.0f, -4.0f}, {0.0f, 5.0f, -4.0f}, 1},
    {3.8333f, {0.0f, 7.0f, -4.0f}, {0.0f, 7.0f, -4.0f}, 1},
    {4.0833f, {0.0f, 15.5f, -3.76f}, {0.0f, 15.5f, -3.76f}, 1},
    {4.2917f, {0.0f, 28.0f, -5.0f}, {0.0f, 28.0f, -5.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {-1.7768079f, -0.37168303f, 0.5343287f}, {-1.7768079f, -0.37168303f, 0.5343287f}, 1},
    {0.7083f, {-1.7768079f, -0.37168303f, 0.5343287f}, {-1.7768079f, -0.37168303f, 0.5343287f}, 1},
    {1.0f, {0.8509963f, -0.3075167f, 0.1742973f}, {0.8509963f, -0.3075167f, 0.1742973f}, 1},
    {1.1667f, {0.8509963f, -0.3075167f, 0.1742973f}, {0.8509963f, -0.3075167f, 0.1742973f}, 1},
    {1.4583f, {-1.7768079f, -0.37168303f, 0.5343287f}, {-1.7768079f, -0.37168303f, 0.5343287f}, 1},
    {1.75f, {-1.5542147f, -0.07324396f, -0.02580382f}, {-1.5542147f, -0.07324396f, -0.02580382f}, 1},
    {2.2083f, {-2.7629833f, 0.06484247f, -0.02659044f}, {-2.7629833f, 0.06484247f, -0.02659044f}, 1},
    {2.5417f, {-1.5542147f, -0.07324396f, -0.02580382f}, {-1.5542147f, -0.07324396f, -0.02580382f}, 1},
    {4.375f, {-2.0943952f, 0.0f, 0.0f}, {-2.0943952f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.7083f, {2.22f, 0.0f, 0.86f}, {2.22f, 0.0f, 0.86f}, 1},
    {1.0f, {3.12f, 0.0f, 4.29f}, {3.12f, 0.0f, 4.29f}, 1},
    {2.2083f, {1.0f, 0.0f, 4.0f}, {1.0f, 0.0f, 4.0f}, 1},
    {4.375f, {0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 4.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {1.9769343f, 0.0f, 0.0f}, {1.9769343f, 0.0f, 0.0f}, 1},
    {0.7083f, {1.9769343f, 0.0f, 0.0f}, {1.9769343f, 0.0f, 0.0f}, 1},
    {3.3333f, {1.9769343f, 0.0f, 0.0f}, {1.9769343f, 0.0f, 0.0f}, 1},
    {3.5833f, {3.185226f, 0.0f, 0.0f}, {3.185226f, 0.0f, 0.0f}, 1},
    {3.8333f, {2.0943952f, 0.0f, 0.0f}, {2.0943952f, 0.0f, 0.0f}, 1},
    {4.0833f, {3.185226f, 0.0f, 0.0f}, {3.185226f, 0.0f, 0.0f}, 1},
    {4.2917f, {2.0943952f, 0.0f, 0.0f}, {2.0943952f, 0.0f, 0.0f}, 1},
    {4.5f, {1.5707964f, 0.0f, 0.0f}, {1.5707964f, 0.0f, 0.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.5f, {0.0f, 13.98f, -2.37f}, {0.0f, 13.98f, -2.37f}, 1},
    {0.7083f, {0.0f, 13.98f, -2.37f}, {0.0f, 13.98f, -2.37f}, 1},
    {3.3333f, {0.0f, 13.98f, -2.37f}, {0.0f, 13.98f, -2.37f}, 1},
    {3.5833f, {0.0f, 7.0f, -3.0f}, {0.0f, 7.0f, -3.0f}, 1},
    {3.8333f, {0.0f, 9.0f, -3.0f}, {0.0f, 9.0f, -3.0f}, 1},
    {4.0833f, {0.0f, 16.71f, -3.69f}, {0.0f, 16.71f, -3.69f}, 1},
    {4.2917f, {0.0f, 28.0f, -5.0f}, {0.0f, 28.0f, -5.0f}, 0},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, -0.3926991f}, {0.0f, 0.0f, -0.3926991f}, 1},
    {1.2f, {0.0f, 0.0f, -0.1308997f}, {0.0f, 0.0f, -0.1308997f}, 1},
    {1.68f, {0.0f, 0.0f, 0.17453292f}, {0.0f, 0.0f, 0.17453292f}, 1},
    {1.8f, {0.0f, 0.0f, 0.17453292f}, {0.0f, 0.0f, 0.17453292f}, 1},
    {2.28f, {0.0f, 0.0f, 0.17453292f}, {0.0f, 0.0f, 0.17453292f}, 1},
    {2.88f, {0.0f, 0.0f, 0.17453292f}, {0.0f, 0.0f, 0.17453292f}, 1},
    {3.76f, {0.43633232f, 0.0f, -0.1308997f}, {0.43633232f, 0.0f, -0.1308997f}, 1},
    {3.92f, {0.61086524f, 0.0f, -0.1308997f}, {0.61086524f, 0.0f, -0.1308997f}, 1},
    {4.08f, {0.43633232f, 0.0f, -0.1308997f}, {0.43633232f, 0.0f, -0.1308997f}, 1},
    {4.44f, {0.8290314f, 0.0f, 0.0f}, {0.8290314f, 0.0f, 0.0f}, 1},
    {4.56f, {0.8290314f, 0.0f, 0.0f}, {0.8290314f, 0.0f, 0.0f}, 1},
    {4.68f, {0.8290314f, 0.0f, 0.0f}, {0.8290314f, 0.0f, 0.0f}, 1},
    {5.0f, {1.2217305f, 0.0f, 0.04363323f}, {1.2217305f, 0.0f, 0.04363323f}, 1},
    {5.8f, {1.2217305f, 0.0f, 0.04363323f}, {1.2217305f, 0.0f, 0.04363323f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 63.0f, 0.0f}, {0.0f, 63.0f, 0.0f}, 1},
    {0.52f, {0.0f, 56.0f, 0.0f}, {0.0f, 56.0f, 0.0f}, 1},
    {1.2f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.68f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.8f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.28f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.88f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {3.16f, {0.0f, 27.0f, 0.0f}, {0.0f, 27.0f, 0.0f}, 1},
    {3.76f, {0.0f, 14.0f, 0.0f}, {0.0f, 14.0f, 0.0f}, 1},
    {3.92f, {0.0f, 11.0f, 0.0f}, {0.0f, 11.0f, 0.0f}, 1},
    {4.08f, {0.0f, 14.0f, 0.0f}, {0.0f, 14.0f, 0.0f}, 1},
    {4.44f, {0.0f, 6.0f, -3.0f}, {0.0f, 6.0f, -3.0f}, 1},
    {4.56f, {0.0f, 4.0f, -3.0f}, {0.0f, 4.0f, -3.0f}, 1},
    {4.68f, {0.0f, 6.0f, -3.0f}, {0.0f, 6.0f, -3.0f}, 1},
    {5.0f, {0.0f, 3.0f, -4.0f}, {0.0f, 3.0f, -4.0f}, 1},
    {5.8f, {0.0f, 3.0f, -4.0f}, {0.0f, 3.0f, -4.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.92f, {0.012915436f, 0.0f, -0.70476395f}, {0.012915436f, 0.0f, -0.70476395f}, 1},
    {1.16f, {-1.1780972f, 0.0f, -0.04363323f}, {-1.1780972f, 0.0f, -0.04363323f}, 1},
    {1.24f, {-1.1780972f, 0.0f, -0.04363323f}, {-1.1780972f, 0.0f, -0.04363323f}, 1},
    {1.32f, {-0.8290314f, 0.0f, -0.04363323f}, {-0.8290314f, 0.0f, -0.04363323f}, 1},
    {1.4f, {-1.1780972f, 0.0f, -0.04363323f}, {-1.1780972f, 0.0f, -0.04363323f}, 1},
    {1.68f, {-1.1780972f, 0.0f, 0.2617994f}, {-1.1780972f, 0.0f, 0.2617994f}, 1},
    {1.76f, {-1.1780972f, 0.0f, -0.08726646f}, {-1.1780972f, 0.0f, -0.08726646f}, 1},
    {1.84f, {-0.91629785f, 0.0f, -0.08726646f}, {-0.91629785f, 0.0f, -0.08726646f}, 1},
    {1.92f, {-1.1780972f, 0.0f, -0.08726646f}, {-1.1780972f, 0.0f, -0.08726646f}, 1},
    {2.64f, {-0.30543262f, 0.0f, -0.17453292f}, {-0.30543262f, 0.0f, -0.17453292f}, 1},
    {3.76f, {1.2217305f, 0.0f, 0.21816616f}, {1.2217305f, 0.0f, 0.21816616f}, 1},
    {4.04f, {1.2217305f, 0.0f, 0.21816616f}, {1.2217305f, 0.0f, 0.21816616f}, 1},
    {4.12f, {1.3962634f, 0.0f, 0.21816616f}, {1.3962634f, 0.0f, 0.21816616f}, 1},
    {4.24f, {1.2217305f, 0.0f, 0.21816616f}, {1.2217305f, 0.0f, 0.21816616f}, 1},
    {5.0f, {1.3526301f, 0.0f, -0.04363323f}, {1.3526301f, 0.0f, -0.04363323f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {-8.0f, 11.0f, 0.0f}, {-8.0f, 11.0f, 0.0f}, 1},
    {0.92f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.24f, {0.0f, -0.47f, -0.95f}, {0.0f, -0.47f, -0.95f}, 1},
    {1.32f, {0.0f, -0.47f, -0.95f}, {0.0f, -0.47f, -0.95f}, 1},
    {1.4f, {0.0f, -0.47f, -0.95f}, {0.0f, -0.47f, -0.95f}, 1},
    {1.68f, {0.0f, -1.0f, -2.0f}, {0.0f, -1.0f, -2.0f}, 1},
    {1.76f, {0.0f, -1.0f, -2.0f}, {0.0f, -1.0f, -2.0f}, 1},
    {1.84f, {0.0f, -1.0f, -2.0f}, {0.0f, -1.0f, -2.0f}, 1},
    {1.92f, {0.0f, -1.0f, -2.0f}, {0.0f, -1.0f, -2.0f}, 1},
    {2.64f, {0.0f, 2.0f, -2.0f}, {0.0f, 2.0f, -2.0f}, 1},
    {3.76f, {0.0f, 4.0f, 1.0f}, {0.0f, 4.0f, 1.0f}, 1},
    {4.04f, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f}, 1},
    {4.12f, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f}, 1},
    {4.24f, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f}, 1},
    {5.0f, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.12f, {-2.9234264f, -0.30543262f, -0.1308997f}, {-2.9234264f, -0.30543262f, -0.1308997f}, 1},
    {0.6f, {-2.9234264f, -0.30543262f, -0.1308997f}, {-2.9234264f, -0.30543262f, -0.1308997f}, 1},
    {0.88f, {-3.054326f, -0.30543262f, 0.2617994f}, {-3.054326f, -0.30543262f, 0.2617994f}, 1},
    {1.16f, {-3.3161256f, -0.30543262f, 0.08726646f}, {-3.3161256f, -0.30543262f, 0.08726646f}, 1},
    {1.28f, {-1.5707964f, -0.08726646f, 0.08726646f}, {-1.5707964f, -0.08726646f, 0.08726646f}, 1},
    {1.68f, {-1.5707964f, -0.30543262f, -0.21816616f}, {-1.5707964f, -0.30543262f, -0.21816616f}, 1},
    {1.8f, {-1.5707964f, -0.30543262f, -0.21816616f}, {-1.5707964f, -0.30543262f, -0.21816616f}, 1},
    {2.28f, {-1.5707964f, -0.30543262f, -0.21816616f}, {-1.5707964f, -0.30543262f, -0.21816616f}, 1},
    {2.88f, {-1.5707964f, -0.30543262f, -0.21816616f}, {-1.5707964f, -0.30543262f, -0.21816616f}, 1},
    {3.04f, {-1.4187782f, -0.18570304f, -0.24801129f}, {-1.4187782f, -0.18570304f, -0.24801129f}, 1},
    {3.16f, {-1.4573499f, -0.09599311f, -0.27052602f}, {-1.4573499f, -0.09599311f, -0.27052602f}, 1},
    {3.76f, {-1.0908308f, -0.1308997f, 0.08726646f}, {-1.0908308f, -0.1308997f, 0.08726646f}, 1},
    {3.92f, {-1.025381f, -0.06544985f, 0.08726646f}, {-1.025381f, -0.06544985f, 0.08726646f}, 1},
    {4.08f, {-0.9599311f, 0.0f, 0.0f}, {-0.9599311f, 0.0f, 0.0f}, 1},
    {4.44f, {-0.91629785f, 0.0f, 0.08726646f}, {-0.91629785f, 0.0f, 0.08726646f}, 1},
    {4.56f, {-0.87266463f, 0.0f, 0.08726646f}, {-0.87266463f, 0.0f, 0.08726646f}, 1},
    {4.68f, {-0.91629785f, 0.0f, 0.08726646f}, {-0.91629785f, 0.0f, 0.08726646f}, 1},
    {5.0f, {-1.2653637f, -0.04363323f, 0.08726646f}, {-1.2653637f, -0.04363323f, 0.08726646f}, 1},
    {5.56f, {-1.0035644f, -0.079237945f, 0.052185345f}, {-1.0035644f, -0.079237945f, 0.052185345f}, 1},
    {6.08f, {-1.2390091f, -0.1007055f, 0.03106686f}, {-1.2390091f, -0.1007055f, 0.03106686f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.12f, {0.0f, 8.0f, 0.0f}, {0.0f, 8.0f, 0.0f}, 1},
    {0.6f, {0.0f, 8.0f, 0.0f}, {0.0f, 8.0f, 0.0f}, 1},
    {0.88f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.2f, {-2.0f, 0.0f, 0.0f}, {-2.0f, 0.0f, 0.0f}, 1},
    {1.68f, {-4.0f, -3.0f, 0.0f}, {-4.0f, -3.0f, 0.0f}, 1},
    {1.8f, {-4.0f, -3.0f, 0.0f}, {-4.0f, -3.0f, 0.0f}, 1},
    {2.28f, {-4.0f, -3.0f, 0.0f}, {-4.0f, -3.0f, 0.0f}, 1},
    {2.88f, {-4.0f, -3.0f, 0.0f}, {-4.0f, -3.0f, 0.0f}, 1},
    {3.04f, {-3.23f, -5.7f, 4.97f}, {-3.23f, -5.7f, 4.97f}, 1},
    {3.16f, {-1.49f, -2.22f, 5.25f}, {-1.49f, -2.22f, 5.25f}, 1},
    {3.76f, {-1.14f, -1.71f, 1.86f}, {-1.14f, -1.71f, 1.86f}, 1},
    {3.92f, {-1.14f, -1.21f, 3.86f}, {-1.14f, -1.21f, 3.86f}, 1},
    {4.08f, {-1.14f, -2.71f, 4.86f}, {-1.14f, -2.71f, 4.86f}, 1},
    {4.44f, {-1.0f, -1.0f, 3.0f}, {-1.0f, -1.0f, 3.0f}, 1},
    {4.56f, {0.0f, -1.0f, 1.0f}, {0.0f, -1.0f, 1.0f}, 1},
    {4.68f, {0.0f, -1.0f, 3.0f}, {0.0f, -1.0f, 3.0f}, 1},
    {5.0f, {-2.0f, 0.0f, 4.0f}, {-2.0f, 0.0f, 4.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.28f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.88f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {3.36f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {3.84f, {0.34906584f, 0.0f, -0.30543262f}, {0.34906584f, 0.0f, -0.30543262f}, 1},
    {4.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {4.68f, {0.34906584f, 0.0f, 0.0f}, {0.34906584f, 0.0f, 0.0f}, 1},
    {4.84f, {0.17453292f, 0.0f, 0.0f}, {0.17453292f, 0.0f, 0.0f}, 1},
    {5.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.8f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 63.0f, 0.0f}, {0.0f, 63.0f, 0.0f}, 1},
    {0.52f, {0.0f, 56.0f, 0.0f}, {0.0f, 56.0f, 0.0f}, 1},
    {1.2f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.68f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.8f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.28f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.88f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {3.36f, {0.0f, 22.0f, 0.0f}, {0.0f, 22.0f, 0.0f}, 1},
    {3.84f, {-4.0f, -2.0f, -7.0f}, {-4.0f, -2.0f, -7.0f}, 1},
    {4.0f, {-4.0f, 0.0f, -5.0f}, {-4.0f, 0.0f, -5.0f}, 1},
    {4.68f, {-4.0f, 0.0f, -9.0f}, {-4.0f, 0.0f, -9.0f}, 1},
    {4.84f, {-2.0f, -2.0f, -3.5f}, {-2.0f, -2.0f, -3.5f}, 1},
    {5.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.8f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.2f, {-2.661627f, 0.04363323f, 0.1308997f}, {-2.661627f, 0.04363323f, 0.1308997f}, 1},
    {1.68f, {-3.1415927f, 0.21816616f, -0.17453292f}, {-3.1415927f, 0.21816616f, -0.17453292f}, 1},
    {1.8f, {-1.5707964f, 0.21816616f, -0.17453292f}, {-1.5707964f, 0.21816616f, -0.17453292f}, 1},
    {2.28f, {-1.5707964f, 0.21816616f, -0.17453292f}, {-1.5707964f, 0.21816616f, -0.17453292f}, 1},
    {2.88f, {-1.5707964f, 0.21816616f, -0.17453292f}, {-1.5707964f, 0.21816616f, -0.17453292f}, 1},
    {3.08f, {-1.6580628f, 0.21816616f, -0.17453292f}, {-1.6580628f, 0.21816616f, -0.17453292f}, 1},
    {3.24f, {-1.4648548f, 0.06859144f, 0.0996583f}, {-1.4648548f, 0.06859144f, 0.0996583f}, 1},
    {3.36f, {-1.3962634f, 0.1308997f, 0.30543262f}, {-1.3962634f, 0.1308997f, 0.30543262f}, 1},
    {3.76f, {-1.1780972f, 0.04363323f, 0.0f}, {-1.1780972f, 0.04363323f, 0.0f}, 1},
    {4.08f, {-1.1780972f, 0.04363323f, 0.0f}, {-1.1780972f, 0.04363323f, 0.0f}, 1},
    {4.44f, {-0.9599311f, 0.04363323f, 0.0f}, {-0.9599311f, 0.04363323f, 0.0f}, 1},
    {4.56f, {-1.0471976f, 0.04363323f, 0.0f}, {-1.0471976f, 0.04363323f, 0.0f}, 1},
    {4.68f, {-0.9599311f, 0.04363323f, 0.0f}, {-0.9599311f, 0.04363323f, 0.0f}, 1},
    {5.0f, {-1.1780972f, 0.0f, 0.0f}, {-1.1780972f, 0.0f, 0.0f}, 1},
    {5.56f, {-0.8805186f, 0.0f, 0.046949357f}, {-0.8805186f, 0.0f, 0.046949357f}, 1},
    {6.08f, {-1.0946705f, 0.0f, 0.07504916f}, {-1.0946705f, 0.0f, 0.07504916f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.2f, {0.0f, 21.0f, 9.0f}, {0.0f, 21.0f, 9.0f}, 1},
    {1.68f, {2.0f, 2.0f, 0.0f}, {2.0f, 2.0f, 0.0f}, 1},
    {1.8f, {2.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, 1},
    {2.28f, {2.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, 1},
    {2.88f, {2.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, 1},
    {3.08f, {2.0f, 2.0f, 0.0f}, {2.0f, 2.0f, 0.0f}, 1},
    {3.24f, {2.0f, -2.71f, 3.86f}, {2.0f, -2.71f, 3.86f}, 1},
    {3.36f, {2.0f, -1.0f, 5.0f}, {2.0f, -1.0f, 5.0f}, 1},
    {3.76f, {2.0f, -3.0f, 3.0f}, {2.0f, -3.0f, 3.0f}, 1},
    {4.08f, {2.0f, -3.0f, 3.0f}, {2.0f, -3.0f, 3.0f}, 1},
    {4.44f, {2.67f, -4.0f, 0.0f}, {2.67f, -4.0f, 0.0f}, 1},
    {4.56f, {2.67f, 0.0f, 0.0f}, {2.67f, 0.0f, 0.0f}, 1},
    {4.68f, {2.67f, -4.0f, 0.0f}, {2.67f, -4.0f, 0.0f}, 1},
    {5.0f, {0.67f, -3.0f, 4.0f}, {0.67f, -3.0f, 4.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.52f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.28f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.88f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {3.36f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {4.32f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {4.48f, {0.9599311f, 0.0f, 0.0f}, {0.9599311f, 0.0f, 0.0f}, 1},
    {4.6f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.8f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 63.0f, 0.0f}, {0.0f, 63.0f, 0.0f}, 1},
    {0.52f, {0.0f, 56.0f, 0.0f}, {0.0f, 56.0f, 0.0f}, 1},
    {1.2f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.68f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {1.8f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.28f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {2.88f, {0.0f, 32.0f, 0.0f}, {0.0f, 32.0f, 0.0f}, 1},
    {3.36f, {0.0f, 22.0f, 0.0f}, {0.0f, 22.0f, 0.0f}, 1},
    {3.76f, {0.0f, 12.28f, 2.48f}, {0.0f, 12.28f, 2.48f}, 1},
    {3.92f, {0.0f, 9.28f, 2.48f}, {0.0f, 9.28f, 2.48f}, 1},
    {4.08f, {0.0f, 12.28f, 2.48f}, {0.0f, 12.28f, 2.48f}, 1},
    {4.32f, {0.0f, 4.14f, 4.14f}, {0.0f, 4.14f, 4.14f}, 1},
    {4.48f, {0.0f, 0.57f, -8.43f}, {0.0f, 0.57f, -8.43f}, 1},
    {4.6f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {5.8f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {6.64f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.24f, {-0.43633232f, 0.0f, 0.0f}, {-0.43633232f, 0.0f, 0.0f}, 1},
    {1.6f, {0.567232f, 0.0f, -0.1308997f}, {0.567232f, 0.0f, -0.1308997f}, 1},
    {1.84f, {0.6689847f, 0.0f, 0.052185345f}, {0.6689847f, 0.0f, 0.052185345f}, 1},
    {2.08f, {0.7150614f, 0.0f, -0.07504916f}, {0.7150614f, 0.0f, -0.07504916f}, 1},
    {2.36f, {0.7751007f, 0.0f, 0.109781206f}, {0.7751007f, 0.0f, 0.109781206f}, 1},
    {3.0f, {0.8290314f, 0.0f, 0.0f}, {0.8290314f, 0.0f, 0.0f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.24f, {0.0f, 1.0f, 3.0f}, {0.0f, 1.0f, 3.0f}, 1},
    {1.6f, {0.0f, 3.0f, -6.0f}, {0.0f, 3.0f, -6.0f}, 1},
    {3.0f, {0.0f, 3.0f, -6.0f}, {0.0f, 3.0f, -6.0f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.24f, {-0.567232f, 0.0f, 0.0f}, {-0.567232f, 0.0f, 0.0f}, 1},
    {1.6f, {-0.567232f, 0.0f, -0.47996554f}, {-0.567232f, 0.0f, -0.47996554f}, 1},
    {1.8f, {-0.567232f, 0.0f, 0.4537856f}, {-0.567232f, 0.0f, 0.4537856f}, 1},
    {2.04f, {-0.567232f, 0.0f, -0.47996554f}, {-0.567232f, 0.0f, -0.47996554f}, 1},
    {2.44f, {-0.567232f, 0.0f, 0.4537856f}, {-0.567232f, 0.0f, 0.4537856f}, 1},
    {2.84f, {-0.08726646f, 0.0f, -0.21816616f}, {-0.08726646f, 0.0f, -0.21816616f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.24f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.6f, {0.0f, 2.0f, -6.0f}, {0.0f, 2.0f, -6.0f}, 1},
    {2.2f, {0.0f, 2.0f, -6.0f}, {0.0f, 2.0f, -6.0f}, 1},
    {2.48f, {0.0f, 2.0f, -6.0f}, {0.0f, 2.0f, -6.0f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.72f, {-2.1816616f, 0.0f, 0.34906584f}, {-2.1816616f, 0.0f, 0.34906584f}, 1},
    {1.24f, {-1.3308135f, -0.30543262f, -0.1308997f}, {-1.3308135f, -0.30543262f, -0.1308997f}, 1},
    {1.48f, {1.0908308f, 0.7417649f, -0.21816616f}, {1.0908308f, 0.7417649f, -0.21816616f}, 1},
    {2.48f, {0.65449846f, 0.47996554f, -0.47996554f}, {0.65449846f, 0.47996554f, -0.47996554f}, 1},
    {2.88f, {0.43633232f, 0.3211406f, -0.5235988f}, {0.43633232f, 0.3211406f, -0.5235988f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.72f, {-3.0f, 2.0f, 0.0f}, {-3.0f, 2.0f, 0.0f}, 1},
    {1.48f, {-4.0f, 2.0f, 0.0f}, {-4.0f, 2.0f, 0.0f}, 1},
    {2.48f, {-4.0f, 2.0f, 0.0f}, {-4.0f, 2.0f, 0.0f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.72f, {-2.0943952f, 0.0f, -0.34906584f}, {-2.0943952f, 0.0f, -0.34906584f}, 1},
    {1.24f, {-1.3526301f, 0.06544985f, 0.2617994f}, {-1.3526301f, 0.06544985f, 0.2617994f}, 1},
    {1.48f, {1.1780972f, -0.567232f, 0.34906584f}, {1.1780972f, -0.567232f, 0.34906584f}, 1},
    {2.48f, {0.65449846f, -0.567232f, 0.43633232f}, {0.65449846f, -0.567232f, 0.43633232f}, 1},
    {2.88f, {0.48171088f, -0.2984513f, 0.567232f}, {0.48171088f, -0.2984513f, 0.567232f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.72f, {3.0f, 2.0f, 0.0f}, {3.0f, 2.0f, 0.0f}, 1},
    {1.48f, {4.0f, 2.0f, 0.0f}, {4.0f, 2.0f, 0.0f}, 1},
    {2.48f, {4.0f, 2.0f, 0.0f}, {4.0f, 2.0f, 0.0f}, 1},
    {4.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.56f, {0.30543262f, 0.567232f, 0.0f}, {0.30543262f, 0.567232f, 0.0f}, 1},
    {0.96f, {0.0f, 0.567232f, 0.0f}, {0.0f, 0.567232f, 0.0f}, 1},
    {2.2f, {0.17453292f, 0.0f, 0.0f}, {0.17453292f, 0.0f, 0.0f}, 1},
    {2.8f, {0.17453292f, -0.5235988f, 0.0f}, {0.17453292f, -0.5235988f, 0.0f}, 1},
    {3.32f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.68f, {0.0f, 0.6981317f, 0.0f}, {0.0f, 0.6981317f, 0.0f}, 1},
    {0.96f, {-0.3926991f, 0.6981317f, 0.0f}, {-0.3926991f, 0.6981317f, 0.0f}, 1},
    {1.24f, {0.0f, 0.34906584f, 0.0f}, {0.0f, 0.34906584f, 0.0f}, 1},
    {1.52f, {-0.61086524f, 0.34906584f, 0.0f}, {-0.61086524f, 0.34906584f, 0.0f}, 1},
    {1.76f, {0.0f, 0.34906584f, 0.0f}, {0.0f, 0.34906584f, 0.0f}, 1},
    {2.28f, {0.0f, -0.34906584f, 0.0f}, {0.0f, -0.34906584f, 0.0f}, 1},
    {2.88f, {0.0f, -0.34906584f, 0.0f}, {0.0f, -0.34906584f, 0.0f}, 1},
    {3.32f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.96f, {-0.2617994f, 0.0f, 0.0f}, {-0.2617994f, 0.0f, 0.0f}, 1},
    {2.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.76f, {0.30543262f, 0.0f, 0.0f}, {0.30543262f, 0.0f, 0.0f}, 1},
    {3.32f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.96f, {0.30543262f, 0.0f, 0.0f}, {0.30543262f, 0.0f, 0.0f}, 1},
    {2.2f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.76f, {-0.2617994f, 0.0f, 0.0f}, {-0.2617994f, 0.0f, 0.0f}, 1},
    {3.32f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.0833f, {0.8290314f, 0.0f, 0.0f}, {0.8290314f, 0.0f, 0.0f}, 1},
    {1.625f, {0.9599311f, 0.0f, 0.0f}, {0.9599311f, 0.0f, 0.0f}, 1},
    {1.9167f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.0f, {-0.567232f, 0.0f, 0.0f}, {-0.567232f, 0.0f, 0.0f}, 1},
    {2.4583f, {-0.567232f, 0.0f, 0.0f}, {-0.567232f, 0.0f, 0.0f}, 1},
    {2.7083f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.875f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.0833f, {0.0f, 3.0f, 0.0f}, {0.0f, 3.0f, 0.0f}, 1},
    {1.625f, {0.0f, 4.0f, -1.0f}, {0.0f, 4.0f, -1.0f}, 1},
    {1.9167f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.7083f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {2.875f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.0f, {1.1780972f, 0.0f, 0.0f}, {1.1780972f, 0.0f, 0.0f}, 1},
    {1.75f, {1.3962634f, 0.0f, 0.0f}, {1.3962634f, 0.0f, 0.0f}, 1},
    {1.9167f, {-0.7853982f, 0.0f, 0.0f}, {-0.7853982f, 0.0f, 0.0f}, 1},
    {2.5f, {-0.7853982f, 0.0f, 0.0f}, {-0.7853982f, 0.0f, 0.0f}, 1},
    {2.7083f, {-0.7853982f, 0.0f, 0.0f}, {-0.7853982f, 0.0f, 0.0f}, 1},
    {2.875f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.9167f, {0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, -3.0f}, 1},
    {2.5f, {0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, -3.0f}, 1},
    {2.7083f, {0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, -3.0f}, 1},
    {2.875f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.875f, {-0.59004235f, 0.56392604f, 0.12007813f}, {-0.59004235f, 0.56392604f, 0.12007813f}, 1},
    {1.1667f, {-0.31203467f, 0.60425305f, 0.85563594f}, {-0.31203467f, 0.60425305f, 0.85563594f}, 1},
    {1.3333f, {-0.31203467f, 0.60425305f, 0.85563594f}, {-0.31203467f, 0.60425305f, 0.85563594f}, 1},
    {1.6667f, {-0.895475f, 0.56392604f, 0.12007813f}, {-0.895475f, 0.56392604f, 0.12007813f}, 1},
    {1.8333f, {0.6154797f, 0.5235988f, -0.6154797f}, {0.6154797f, 0.5235988f, -0.6154797f}, 1},
    {1.9167f, {1.2872647f, 0.2285177f, -0.3351936f}, {1.2872647f, 0.2285177f, -0.3351936f}, 1},
    {2.5f, {1.2872647f, 0.2285177f, -0.3351936f}, {1.2872647f, 0.2285177f, -0.3351936f}, 1},
    {2.75f, {1.0159061f, 0.36837617f, -0.50136507f}, {1.0159061f, 0.36837617f, -0.50136507f}, 1},
    {3.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.8333f, {-3.0f, 0.0f, 0.0f}, {-3.0f, 0.0f, 0.0f}, 1},
    {2.75f, {-3.0f, 0.0f, 0.0f}, {-3.0f, 0.0f, 0.0f}, 1},
    {3.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.5417f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.7917f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.875f, {0.0f, -2.1816616f, 0.0f}, {0.0f, -2.1816616f, 0.0f}, 1},
    {2.5f, {0.0f, -2.1816616f, 0.0f}, {0.0f, -2.1816616f, 0.0f}, 1},
    {2.6667f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.875f, {-0.7380402f, -0.57069004f, -0.08741046f}, {-0.7380402f, -0.57069004f, -0.08741046f}, 1},
    {1.1667f, {-0.5207638f, -0.6177813f, -0.7903006f}, {-0.5207638f, -0.6177813f, -0.7903006f}, 1},
    {1.3333f, {-0.5207638f, -0.6177813f, -0.7903006f}, {-0.5207638f, -0.6177813f, -0.7903006f}, 1},
    {1.6667f, {-1.261639f, -0.57069004f, -0.08741046f}, {-1.261639f, -0.57069004f, -0.08741046f}, 1},
    {1.8333f, {0.6154797f, -0.5235988f, 0.6154797f}, {0.6154797f, -0.5235988f, 0.6154797f}, 1},
    {1.9167f, {1.2872647f, -0.2285177f, 0.3351936f}, {1.2872647f, -0.2285177f, 0.3351936f}, 1},
    {2.5f, {1.2872647f, -0.2285177f, 0.3351936f}, {1.2872647f, -0.2285177f, 0.3351936f}, 1},
    {2.75f, {1.0159061f, -0.36837617f, 0.50136507f}, {1.0159061f, -0.36837617f, 0.50136507f}, 1},
    {3.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.8333f, {3.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}, 1},
    {2.75f, {3.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}, 1},
    {3.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.5417f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.7917f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
    {1.875f, {0.0f, 2.1816616f, 0.0f}, {0.0f, 2.1816616f, 0.0f}, 1},
    {2.5f, {0.0f, 2.1816616f, 0.0f}, {0.0f, 2.1816616f, 0.0f}, 1},
    {2.6667f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1},
};
static const EmChan EM_CHANS[] = {
    {"body", 1, 0, 4},
    {"body", 0, 4, 4},
    {"head", 1, 8, 4},
    {"head", 0, 12, 4},
    {"left_arm", 1, 16, 4},
    {"left_arm", 0, 20, 4},
    {"right_arm", 1, 24, 4},
    {"right_arm", 0, 28, 4},
    {"body", 1, 32, 19},
    {"body", 0, 51, 11},
    {"head", 1, 62, 7},
    {"head", 0, 69, 2},
    {"left_arm", 1, 71, 12},
    {"left_arm", 0, 83, 8},
    {"left_leg", 1, 91, 9},
    {"left_leg", 0, 100, 8},
    {"right_arm", 1, 108, 10},
    {"right_arm", 0, 118, 5},
    {"right_leg", 1, 123, 9},
    {"right_leg", 0, 132, 8},
    {"body", 1, 140, 16},
    {"body", 0, 156, 17},
    {"head", 1, 173, 18},
    {"head", 0, 191, 17},
    {"left_arm", 1, 208, 22},
    {"left_arm", 0, 230, 19},
    {"left_leg", 1, 249, 12},
    {"left_leg", 0, 261, 15},
    {"right_arm", 1, 276, 19},
    {"right_arm", 0, 295, 17},
    {"right_leg", 1, 312, 11},
    {"right_leg", 0, 323, 17},
    {"body", 1, 340, 8},
    {"body", 0, 348, 5},
    {"head", 1, 353, 8},
    {"head", 0, 361, 6},
    {"left_arm", 1, 367, 7},
    {"left_arm", 0, 374, 5},
    {"right_arm", 1, 379, 7},
    {"right_arm", 0, 386, 5},
    {"body", 1, 391, 6},
    {"head", 1, 397, 9},
    {"left_arm", 1, 406, 5},
    {"right_arm", 1, 411, 5},
    {"body", 1, 416, 8},
    {"body", 0, 424, 6},
    {"head", 1, 430, 7},
    {"head", 0, 437, 5},
    {"left_arm", 1, 442, 10},
    {"left_arm", 0, 452, 4},
    {"left_ribcage", 1, 456, 6},
    {"right_arm", 1, 462, 10},
    {"right_arm", 0, 472, 4},
    {"right_ribcage", 1, 476, 6},
};
static const EmKfAnim EM_KFANIMS[] = {
    {"warden_warden_attack", 0.33333f, 0, 0, 8},
    {"warden_warden_dig", 5.0f, 0, 8, 12},
    {"warden_warden_emerge", 6.68f, 0, 20, 12},
    {"warden_warden_roar", 4.2f, 0, 32, 8},
    {"warden_warden_sniff", 4.16f, 0, 40, 4},
    {"warden_warden_sonic_boom", 3.0f, 0, 44, 10},
};
/* EM_GENERATED_END */

#define EM_NLAYERS ((int)(sizeof(EM_LAYERS) / sizeof(EM_LAYERS[0])))
#define EM_MAX_PARTS 48
enum { EM_X, EM_Y, EM_Z, EM_RX, EM_RY, EM_RZ, EM_SX, EM_SY, EM_SZ };

typedef struct {
    float v[EM_MAX_PARTS][9];
    uint64_t hidden;             /* ModelPart.visible = false: bit per part (the part and its children are not drawn) */
} EmPose;

static const EmLayer *em_layer(const char *name)
{
    int i;

    for (i = 0; i < EM_NLAYERS; i++) if (strcmp(EM_LAYERS[i].name, name) == 0) return &EM_LAYERS[i];
    return NULL;
}

/* index of the part called name inside the layer (0 = the root), -1 when there is none */
static int em_p(const EmLayer *L, const char *name)
{
    int i;

    for (i = 1; i < L->nparts; i++) if (strcmp(EM_PARTS[L->part0 + i].name, name) == 0) return i;
    return -1;
}

static const EmPart *em_part(const EmLayer *L, int i) { return &EM_PARTS[L->part0 + i]; }

/* ModelPart.resetPose of every part */
static void em_pose_reset(const EmLayer *L, EmPose *po)
{
    int i, k;

    po->hidden = 0;
    for (i = 0; i < L->nparts && i < EM_MAX_PARTS; i++) for (k = 0; k < 9; k++) po->v[i][k] = EM_PARTS[L->part0 + i].pose[k];
}

/* "a/b/c" path of a part: how the oracle names it ("-" for the root) */
static void em_part_path(const EmLayer *L, int i, char *out, size_t n)
{
    int chain[16], depth = 0;
    size_t len = 0;

    if (i == 0) { snprintf(out, n, "-"); return; }
    while (i > 0 && depth < 16) { chain[depth++] = i; i = EM_PARTS[L->part0 + i].parent - L->part0; }
    out[0] = '\0';
    while (depth > 0) {
        const char *nm = EM_PARTS[L->part0 + chain[--depth]].name;

        len += (size_t)snprintf(out + len, n - len, "%s%s", len > 0U ? "/" : "", nm);
    }
}

/* ---- cuboids (ModelPart.Cube and Polygon) ---- */

typedef struct {
    float v[4][5];               /* x y z u v of the four vertices */
    float n[3];
} EmPoly;

/* Direction ordinals */
enum { EM_DOWN, EM_UP, EM_NORTH, EM_SOUTH, EM_WEST, EM_EAST };

/* ModelPart.Cube: the polygons DOWN, UP, WEST, NORTH, EAST, SOUTH of the visible faces; n of them. */
static int em_cube_polys(const EmLayer *L, const EmCube *c, EmPoly out[6])
{
    float xs = (float)L->texw * c->tsu, ys = (float)L->texh * c->tsv;
    float minX = c->x, minY = c->y, minZ = c->z;
    float maxX = minX + c->w, maxY = minY + c->h, maxZ = minZ + c->d;
    float u0 = (float)(int)c->u, u1 = u0 + c->d, u2 = u0 + c->d + c->w, u22 = u0 + c->d + c->w + c->w;
    float u3 = u0 + c->d + c->w + c->d, u4 = u0 + c->d + c->w + c->d + c->w;
    float v0 = (float)(int)c->v, v1 = v0 + c->d, v2 = v0 + c->d + c->h;
    float t[4][3], l[4][3];
    const float *fv[6][4];
    float fuv[6][4];
    static const int order[6] = {EM_DOWN, EM_UP, EM_WEST, EM_NORTH, EM_EAST, EM_SOUTH};
    static const float nrm[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
    int pos = 0, k, i;

    minX -= c->gx; minY -= c->gy; minZ -= c->gz;
    maxX += c->gx; maxY += c->gy; maxZ += c->gz;
    if (c->mirror) { float tmp = maxX; maxX = minX; minX = tmp; }
    t[0][0] = minX; t[0][1] = minY; t[0][2] = minZ;
    t[1][0] = maxX; t[1][1] = minY; t[1][2] = minZ;
    t[2][0] = maxX; t[2][1] = maxY; t[2][2] = minZ;
    t[3][0] = minX; t[3][1] = maxY; t[3][2] = minZ;
    l[0][0] = minX; l[0][1] = minY; l[0][2] = maxZ;
    l[1][0] = maxX; l[1][1] = minY; l[1][2] = maxZ;
    l[2][0] = maxX; l[2][1] = maxY; l[2][2] = maxZ;
    l[3][0] = minX; l[3][1] = maxY; l[3][2] = maxZ;
    /* indexed by Direction ordinal */
    fv[EM_DOWN][0] = l[1]; fv[EM_DOWN][1] = l[0]; fv[EM_DOWN][2] = t[0]; fv[EM_DOWN][3] = t[1];
    fv[EM_UP][0] = t[2]; fv[EM_UP][1] = t[3]; fv[EM_UP][2] = l[3]; fv[EM_UP][3] = l[2];
    fv[EM_WEST][0] = t[0]; fv[EM_WEST][1] = l[0]; fv[EM_WEST][2] = l[3]; fv[EM_WEST][3] = t[3];
    fv[EM_NORTH][0] = t[1]; fv[EM_NORTH][1] = t[0]; fv[EM_NORTH][2] = t[3]; fv[EM_NORTH][3] = t[2];
    fv[EM_EAST][0] = l[1]; fv[EM_EAST][1] = t[1]; fv[EM_EAST][2] = t[2]; fv[EM_EAST][3] = l[2];
    fv[EM_SOUTH][0] = l[0]; fv[EM_SOUTH][1] = l[1]; fv[EM_SOUTH][2] = l[2]; fv[EM_SOUTH][3] = l[3];
    fuv[EM_DOWN][0] = u1; fuv[EM_DOWN][1] = v0; fuv[EM_DOWN][2] = u2; fuv[EM_DOWN][3] = v1;
    fuv[EM_UP][0] = u2; fuv[EM_UP][1] = v1; fuv[EM_UP][2] = u22; fuv[EM_UP][3] = v0;
    fuv[EM_WEST][0] = u0; fuv[EM_WEST][1] = v1; fuv[EM_WEST][2] = u1; fuv[EM_WEST][3] = v2;
    fuv[EM_NORTH][0] = u1; fuv[EM_NORTH][1] = v1; fuv[EM_NORTH][2] = u2; fuv[EM_NORTH][3] = v2;
    fuv[EM_EAST][0] = u2; fuv[EM_EAST][1] = v1; fuv[EM_EAST][2] = u3; fuv[EM_EAST][3] = v2;
    fuv[EM_SOUTH][0] = u3; fuv[EM_SOUTH][1] = v1; fuv[EM_SOUTH][2] = u4; fuv[EM_SOUTH][3] = v2;
    for (k = 0; k < 6; k++) {
        int dir = order[k];
        EmPoly *p;
        float pu0, pv0, pu1, pv1;

        if ((c->faces & (1 << dir)) == 0) continue;
        p = &out[pos++];
        pu0 = fuv[dir][0]; pv0 = fuv[dir][1]; pu1 = fuv[dir][2]; pv1 = fuv[dir][3];
        for (i = 0; i < 4; i++) { p->v[i][0] = fv[dir][i][0]; p->v[i][1] = fv[dir][i][1]; p->v[i][2] = fv[dir][i][2]; }
        p->v[0][3] = pu1 / xs; p->v[0][4] = pv0 / ys;
        p->v[1][3] = pu0 / xs; p->v[1][4] = pv0 / ys;
        p->v[2][3] = pu0 / xs; p->v[2][4] = pv1 / ys;
        p->v[3][3] = pu1 / xs; p->v[3][4] = pv1 / ys;
        p->n[0] = nrm[dir][0]; p->n[1] = nrm[dir][1]; p->n[2] = nrm[dir][2];
        if (c->mirror) {
            float tmp[5];
            int a;

            if (dir == EM_WEST || dir == EM_EAST) { p->n[0] = -p->n[0]; }
            for (a = 0; a < 2; a++) {
                memcpy(tmp, p->v[a], sizeof(tmp));
                memcpy(p->v[a], p->v[3 - a], sizeof(tmp));
                memcpy(p->v[3 - a], tmp, sizeof(tmp));
            }
        }
    }
    return pos;
}

/* ---- the render state setupAnim reads (the fields of the LivingEntityRenderState family) ---- */

typedef struct {
    float xRot, yRot;                       /* head, relative to the body (degrees) */
    float walkAnimationPos, walkAnimationSpeed;
    float ageInTicks, ageScale, scale;
    int isBaby;
    float headEatPositionScale, headEatAngleScale;     /* SheepRenderState */
    float flap, flapSpeed;                              /* ChickenRenderState */
    float swelling;                                     /* CreeperRenderState */
    int isUnhappy;                                      /* VillagerRenderState */
    int isInWater, isMoving, isOnLand, isLayingEgg, hasEgg;   /* LivingEntityRenderState.isInWater, DolphinRenderState, TurtleRenderState */
    float tentacleAngle, xBodyRot, zBodyRot;            /* SquidRenderState */
    float attackTicksRemaining; int offerFlowerTick;    /* IronGolemRenderState */
    float flapTime;                                     /* PhantomRenderState */
    float standScale;                                   /* PolarBearRenderState */
    int attackAnimationRemainingTicks;                  /* HoglinRenderState */
    int entityId, isHoldingItem;                        /* WitchRenderState */
    int isAngry, isSitting, isCreepy;                   /* WolfRenderState, EndermanRenderState */
    float tailAngle, headRollAngle, shakeAnim;          /* WolfRenderState */
    float cubeSize, squish;                             /* SlimeRenderState */
    float bodyRot, xHeadRots[2], yHeadRots[2], invulnerableTicks; int isPowered;   /* WitherRenderState (bodyRot: LivingEntityRenderState) */
    float spikesAnimation, tailAnimation, eyeX, eyeY; int eyeLook;   /* GuardianRenderState; eyeX/eyeY: the look-at block of GuardianModel.setupAnim, computed by the caller */
    float peekAmount, yHeadRot, yBodyRot;               /* ShulkerRenderState */
    int showsBottom;                                    /* EndCrystalRenderState */
    float deathTime, partialTicks; int isLandingOrTakingOff; double distanceToEgg;   /* EnderDragonRenderState (isSitting, flapTime above) */
    double histY[64]; float histYRot[64];               /* DragonFlightHistory: the sample `delay` ticks back */
    float tendrilAnimation, heartAnimation; int kfOn[6], kfStart[6];   /* WardenRenderState: AnimationState of attack, sonic boom, dig, emerge, roar, sniff */
    PmState hm;                                         /* HumanoidRenderState */
} EmState;

typedef void (*EmAnimFn)(const EmLayer *L, EmPose *po, const EmState *s);

#define EM_RAD (3.14159265358979323846f / 180.0f)

/* QuadrupedModel.setupAnim (pig, cow, mooshroom) */
static void em_anim_quadruped(const EmLayer *L, EmPose *po, const EmState *s)
{
    int head = em_p(L, "head"), rh = em_p(L, "right_hind_leg"), lh = em_p(L, "left_hind_leg");
    int rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg");
    float pos = s->walkAnimationPos, spd = s->walkAnimationSpeed;

    po->v[head][EM_RX] = s->xRot * (float)(3.14159265358979323846 / 180.0);
    po->v[head][EM_RY] = s->yRot * (float)(3.14159265358979323846 / 180.0);
    po->v[rh][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
    po->v[lh][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
    po->v[rf][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
    po->v[lf][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
}

/* SheepModel / SheepFurModel.setupAnim: the quadruped, then the head dips to eat */
static void em_anim_sheep(const EmLayer *L, EmPose *po, const EmState *s)
{
    int head = em_p(L, "head");

    em_anim_quadruped(L, po, s);
    po->v[head][EM_Y] = po->v[head][EM_Y] + s->headEatPositionScale * 9.0f * s->ageScale;
    po->v[head][EM_RX] = s->headEatAngleScale;
}

/* ChickenModel.setupAnim (+ AdultChickenModel's head) */
static void em_anim_chicken(const EmLayer *L, EmPose *po, const EmState *s)
{
    int rl = em_p(L, "right_leg"), ll = em_p(L, "left_leg"), rw = em_p(L, "right_wing"), lw = em_p(L, "left_wing");
    int head = em_p(L, "head");
    float flapAngle = (pm_sin((double)s->flap) + 1.0f) * s->flapSpeed;
    float pos = s->walkAnimationPos, spd = s->walkAnimationSpeed;

    po->v[rl][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
    po->v[ll][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
    po->v[rw][EM_RZ] = flapAngle;
    po->v[lw][EM_RZ] = -flapAngle;
    if (head >= 0) {
        po->v[head][EM_RX] = s->xRot * (float)(3.14159265358979323846 / 180.0);
        po->v[head][EM_RY] = s->yRot * (float)(3.14159265358979323846 / 180.0);
    }
}

/* CreeperModel.setupAnim */
static void em_anim_creeper(const EmLayer *L, EmPose *po, const EmState *s)
{
    /* CreeperModel's constructor assigns the fields crosswise (leftHindLeg = "right_hind_leg" ...) */
    int head = em_p(L, "head"), rh = em_p(L, "left_hind_leg"), lh = em_p(L, "right_hind_leg");
    int rf = em_p(L, "left_front_leg"), lf = em_p(L, "right_front_leg");
    float pos = s->walkAnimationPos, spd = s->walkAnimationSpeed;

    po->v[head][EM_RY] = s->yRot * (float)(3.14159265358979323846 / 180.0);
    po->v[head][EM_RX] = s->xRot * (float)(3.14159265358979323846 / 180.0);
    po->v[rh][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
    po->v[lh][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
    po->v[rf][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
    po->v[lf][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
}

/* SpiderModel.setupAnim */
static void em_anim_spider(const EmLayer *L, EmPose *po, const EmState *s)
{
    int head = em_p(L, "head");
    int rh = em_p(L, "right_hind_leg"), lh = em_p(L, "left_hind_leg");
    int rmh = em_p(L, "right_middle_hind_leg"), lmh = em_p(L, "left_middle_hind_leg");
    int rmf = em_p(L, "right_middle_front_leg"), lmf = em_p(L, "left_middle_front_leg");
    int rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg");
    float pos = s->walkAnimationPos * 0.6662f, spd = s->walkAnimationSpeed;
    float swingHind = -(pm_cos((double)(pos * 2.0f + 0.0f)) * 0.4f) * spd;
    float swingMiddleHind = -(pm_cos((double)(pos * 2.0f + PM_PI)) * 0.4f) * spd;
    float swingMiddleFront = -(pm_cos((double)(pos * 2.0f + (float)(3.14159265358979323846 / 2))) * 0.4f) * spd;
    float swingFront = -(pm_cos((double)(pos * 2.0f + (float)(3.14159265358979323846 * 3.0 / 2.0))) * 0.4f) * spd;
    float stepHind = fabsf(pm_sin((double)(pos + 0.0f)) * 0.4f) * spd;
    float stepMiddleHind = fabsf(pm_sin((double)(pos + PM_PI)) * 0.4f) * spd;
    float stepMiddleFront = fabsf(pm_sin((double)(pos + (float)(3.14159265358979323846 / 2))) * 0.4f) * spd;
    float stepFront = fabsf(pm_sin((double)(pos + (float)(3.14159265358979323846 * 3.0 / 2.0))) * 0.4f) * spd;

    po->v[head][EM_RY] = s->yRot * (float)(3.14159265358979323846 / 180.0);
    po->v[head][EM_RX] = s->xRot * (float)(3.14159265358979323846 / 180.0);
    po->v[rh][EM_RY] += swingHind;  po->v[lh][EM_RY] -= swingHind;
    po->v[rmh][EM_RY] += swingMiddleHind;  po->v[lmh][EM_RY] -= swingMiddleHind;
    po->v[rmf][EM_RY] += swingMiddleFront;  po->v[lmf][EM_RY] -= swingMiddleFront;
    po->v[rf][EM_RY] += swingFront;  po->v[lf][EM_RY] -= swingFront;
    po->v[rh][EM_RZ] += stepHind;  po->v[lh][EM_RZ] -= stepHind;
    po->v[rmh][EM_RZ] += stepMiddleHind;  po->v[lmh][EM_RZ] -= stepMiddleHind;
    po->v[rmf][EM_RZ] += stepMiddleFront;  po->v[lmf][EM_RZ] -= stepMiddleFront;
    po->v[rf][EM_RZ] += stepFront;  po->v[lf][EM_RZ] -= stepFront;
}

/* VillagerModel.setupAnim (the baby model shares it) */
static void em_anim_villager(const EmLayer *L, EmPose *po, const EmState *s)
{
    int head = em_p(L, "head"), rl = em_p(L, "right_leg"), ll = em_p(L, "left_leg");

    if (head >= 0) {
        po->v[head][EM_RY] = s->yRot * (float)(3.14159265358979323846 / 180.0);
        po->v[head][EM_RX] = s->xRot * (float)(3.14159265358979323846 / 180.0);
        if (s->isUnhappy) {
            po->v[head][EM_RZ] = 0.3f * pm_sin((double)(0.45f * s->ageInTicks));
            po->v[head][EM_RX] = 0.4f;
        } else {
            po->v[head][EM_RZ] = 0.0f;
        }
    }
    po->v[rl][EM_RX] = pm_cos((double)(s->walkAnimationPos * 0.6662f)) * 1.4f * s->walkAnimationSpeed * 0.5f;
    po->v[ll][EM_RX] = pm_cos((double)(s->walkAnimationPos * 0.6662f + PM_PI)) * 1.4f * s->walkAnimationSpeed * 0.5f;
    po->v[rl][EM_RY] = 0.0f;
    po->v[ll][EM_RY] = 0.0f;
}

/* HumanoidModel.setupAnim through the player's port: the pose of the six moving parts goes to the parts of
 * the layer by name (hat and the like follow their parent). */
static void em_anim_humanoid(const EmLayer *L, EmPose *po, const EmState *s)
{
    static const char *const names[PM_NPARTS] = {"head", "body", "right_arm", "left_arm", "right_leg", "left_leg"};
    PmPose pp;
    PmState st = s->hm;
    int i, k;

    for (i = 0; i < PM_NPARTS; i++) {
        int pi = em_p(L, names[i]);

        if (pi < 0) { pp.p[i].x = pp.p[i].y = pp.p[i].z = pp.p[i].rx = pp.p[i].ry = pp.p[i].rz = 0.0f; continue; }
        pp.p[i].x = po->v[pi][EM_X]; pp.p[i].y = po->v[pi][EM_Y]; pp.p[i].z = po->v[pi][EM_Z];
        pp.p[i].rx = po->v[pi][EM_RX]; pp.p[i].ry = po->v[pi][EM_RY]; pp.p[i].rz = po->v[pi][EM_RZ];
    }
    st.keepPose = 1;
    st.xRot = s->xRot; st.yRot = s->yRot;
    st.walkPos = s->walkAnimationPos; st.walkSpeed = s->walkAnimationSpeed;
    st.ageInTicks = s->ageInTicks; st.ageScale = s->ageScale;
    pm_setup_anim(&st, &pp);
    for (i = 0; i < PM_NPARTS; i++) {
        int pi = em_p(L, names[i]);

        if (pi < 0) continue;
        po->v[pi][EM_X] = pp.p[i].x; po->v[pi][EM_Y] = pp.p[i].y; po->v[pi][EM_Z] = pp.p[i].z;
        po->v[pi][EM_RX] = pp.p[i].rx; po->v[pi][EM_RY] = pp.p[i].ry; po->v[pi][EM_RZ] = pp.p[i].rz;
    }
    (void)k;
}

/* CodModel.setupAnim */
static void em_anim_cod(const EmLayer *L, EmPose *po, const EmState *s)
{
    int tf = em_p(L, "tail_fin");
    float amp = s->isInWater ? 1.0f : 1.5f;

    if (tf >= 0) po->v[tf][EM_RY] = -amp * 0.45f * pm_sin((double)(0.6f * s->ageInTicks));
}

/* TropicalFishSmallModel / TropicalFishLargeModel.setupAnim */
static void em_anim_tropical(const EmLayer *L, EmPose *po, const EmState *s)
{
    int t = em_p(L, "tail");
    float amp = s->isInWater ? 1.0f : 1.5f;

    if (t >= 0) po->v[t][EM_RY] = -amp * 0.45f * pm_sin((double)(0.6f * s->ageInTicks));
}

/* SalmonModel.setupAnim */
static void em_anim_salmon(const EmLayer *L, EmPose *po, const EmState *s)
{
    int bb = em_p(L, "body_back");
    float amp = 1.0f, ang = 1.0f;

    if (!s->isInWater) { amp = 1.3f; ang = 1.7f; }
    if (bb >= 0) po->v[bb][EM_RY] = -amp * 0.25f * pm_sin((double)(ang * 0.6f * s->ageInTicks));
}

/* PufferfishBigModel / PufferfishMidModel / PufferfishSmallModel.setupAnim */
static void em_anim_puffer(const EmLayer *L, EmPose *po, const EmState *s)
{
    int r = em_p(L, "right_blue_fin"), l = em_p(L, "left_blue_fin");

    if (r < 0) { r = em_p(L, "right_fin"); l = em_p(L, "left_fin"); }
    if (r >= 0) po->v[r][EM_RZ] = -0.2f + 0.4f * pm_sin((double)(s->ageInTicks * 0.2f));
    if (l >= 0) po->v[l][EM_RZ] = 0.2f - 0.4f * pm_sin((double)(s->ageInTicks * 0.2f));
}

/* TadpoleModel.setupAnim */
static void em_anim_tadpole(const EmLayer *L, EmPose *po, const EmState *s)
{
    int t = em_p(L, "tail");
    float amp = s->isInWater ? 1.0f : 1.5f;

    if (t >= 0) po->v[t][EM_RY] = -amp * 0.25f * pm_sin((double)(0.3f * s->ageInTicks));
}

/* SquidModel.setupAnim */
static void em_anim_squid(const EmLayer *L, EmPose *po, const EmState *s)
{
    char name[16];
    int i;

    for (i = 0; i < 8; i++) {
        int t;

        snprintf(name, sizeof(name), "tentacle%d", i);
        t = em_p(L, name);
        if (t >= 0) po->v[t][EM_RX] = s->tentacleAngle;
    }
}

/* DolphinModel.setupAnim */
static void em_anim_dolphin(const EmLayer *L, EmPose *po, const EmState *s)
{
    int body = em_p(L, "body"), tail = em_p(L, "tail"), tf = em_p(L, "tail_fin");

    po->v[body][EM_RX] = s->xRot * EM_RAD;
    po->v[body][EM_RY] = s->yRot * EM_RAD;
    if (s->isMoving) {
        po->v[body][EM_RX] = po->v[body][EM_RX] + (-0.05f - 0.05f * pm_cos((double)(s->ageInTicks * 0.3f)));
        po->v[tail][EM_RX] = -0.1f * pm_cos((double)(s->ageInTicks * 0.3f));
        po->v[tf][EM_RX] = -0.2f * pm_cos((double)(s->ageInTicks * 0.3f));
    }
}

/* TurtleModel.setupAnim: the quadruped, then the legs by where the turtle is */
static void em_anim_turtle(const EmLayer *L, EmPose *po, const EmState *s)
{
    int rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg"), rh = em_p(L, "right_hind_leg"), lh = em_p(L, "left_hind_leg");
    float pos = s->walkAnimationPos, spd = s->walkAnimationSpeed;

    em_anim_quadruped(L, po, s);
    if (em_p(L, "egg_belly") >= 0 && s->hasEgg) po->v[0][EM_Y] -= 1.0f;   /* AdultTurtleModel: the egg belly is shown, the model sinks */
    if (s->isOnLand) {
        float layEgg = s->isLayingEgg ? 4.0f : 1.0f, layAmp = s->isLayingEgg ? 2.0f : 1.0f;
        float swingPos = pos * 5.0f;
        float frontSwing = pm_cos((double)(layEgg * swingPos)), hindSwing = pm_cos((double)swingPos);

        po->v[rf][EM_RY] = -frontSwing * 8.0f * spd * layAmp;
        po->v[lf][EM_RY] = frontSwing * 8.0f * spd * layAmp;
        po->v[rh][EM_RY] = -hindSwing * 3.0f * spd;
        po->v[lh][EM_RY] = hindSwing * 3.0f * spd;
    } else {
        float swingScale = 0.5f * spd;
        float swing = pm_cos((double)(pos * 0.6662f * 0.6f)) * swingScale;

        po->v[rh][EM_RX] = swing;
        po->v[lh][EM_RX] = -swing;
        po->v[rf][EM_RZ] = -swing;
        po->v[lf][EM_RZ] = swing;
    }
}

static void em_anim_none(const EmLayer *L, EmPose *po, const EmState *s) { (void)L; (void)po; (void)s; }


/* ---- B batch: golems, nether and end mobs, wolf, bears ---- */


/* Mth.triangleWave */
static float em_tri_wave(float index, float period)
{
    return (fabsf(fmodf(index, period) - period * 0.5f) - period * 0.25f) / (period * 0.25f);
}

/* IronGolemModel.setupAnim */
static void em_anim_irongolem(const EmLayer *L, EmPose *po, const EmState *s)
{
    int ra = em_p(L, "right_arm"), la = em_p(L, "left_arm"), rl = em_p(L, "right_leg"), ll = em_p(L, "left_leg"), hd = em_p(L, "head");
    float spd = s->walkAnimationSpeed, pos = s->walkAnimationPos;

    if (s->attackTicksRemaining > 0.0f) {
        po->v[ra][EM_RX] = -2.0f + 1.5f * em_tri_wave(s->attackTicksRemaining, 10.0f);
        po->v[la][EM_RX] = -2.0f + 1.5f * em_tri_wave(s->attackTicksRemaining, 10.0f);
    } else if (s->offerFlowerTick > 0) {
        po->v[ra][EM_RX] = -0.8f + 0.025f * em_tri_wave((float)s->offerFlowerTick, 70.0f);
        po->v[la][EM_RX] = 0.0f;
    } else {
        po->v[ra][EM_RX] = (-0.2f + 1.5f * em_tri_wave(pos, 13.0f)) * spd;
        po->v[la][EM_RX] = (-0.2f - 1.5f * em_tri_wave(pos, 13.0f)) * spd;
    }
    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
    po->v[rl][EM_RX] = -1.5f * em_tri_wave(pos, 13.0f) * spd;
    po->v[ll][EM_RX] = 1.5f * em_tri_wave(pos, 13.0f) * spd;
    po->v[rl][EM_RY] = 0.0f;
    po->v[ll][EM_RY] = 0.0f;
}

/* SnowGolemModel.setupAnim */
static void em_anim_snowgolem(const EmLayer *L, EmPose *po, const EmState *s)
{
    int hd = em_p(L, "head"), ub = em_p(L, "upper_body"), la = em_p(L, "left_arm"), ra = em_p(L, "right_arm");
    float sn, cs;

    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
    po->v[ub][EM_RY] = s->yRot * EM_RAD * 0.25f;
    sn = pm_sin((double)po->v[ub][EM_RY]);
    cs = pm_cos((double)po->v[ub][EM_RY]);
    po->v[la][EM_RY] = po->v[ub][EM_RY];
    po->v[ra][EM_RY] = po->v[ub][EM_RY] + PM_PI;
    po->v[la][EM_X] = cs * 5.0f;
    po->v[la][EM_Z] = -sn * 5.0f;
    po->v[ra][EM_X] = -cs * 5.0f;
    po->v[ra][EM_Z] = sn * 5.0f;
}

/* BlazeModel.setupAnim */
static void em_anim_blaze(const EmLayer *L, EmPose *po, const EmState *s)
{
    int hd = em_p(L, "head"), i;
    float angle = s->ageInTicks * PM_PI * -0.1f;

    for (i = 0; i < 12; i++) {
        char nm[16];
        int pi;

        snprintf(nm, sizeof(nm), "part%d", i);
        pi = em_p(L, nm);
        if (pi < 0) continue;
        if (i < 4) {
            po->v[pi][EM_Y] = -2.0f + pm_cos((double)(((float)(i * 2) + s->ageInTicks) * 0.25f));
            po->v[pi][EM_X] = pm_cos((double)angle) * 9.0f;
            po->v[pi][EM_Z] = pm_sin((double)angle) * 9.0f;
        } else if (i < 8) {
            if (i == 4) angle = (float)(3.14159265358979323846 / 4) + s->ageInTicks * PM_PI * 0.03f;
            po->v[pi][EM_Y] = 2.0f + pm_cos((double)(((float)(i * 2) + s->ageInTicks) * 0.25f));
            po->v[pi][EM_X] = pm_cos((double)angle) * 7.0f;
            po->v[pi][EM_Z] = pm_sin((double)angle) * 7.0f;
        } else {
            if (i == 8) angle = 0.47123894f + s->ageInTicks * PM_PI * -0.05f;
            po->v[pi][EM_Y] = 11.0f + pm_cos((double)(((float)i * 1.5f + s->ageInTicks) * 0.5f));
            po->v[pi][EM_X] = pm_cos((double)angle) * 5.0f;
            po->v[pi][EM_Z] = pm_sin((double)angle) * 5.0f;
        }
        angle += (float)(3.14159265358979323846 / 2);   /* the oracle spaces the rods a quarter turn apart */
    }
    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
}

/* GhastModel.animateTentacles */
static void em_anim_ghast(const EmLayer *L, EmPose *po, const EmState *s)
{
    int i;

    for (i = 0; i < 9; i++) {
        char nm[16];
        int pi;

        snprintf(nm, sizeof(nm), "tentacle%d", i);
        pi = em_p(L, nm);
        if (pi >= 0) po->v[pi][EM_RX] = 0.2f * pm_sin((double)(s->ageInTicks * 0.3f + (float)i)) + 0.4f;
    }
}

/* SilverfishModel.setupAnim / EndermiteModel.setupAnim */
static void em_anim_segments(const EmLayer *L, EmPose *po, const EmState *s, int fish)
{
    int i, n = fish ? 7 : 4, seg[7];
    float ry = fish ? 0.05f : 0.01f, sx = fish ? 0.2f : 0.1f;

    for (i = 0; i < n; i++) {
        char nm[16];
        float ph, d = (float)abs(i - 2);

        snprintf(nm, sizeof(nm), "segment%d", i);
        seg[i] = em_p(L, nm);
        if (seg[i] < 0) continue;
        ph = s->ageInTicks * 0.9f + (float)i * 0.15f * PM_PI;
        po->v[seg[i]][EM_RY] = pm_cos((double)ph) * PM_PI * ry * (float)(1 + abs(i - 2));
        po->v[seg[i]][EM_X] = pm_sin((double)ph) * PM_PI * sx * d;
    }
    if (fish) {
        int l0 = em_p(L, "layer0"), l1 = em_p(L, "layer1"), l2 = em_p(L, "layer2");

        po->v[l0][EM_RY] = po->v[seg[2]][EM_RY];
        po->v[l1][EM_RY] = po->v[seg[4]][EM_RY];
        po->v[l1][EM_X] = po->v[seg[4]][EM_X];
        po->v[l2][EM_RY] = po->v[seg[1]][EM_RY];
        po->v[l2][EM_X] = po->v[seg[1]][EM_X];
    }
}
static void em_anim_silverfish(const EmLayer *L, EmPose *po, const EmState *s) { em_anim_segments(L, po, s, 1); }
static void em_anim_endermite(const EmLayer *L, EmPose *po, const EmState *s) { em_anim_segments(L, po, s, 0); }

/* PhantomModel.setupAnim */
static void em_anim_phantom(const EmLayer *L, EmPose *po, const EmState *s)
{
    int lb = em_p(L, "left_wing_base"), lt = em_p(L, "left_wing_tip"), rb = em_p(L, "right_wing_base"), rt = em_p(L, "right_wing_tip");
    int tb = em_p(L, "tail_base"), tt = em_p(L, "tail_tip");
    float anim = s->flapTime * 7.448451f * EM_RAD;

    po->v[lb][EM_RZ] = pm_cos((double)anim) * 16.0f * EM_RAD;
    po->v[lt][EM_RZ] = pm_cos((double)anim) * 16.0f * EM_RAD;
    po->v[rb][EM_RZ] = -po->v[lb][EM_RZ];
    po->v[rt][EM_RZ] = -po->v[lt][EM_RZ];
    po->v[tb][EM_RX] = -(5.0f + pm_cos((double)(anim * 2.0f)) * 5.0f) * EM_RAD;
    po->v[tt][EM_RX] = -(5.0f + pm_cos((double)(anim * 2.0f)) * 5.0f) * EM_RAD;
}

/* PolarBearModel.setupAnim (QuadrupedModel, then the standing pose) */
static void em_anim_polarbear(const EmLayer *L, EmPose *po, const EmState *s)
{
    int bd = em_p(L, "body"), hd = em_p(L, "head"), rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg");
    float ss = s->standScale * s->standScale, ag = s->ageScale;

    em_anim_quadruped(L, po, s);
    po->v[bd][EM_RX] -= ss * PM_PI * 0.35f;
    po->v[bd][EM_Y] += ss * ag * 2.0f;
    po->v[rf][EM_Y] -= ss * ag * 20.0f;
    po->v[rf][EM_Z] += ss * ag * 4.0f;
    po->v[rf][EM_RX] -= ss * PM_PI * 0.45f;
    po->v[lf][EM_Y] = po->v[rf][EM_Y];
    po->v[lf][EM_Z] = po->v[rf][EM_Z];
    po->v[lf][EM_RX] -= ss * PM_PI * 0.45f;
    po->v[hd][EM_Y] -= ss * 24.0f;
    po->v[hd][EM_Z] += ss * 13.0f;
    po->v[hd][EM_RX] += ss * PM_PI * 0.15f;
}

/* HoglinModel.setupAnim (+ BabyHoglinModel.animateHeadbutt) */
static void em_anim_hoglin_x(const EmLayer *L, EmPose *po, const EmState *s, int baby)
{
    int re = em_p(L, "right_ear"), le = em_p(L, "left_ear"), hd = em_p(L, "head");
    int rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg"), rh = em_p(L, "right_hind_leg"), lh = em_p(L, "left_hind_leg");
    float spd = s->walkAnimationSpeed, pos = s->walkAnimationPos, f;

    po->v[re][EM_RZ] = (float)(-3.14159265358979323846 * 2.0 / 9.0) - spd * pm_sin((double)pos);
    po->v[le][EM_RZ] = (float)(3.14159265358979323846 * 2.0 / 9.0) + spd * pm_sin((double)pos);
    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    f = 1.0f - fabsf((float)(10 - 2 * s->attackAnimationRemainingTicks)) / 10.0f;
    po->v[hd][EM_RX] = 0.87266463f + (-(float)(3.14159265358979323846 / 9.0) - 0.87266463f) * f;   /* Mth.lerp */
    if (baby) po->v[hd][EM_Y] += f * 2.5f;
    po->v[rf][EM_RX] = pm_cos((double)pos) * 1.2f * spd;
    po->v[lf][EM_RX] = pm_cos((double)(pos + PM_PI)) * 1.2f * spd;
    po->v[rh][EM_RX] = po->v[lf][EM_RX];
    po->v[lh][EM_RX] = po->v[rf][EM_RX];
}
static void em_anim_hoglin(const EmLayer *L, EmPose *po, const EmState *s) { em_anim_hoglin_x(L, po, s, 0); }
static void em_anim_hoglin_baby(const EmLayer *L, EmPose *po, const EmState *s) { em_anim_hoglin_x(L, po, s, 1); }

/* WitchModel.setupAnim */
static void em_anim_witch(const EmLayer *L, EmPose *po, const EmState *s)
{
    int hd = em_p(L, "head"), rl = em_p(L, "right_leg"), ll = em_p(L, "left_leg"), nose = em_p(L, "nose");
    float speed = 0.01f * (float)(s->entityId % 10);

    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
    po->v[rl][EM_RX] = pm_cos((double)(s->walkAnimationPos * 0.6662f)) * 1.4f * s->walkAnimationSpeed * 0.5f;
    po->v[ll][EM_RX] = pm_cos((double)(s->walkAnimationPos * 0.6662f + PM_PI)) * 1.4f * s->walkAnimationSpeed * 0.5f;
    po->v[nose][EM_RX] = pm_sin((double)(s->ageInTicks * speed)) * 4.5f * EM_RAD;
    po->v[nose][EM_RZ] = pm_cos((double)(s->ageInTicks * speed)) * 2.5f * EM_RAD;
    if (s->isHoldingItem) {
        po->v[nose][EM_X] = 0.0f; po->v[nose][EM_Y] = 1.0f; po->v[nose][EM_Z] = -1.5f;
        po->v[nose][EM_RX] = -0.9f;
    }
}

/* WolfRenderState.getBodyRollAngle */
static float em_wolf_roll(const EmState *s, float offset)
{
    float p = (s->shakeAnim + offset) / 1.8f;

    p = p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p;
    return pm_sin((double)(p * PM_PI)) * pm_sin((double)(p * PM_PI * 11.0f)) * 0.15f * PM_PI;
}

/* WolfModel / AdultWolfModel / BabyWolfModel.setupAnim */
static void em_anim_wolf(const EmLayer *L, EmPose *po, const EmState *s)
{
    int hd = em_p(L, "head"), bd = em_p(L, "body"), tl = em_p(L, "tail");
    int rh = em_p(L, "right_hind_leg"), lh = em_p(L, "left_hind_leg"), rf = em_p(L, "right_front_leg"), lf = em_p(L, "left_front_leg");
    int ub = em_p(L, "upper_body"), rhd = em_p(L, "real_head"), rtl = em_p(L, "real_tail");
    float pos = s->walkAnimationPos, spd = s->walkAnimationSpeed, a = s->ageScale;

    po->v[tl][EM_RY] = s->isAngry ? 0.0f : pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
    if (s->isSitting) {
        po->v[bd][EM_Y] += 4.0f * a; po->v[bd][EM_Z] -= 2.0f * a;
        po->v[bd][EM_RX] = (float)(3.14159265358979323846 / 4);
        po->v[tl][EM_Y] += 9.0f * a; po->v[tl][EM_Z] -= 2.0f * a;
        po->v[rh][EM_Y] += 6.7f * a; po->v[rh][EM_Z] -= 5.0f * a; po->v[rh][EM_RX] = (float)(3.14159265358979323846 * 3.0 / 2.0);
        po->v[lh][EM_Y] += 6.7f * a; po->v[lh][EM_Z] -= 5.0f * a; po->v[lh][EM_RX] = (float)(3.14159265358979323846 * 3.0 / 2.0);
        po->v[rf][EM_RX] = 5.811947f; po->v[rf][EM_X] += 0.01f * a; po->v[rf][EM_Y] += 1.0f * a;
        po->v[lf][EM_RX] = 5.811947f; po->v[lf][EM_X] -= 0.01f * a; po->v[lf][EM_Y] += 1.0f * a;
        if (ub >= 0) {
            po->v[ub][EM_Y] += 2.0f;
            po->v[ub][EM_RX] = (float)(3.14159265358979323846 * 2.0 / 5.0);
            po->v[ub][EM_RY] = 0.0f;
        } else {
            po->v[bd][EM_RX] -= (float)(3.14159265358979323846 / 2);   /* BabyWolfModel: the source shows "xRot--", the oracle a quarter turn */
        }
    } else {
        po->v[rh][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
        po->v[lh][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
        po->v[rf][EM_RX] = pm_cos((double)(pos * 0.6662f + PM_PI)) * 1.4f * spd;
        po->v[lf][EM_RX] = pm_cos((double)(pos * 0.6662f)) * 1.4f * spd;
    }
    po->v[bd][EM_RZ] = em_wolf_roll(s, -0.16f);
    if (rhd >= 0) {
        po->v[rhd][EM_RZ] = s->headRollAngle + em_wolf_roll(s, 0.0f);
        po->v[ub][EM_RZ] = em_wolf_roll(s, -0.08f);
        po->v[rtl][EM_RZ] = em_wolf_roll(s, -0.2f);
    } else {
        po->v[hd][EM_RZ] = s->headRollAngle + em_wolf_roll(s, 0.0f);
        po->v[tl][EM_RZ] = em_wolf_roll(s, -0.2f);
    }
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[tl][EM_RX] = s->tailAngle;
}

/* EndermanModel.setupAnim (HumanoidModel, then the arm and leg clamps; the carried block is not drawn) */
static float em_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void em_anim_enderman(const EmLayer *L, EmPose *po, const EmState *s)
{
    int ra = em_p(L, "right_arm"), la = em_p(L, "left_arm"), rl = em_p(L, "right_leg"), ll = em_p(L, "left_leg");
    int hd = em_p(L, "head"), hat = em_p(L, "hat");

    em_anim_humanoid(L, po, s);
    po->v[ra][EM_RX] = em_clampf(po->v[ra][EM_RX] * 0.5f, -0.4f, 0.4f);
    po->v[la][EM_RX] = em_clampf(po->v[la][EM_RX] * 0.5f, -0.4f, 0.4f);
    po->v[rl][EM_RX] = em_clampf(po->v[rl][EM_RX] * 0.5f, -0.4f, 0.4f);
    po->v[ll][EM_RX] = em_clampf(po->v[ll][EM_RX] * 0.5f, -0.4f, 0.4f);
    if (s->isCreepy) {
        po->v[hd][EM_Y] -= 5.0f;
        if (hat >= 0) po->v[hat][EM_Y] += 5.0f;
    }
}

/* ---- the BOSSES batch: wither, ender dragon, guardians, warden, shulker, end crystal (setupAnim ports) ---- */

/* the row of a part, or a scratch row when the layer does not have it (a layer that retains only some parts) */
static float *em_row(EmPose *po, int pi)
{
    static float scratch[9];

    return pi >= 0 ? po->v[pi] : scratch;
}

/* Mth.catmullrom */
static float em_catmull(float a, float p0, float p1, float p2, float p3)
{
    return 0.5f * (2.0f * p1 + (p2 - p0) * a + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * a * a + (3.0f * p1 - p0 - 3.0f * p2 + p3) * a * a * a);
}

static const EmKfAnim *em_kf_find(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(EM_KFANIMS) / sizeof(EM_KFANIMS[0]); i++) if (strcmp(EM_KFANIMS[i].name, name) == 0) return &EM_KFANIMS[i];
    return NULL;
}

/* KeyframeAnimation.apply(AnimationState, ageInTicks): every channel adds its interpolated vector to the part's position,
 * rotation or scale (the animation runs after setupAnim) */
static void em_kf_apply(const EmLayer *L, EmPose *po, const char *name, int on, int startTick, float ageInTicks)
{
    const EmKfAnim *a = em_kf_find(name);
    long millis;
    float secs;
    int c;

    if (a == NULL || !on) return;
    millis = (long)((ageInTicks - (float)startTick) * 50.0f);
    secs = (float)millis / 1000.0f;
    if (a->looping) secs = fmodf(secs, a->length);
    for (c = 0; c < a->nchans; c++) {
        const EmChan *ch = &EM_CHANS[a->chan0 + c];
        const EmKey *k = &EM_KEYS[ch->key0];
        int pi = em_p(L, ch->bone), lo = 0, len = ch->nkeys, prev, next, i;
        float alpha, v[3];
        const EmKey *pf, *nf;

        if (pi < 0) continue;
        while (len > 0) {   /* Mth.binarySearch(0, n, i -> secs <= keyframes[i].timestamp()) */
            int half = len / 2, mid = lo + half;

            if (secs <= k[mid].t) len = half;
            else { lo = mid + 1; len -= half + 1; }
        }
        prev = lo - 1 > 0 ? lo - 1 : 0;
        next = prev + 1 < ch->nkeys - 1 ? prev + 1 : ch->nkeys - 1;
        pf = &k[prev]; nf = &k[next];
        alpha = next != prev ? pm_clamp((secs - pf->t) / (nf->t - pf->t), 0.0f, 1.0f) : 0.0f;
        if (nf->catmull) {
            const EmKey *k0 = &k[prev - 1 > 0 ? prev - 1 : 0], *k3 = &k[next + 1 < ch->nkeys - 1 ? next + 1 : ch->nkeys - 1];

            for (i = 0; i < 3; i++) v[i] = em_catmull(alpha, k0->post[i], pf->post[i], nf->post[i], k3->post[i]);
        } else {
            for (i = 0; i < 3; i++) v[i] = pf->post[i] + (nf->pre[i] - pf->post[i]) * alpha;
        }
        for (i = 0; i < 3; i++) po->v[pi][(ch->target == 0 ? EM_X : ch->target == 1 ? EM_RX : EM_SX) + i] += v[i];
    }
}

/* WitherBossModel.setupAnim (the layer of the swirl armour is the same model) */
static void em_wither_head(EmPose *po, int hd, const EmState *s, int idx)
{
    if (hd < 0) return;
    po->v[hd][EM_RY] = (s->yHeadRots[idx] - s->bodyRot) * EM_RAD;
    po->v[hd][EM_RX] = s->xHeadRots[idx] * EM_RAD;
}

static void em_anim_wither(const EmLayer *L, EmPose *po, const EmState *s)
{
    int rib = em_p(L, "ribcage"), tail = em_p(L, "tail"), ch = em_p(L, "center_head");
    float anim = pm_cos((double)(s->ageInTicks * 0.1f));

    em_wither_head(po, em_p(L, "right_head"), s, 0);
    em_wither_head(po, em_p(L, "left_head"), s, 1);
    po->v[rib][EM_RX] = (0.065f + 0.05f * anim) * PM_PI;
    po->v[tail][EM_X] = -2.0f;
    po->v[tail][EM_Y] = 6.9f + pm_cos((double)po->v[rib][EM_RX]) * 10.0f;
    po->v[tail][EM_Z] = -0.5f + pm_sin((double)po->v[rib][EM_RX]) * 10.0f;
    po->v[tail][EM_RX] = (0.265f + 0.1f * anim) * PM_PI;
    po->v[ch][EM_RY] = s->yRot * EM_RAD;
    po->v[ch][EM_RX] = s->xRot * EM_RAD;
}

/* SkullModel.setupAnim (the wither skull) */
static void em_anim_skull(const EmLayer *L, EmPose *po, const EmState *s)
{
    int hd = em_p(L, "head");

    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
}

/* ShulkerBulletModel.setupAnim */
static void em_anim_shulker_bullet(const EmLayer *L, EmPose *po, const EmState *s)
{
    int m = em_p(L, "main");

    po->v[m][EM_RY] = s->yRot * EM_RAD;
    po->v[m][EM_RX] = s->xRot * EM_RAD;
}

/* ShulkerModel.setupAnim */
static void em_anim_shulker(const EmLayer *L, EmPose *po, const EmState *s)
{
    int lid = em_p(L, "lid"), hd = em_p(L, "head");
    float bs = (0.5f + s->peekAmount) * PM_PI, q = -1.0f + pm_sin((double)bs), extra = 0.0f;

    if (bs > PM_PI) extra = pm_sin((double)(s->ageInTicks * 0.1f)) * 0.7f;
    po->v[lid][EM_X] = 0.0f;
    po->v[lid][EM_Y] = 16.0f + pm_sin((double)bs) * 8.0f + extra;
    po->v[lid][EM_Z] = 0.0f;
    po->v[lid][EM_RY] = s->peekAmount > 0.3f ? q * q * q * q * PM_PI * 0.125f : 0.0f;
    if (hd >= 0) {
        po->v[hd][EM_RX] = s->xRot * EM_RAD;
        po->v[hd][EM_RY] = (s->yHeadRot - 180.0f - s->yBodyRot) * EM_RAD;
    }
}

/* GuardianModel.setupAnim */
static void em_anim_guardian(const EmLayer *L, EmPose *po, const EmState *s)
{
    static const float SX[12] = {0.0f, 0.0f, 8.0f, -8.0f, -8.0f, 8.0f, 8.0f, -8.0f, 0.0f, 0.0f, 8.0f, -8.0f};
    static const float SY[12] = {-8.0f, -8.0f, -8.0f, -8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 8.0f, 8.0f};
    static const float SZ[12] = {8.0f, -8.0f, 0.0f, 0.0f, -8.0f, -8.0f, 8.0f, 8.0f, 8.0f, -8.0f, 0.0f, 0.0f};
    int hd = em_p(L, "head"), eye = em_p(L, "eye"), i;
    float withdrawal = (1.0f - s->spikesAnimation) * 0.55f, swim = s->tailAnimation;

    po->v[hd][EM_RY] = s->yRot * EM_RAD;
    po->v[hd][EM_RX] = s->xRot * EM_RAD;
    for (i = 0; i < 12; i++) {
        char nm[16];
        int pi;
        float off = 1.0f + pm_cos((double)(s->ageInTicks * 1.5f + (float)i)) * 0.01f - withdrawal;

        snprintf(nm, sizeof(nm), "spike%d", i);
        pi = em_p(L, nm);
        if (pi < 0) continue;
        po->v[pi][EM_X] = SX[i] * off;
        po->v[pi][EM_Y] = 16.0f + SY[i] * off;
        po->v[pi][EM_Z] = SZ[i] * off;
    }
    if (s->eyeLook && eye >= 0) {
        po->v[eye][EM_Y] = s->eyeY;
        po->v[eye][EM_X] = s->eyeX;
    }
    po->v[em_p(L, "tail0")][EM_RY] = pm_sin((double)swim) * PM_PI * 0.05f;
    po->v[em_p(L, "tail1")][EM_RY] = pm_sin((double)swim) * PM_PI * 0.1f;
    po->v[em_p(L, "tail2")][EM_RY] = pm_sin((double)swim) * PM_PI * 0.15f;
}

/* EnderDragonRenderState.getHistoricalPos(delay): DragonFlightHistory.get(delay, partialTicks) */
static void em_dragon_hist(const EmState *s, int delay, double *y, float *yRot)
{
    double y0 = s->histY[(delay + 1) & 63], y1 = s->histY[delay & 63];

    *y = y0 + (double)s->partialTicks * (y1 - y0);
    *yRot = pm_rot_lerp(s->partialTicks, s->histYRot[(delay + 1) & 63], s->histYRot[delay & 63]);
}

/* EnderDragonRenderState.getHeadPartYOffset */
static float em_dragon_head_y(const EmState *s, int part, double bodyY, double partY)
{
    double r;

    if (s->isLandingOrTakingOff) r = (double)part / fmax(s->distanceToEgg / 4.0, 1.0);
    else if (s->isSitting) r = (double)part;
    else if (part == 6) r = 0.0;
    else r = partY - bodyY;
    return (float)r;
}

/* EnderDragonModel.setupAnim */
static void em_anim_dragon(const EmLayer *L, EmPose *po, const EmState *s)
{
    static const char *const legs[2][6] = {
        {"left_front_leg", "left_front_leg_tip", "left_front_foot", "left_hind_leg", "left_hind_leg_tip", "left_hind_foot"},
        {"right_front_leg", "right_front_leg_tip", "right_front_foot", "right_hind_leg", "right_hind_leg_tip", "right_hind_foot"}};
    float flapTime = s->flapTime * (PM_PI * 2.0f), bounce, rot, rot2, xx, yy, zz, tailXRot = 0.0f, startYRot, yr5, yr10, pyr, curYRot;
    int jaw = em_p(L, "jaw"), body = em_p(L, "body"), head = em_p(L, "head"), lw = em_p(L, "left_wing"), lwt = em_p(L, "left_wing_tip");
    int rw = em_p(L, "right_wing"), rwt = em_p(L, "right_wing_tip"), n0 = em_p(L, "neck0"), t0 = em_p(L, "tail0"), i, k;
    double startY, a5, a10, pointY, curY;

    po->v[jaw][EM_RX] = (pm_sin((double)flapTime) + 1.0f) * 0.2f;
    bounce = pm_sin((double)(flapTime - 1.0f)) + 1.0f;
    bounce = (bounce * bounce + bounce * 2.0f) * 0.05f;
    po->v[0][EM_Y] = (bounce - 2.0f) * 16.0f;
    po->v[0][EM_Z] = -48.0f;
    po->v[0][EM_RX] = bounce * 2.0f * (PM_PI / 180.0f);
    xx = po->v[n0][EM_X]; yy = po->v[n0][EM_Y]; zz = po->v[n0][EM_Z];
    em_dragon_hist(s, 6, &startY, &startYRot);
    em_dragon_hist(s, 5, &a5, &yr5);
    em_dragon_hist(s, 10, &a10, &yr10);
    rot2 = pm_wrap_degrees(yr5 - yr10);
    rot = pm_wrap_degrees(yr5 + rot2 / 2.0f);
    for (i = 0; i < 5; i++) {
        char nm[16];
        float neckXRot = pm_cos((double)((float)i * 0.45f + flapTime)) * 0.15f;
        float *nk;

        snprintf(nm, sizeof(nm), "neck%d", i);
        nk = po->v[em_p(L, nm)];
        em_dragon_hist(s, 5 - i, &pointY, &pyr);
        nk[EM_RY] = pm_wrap_degrees(pyr - startYRot) * (PM_PI / 180.0f) * 1.5f;
        nk[EM_RX] = neckXRot + em_dragon_head_y(s, i, startY, pointY) * (PM_PI / 180.0f) * 1.5f * 5.0f;
        nk[EM_RZ] = -pm_wrap_degrees(pyr - rot) * (PM_PI / 180.0f) * 1.5f;
        nk[EM_Y] = yy; nk[EM_Z] = zz; nk[EM_X] = xx;
        xx -= pm_sin((double)nk[EM_RY]) * pm_cos((double)nk[EM_RX]) * 10.0f;
        yy += pm_sin((double)nk[EM_RX]) * 10.0f;
        zz -= pm_cos((double)nk[EM_RY]) * pm_cos((double)nk[EM_RX]) * 10.0f;
    }
    po->v[head][EM_Y] = yy; po->v[head][EM_Z] = zz; po->v[head][EM_X] = xx;
    em_dragon_hist(s, 0, &curY, &curYRot);
    po->v[head][EM_RY] = pm_wrap_degrees(curYRot - startYRot) * (PM_PI / 180.0f);
    po->v[head][EM_RX] = pm_wrap_degrees(em_dragon_head_y(s, 6, startY, curY)) * (PM_PI / 180.0f) * 1.5f * 5.0f;
    po->v[head][EM_RZ] = -pm_wrap_degrees(curYRot - rot) * (PM_PI / 180.0f);
    po->v[body][EM_RZ] = -rot2 * 1.5f * (PM_PI / 180.0f);
    po->v[lw][EM_RX] = 0.125f - pm_cos((double)flapTime) * 0.2f;
    po->v[lw][EM_RY] = -0.25f;
    po->v[lw][EM_RZ] = -(pm_sin((double)flapTime) + 0.125f) * 0.8f;
    po->v[lwt][EM_RZ] = (pm_sin((double)(flapTime + 2.0f)) + 0.5f) * 0.75f;
    po->v[rw][EM_RX] = po->v[lw][EM_RX];
    po->v[rw][EM_RY] = -po->v[lw][EM_RY];
    po->v[rw][EM_RZ] = -po->v[lw][EM_RZ];
    po->v[rwt][EM_RZ] = -po->v[lwt][EM_RZ];
    for (k = 0; k < 2; k++) {
        /* poseLimbs(bounce, frontLeg, frontLegTip, frontFoot, rearLeg, rearLegTip, rearFoot) */
        po->v[em_p(L, legs[k][3])][EM_RX] = 1.0f + bounce * 0.1f;
        po->v[em_p(L, legs[k][4])][EM_RX] = 0.5f + bounce * 0.1f;
        po->v[em_p(L, legs[k][5])][EM_RX] = 0.75f + bounce * 0.1f;
        po->v[em_p(L, legs[k][0])][EM_RX] = 1.3f + bounce * 0.1f;
        po->v[em_p(L, legs[k][1])][EM_RX] = -0.5f - bounce * 0.1f;
        po->v[em_p(L, legs[k][2])][EM_RX] = 0.75f + bounce * 0.1f;
    }
    yy = po->v[t0][EM_Y]; zz = po->v[t0][EM_Z]; xx = po->v[t0][EM_X];
    em_dragon_hist(s, 11, &startY, &startYRot);
    for (i = 0; i < 12; i++) {
        char nm[16];
        float *tl, pyr2;
        double py;

        snprintf(nm, sizeof(nm), "tail%d", i);
        tl = po->v[em_p(L, nm)];
        em_dragon_hist(s, 12 + i, &py, &pyr2);
        tailXRot += pm_sin((double)((float)i * 0.45f + flapTime)) * 0.05f;
        tl[EM_RY] = (pm_wrap_degrees(pyr2 - startYRot) * 1.5f + 180.0f) * (PM_PI / 180.0f);
        tl[EM_RX] = tailXRot + (float)(py - startY) * (PM_PI / 180.0f) * 1.5f * 5.0f;
        tl[EM_RZ] = pm_wrap_degrees(pyr2 - rot) * (PM_PI / 180.0f) * 1.5f;
        tl[EM_Y] = yy; tl[EM_Z] = zz; tl[EM_X] = xx;
        yy += pm_sin((double)tl[EM_RX]) * 10.0f;
        zz -= pm_cos((double)tl[EM_RY]) * pm_cos((double)tl[EM_RX]) * 10.0f;
        xx -= pm_sin((double)tl[EM_RY]) * pm_cos((double)tl[EM_RX]) * 10.0f;
    }
    (void)a5; (void)a10;
}

/* WardenModel.setupAnim: head look, walk, idle wobble, tendrils, then the keyframe animations of the started states */
static void em_anim_warden(const EmLayer *L, EmPose *po, const EmState *s)
{
    static const char *const kf[6] = {"warden_warden_attack", "warden_warden_sonic_boom", "warden_warden_dig", "warden_warden_emerge",
        "warden_warden_roar", "warden_warden_sniff"};
    float *head = em_row(po, em_p(L, "head")), *body = em_row(po, em_p(L, "body")), *la = em_row(po, em_p(L, "left_arm")),
        *ra = em_row(po, em_p(L, "right_arm")), *ll = em_row(po, em_p(L, "left_leg")), *rl = em_row(po, em_p(L, "right_leg"));
    float speedModifier = s->walkAnimationSpeed * 3.0f < 0.5f ? 3.0f * s->walkAnimationSpeed : 0.5f;
    float adj = s->walkAnimationPos * 0.8662f, cs = pm_cos((double)adj), sn = pm_sin((double)adj);
    float wmin = speedModifier < 0.35f ? speedModifier : 0.35f, scaled = s->ageInTicks * 0.1f, wc = pm_cos((double)scaled), wsn = pm_sin((double)scaled);
    float tendril = s->tendrilAnimation * (float)(cos((double)s->ageInTicks * 2.25) * 3.14159265358979323846 * (double)0.1f);
    int k;

    head[EM_RX] = s->xRot * EM_RAD;
    head[EM_RY] = s->yRot * EM_RAD;
    head[EM_RZ] += 0.3f * sn * speedModifier;
    head[EM_RX] = head[EM_RX] + 1.2f * pm_cos((double)(adj + PM_PI / 2.0f)) * wmin;
    body[EM_RZ] = 0.1f * sn * speedModifier;
    body[EM_RX] = 1.0f * cs * wmin;
    ll[EM_RX] = 1.0f * cs * speedModifier;
    rl[EM_RX] = 1.0f * pm_cos((double)(adj + PM_PI)) * speedModifier;
    la[EM_RX] = -(0.8f * cs * speedModifier);
    la[EM_RZ] = 0.0f;
    ra[EM_RX] = -(0.8f * sn * speedModifier);
    ra[EM_RZ] = 0.0f;
    la[EM_RY] = 0.0f; la[EM_Z] = 1.0f; la[EM_X] = 13.0f; la[EM_Y] = -13.0f;
    ra[EM_RY] = 0.0f; ra[EM_Z] = 1.0f; ra[EM_X] = -13.0f; ra[EM_Y] = -13.0f;
    head[EM_RZ] += 0.06f * wc;
    head[EM_RX] += 0.06f * wsn;
    body[EM_RZ] += 0.025f * wsn;
    body[EM_RX] += 0.025f * wc;
    em_row(po, em_p(L, "left_tendril"))[EM_RX] = tendril;
    em_row(po, em_p(L, "right_tendril"))[EM_RX] = -tendril;
    for (k = 0; k < 6; k++) em_kf_apply(L, po, kf[k], s->kfOn[k], s->kfStart[k], s->ageInTicks);
}

/* Quaternionf as x y z w, for ModelPart.rotateBy */
typedef struct { double x, y, z, w; } EmQ;

static EmQ em_q_axis(double ang, double ax, double ay, double az)
{
    double sn = sin(ang * 0.5);
    EmQ q = {ax * sn, ay * sn, az * sn, cos(ang * 0.5)};

    return q;
}

static EmQ em_q_mul(EmQ a, EmQ b)
{
    EmQ q = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};

    return q;
}

/* ModelPart.rotateBy: R = rotationZYX(zRot, yRot, xRot) * rotation(q), then the euler angles back (Matrix3f.getEulerAnglesZYX) */
static void em_rotate_by(float *pose, EmQ q)
{
    double sx = sin((double)pose[EM_RX]), cx = cos((double)pose[EM_RX]), sy = sin((double)pose[EM_RY]), cy = cos((double)pose[EM_RY]);
    double sz = sin((double)pose[EM_RZ]), cz = cos((double)pose[EM_RZ]);
    double o[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx}, {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
        {-sy, cy * sx, cy * cx}};
    double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    double r[3][3] = {{1 - 2 * (yy + zz), 2 * (xy - wz), 2 * (xz + wy)}, {2 * (xy + wz), 1 - 2 * (xx + zz), 2 * (yz - wx)},
        {2 * (xz - wy), 2 * (yz + wx), 1 - 2 * (xx + yy)}};
    double m[3][3];
    int i, j;

    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) m[i][j] = o[i][0] * r[0][j] + o[i][1] * r[1][j] + o[i][2] * r[2][j];
    pose[EM_RX] = (float)atan2(m[2][1], m[2][2]);
    pose[EM_RY] = (float)asin(-m[2][0]);
    pose[EM_RZ] = (float)atan2(m[1][0], m[0][0]);
}

/* EndCrystalRenderer.getY */
static float em_crystal_y(float t)
{
    float hh = pm_sin((double)(t * 0.2f)) / 2.0f + 0.5f;

    hh = (hh * hh + hh) * 0.4f;
    return hh - 1.4f;
}

/* EndCrystalModel.setupAnim */
static void em_anim_end_crystal(const EmLayer *L, EmPose *po, const EmState *s)
{
    int base = em_p(L, "base"), outer = em_p(L, "outer_glass"), inner = em_p(L, "inner_glass"), cube = em_p(L, "cube");
    float speed = s->ageInTicks * 3.0f, cy = em_crystal_y(s->ageInTicks) * 16.0f;
    double sin45 = (double)(float)sin(3.14159265358979323846 / 4);
    EmQ axis = em_q_axis((double)(3.14159265358979323846f / 3.0f), sin45, 0.0, sin45);
    EmQ ry = em_q_axis((double)(speed * EM_RAD), 0.0, 1.0, 0.0);

    if (!s->showsBottom) po->hidden |= (uint64_t)1 << base;
    po->v[outer][EM_Y] += cy / 2.0f;
    em_rotate_by(po->v[outer], em_q_mul(ry, axis));
    em_rotate_by(po->v[inner], em_q_mul(axis, ry));
    em_rotate_by(po->v[cube], em_q_mul(axis, ry));
}


static const struct { const char *name; EmAnimFn fn; } EM_ANIMS[] = {
    {"pig", em_anim_quadruped}, {"pig_baby", em_anim_quadruped}, {"cow", em_anim_quadruped}, {"cow_baby", em_anim_quadruped},
    {"sheep", em_anim_sheep}, {"sheep_baby", em_anim_sheep}, {"sheep_wool", em_anim_sheep},
    {"chicken", em_anim_chicken}, {"chicken_baby", em_anim_chicken},
    {"creeper", em_anim_creeper}, {"spider", em_anim_spider},
    {"villager", em_anim_villager}, {"villager_baby", em_anim_villager},
    {"zombie", em_anim_humanoid}, {"zombie_baby", em_anim_humanoid}, {"skeleton", em_anim_humanoid},
    {"cod", em_anim_cod}, {"tropical", em_anim_tropical}, {"salmon", em_anim_salmon}, {"puffer", em_anim_puffer},
    {"tadpole", em_anim_tadpole}, {"squid", em_anim_squid}, {"dolphin", em_anim_dolphin}, {"turtle", em_anim_turtle},
    {"none", em_anim_none},
    {"tropical_large", em_anim_tropical}, {"tropical_small", em_anim_tropical}, {"puffer_big", em_anim_puffer}, {"puffer_mid", em_anim_puffer},
    {"puffer_small", em_anim_puffer}, {"turtle_baby", em_anim_turtle},
    {"iron_golem", em_anim_irongolem}, {"snow_golem", em_anim_snowgolem}, {"blaze", em_anim_blaze}, {"ghast", em_anim_ghast},
    {"silverfish", em_anim_silverfish}, {"endermite", em_anim_endermite}, {"phantom", em_anim_phantom},
    {"polar_bear", em_anim_polarbear}, {"polar_bear_baby", em_anim_polarbear}, {"hoglin", em_anim_hoglin},
    {"hoglin_baby", em_anim_hoglin_baby}, {"witch", em_anim_witch}, {"wolf", em_anim_wolf}, {"wolf_baby", em_anim_wolf},
    {"enderman", em_anim_enderman},
    {"wither", em_anim_wither}, {"wither_skull", em_anim_skull}, {"dragon", em_anim_dragon}, {"guardian", em_anim_guardian},
    {"warden", em_anim_warden}, {"shulker", em_anim_shulker}, {"end_crystal", em_anim_end_crystal}, {"shulker_bullet", em_anim_shulker_bullet},
};

static EmAnimFn em_anim_by_name(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(EM_ANIMS) / sizeof(EM_ANIMS[0]); i++) if (strcmp(EM_ANIMS[i].name, name) == 0) return EM_ANIMS[i].fn;
    return NULL;
}


/* ---- the transform stack (PoseStack as 3x4 matrices, row major: r00 r01 r02 tx / r10 ... ) ---- */

typedef struct {
    double m[12];
} EmMat;

static void em_ident(EmMat *a)
{
    memset(a, 0, sizeof(*a));
    a->m[0] = a->m[5] = a->m[10] = 1.0;
}

static void em_mul(EmMat *out, const EmMat *a, const EmMat *b)
{
    EmMat r;
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            r.m[i * 4 + j] = a->m[i * 4 + 0] * b->m[0 * 4 + j] + a->m[i * 4 + 1] * b->m[1 * 4 + j] + a->m[i * 4 + 2] * b->m[2 * 4 + j];
        }
        r.m[i * 4 + 3] = a->m[i * 4 + 0] * b->m[3] + a->m[i * 4 + 1] * b->m[7] + a->m[i * 4 + 2] * b->m[11] + a->m[i * 4 + 3];
    }
    *out = r;
}

static void em_translate(EmMat *a, double x, double y, double z)
{
    EmMat t;

    em_ident(&t);
    t.m[3] = x; t.m[7] = y; t.m[11] = z;
    em_mul(a, a, &t);
}

static void em_scale(EmMat *a, double x, double y, double z)
{
    EmMat t;

    em_ident(&t);
    t.m[0] = x; t.m[5] = y; t.m[10] = z;
    em_mul(a, a, &t);
}

/* PoseStack.rotateDegrees(Axis.YP / ZP) */
static void em_rot_y(EmMat *a, double deg)
{
    EmMat t;
    double c = cos(deg * 3.14159265358979323846 / 180.0), s = sin(deg * 3.14159265358979323846 / 180.0);

    em_ident(&t);
    t.m[0] = c; t.m[2] = s; t.m[8] = -s; t.m[10] = c;
    em_mul(a, a, &t);
}

static void em_rot_x(EmMat *a, double deg)
{
    EmMat t;
    double c = cos(deg * 3.14159265358979323846 / 180.0), s = sin(deg * 3.14159265358979323846 / 180.0);

    em_ident(&t);
    t.m[5] = c; t.m[6] = -s; t.m[9] = s; t.m[10] = c;
    em_mul(a, a, &t);
}

static void em_rot_z(EmMat *a, double deg)
{
    EmMat t;
    double c = cos(deg * 3.14159265358979323846 / 180.0), s = sin(deg * 3.14159265358979323846 / 180.0);

    em_ident(&t);
    t.m[0] = c; t.m[1] = -s; t.m[4] = s; t.m[5] = c;
    em_mul(a, a, &t);
}

/* ModelPart.translateAndRotate: translate(xyz / 16), rotationZYX(zRot, yRot, xRot), scale */
static void em_part_mat(EmMat *out, const EmMat *parent, const float pose[9])
{
    EmMat t, r;
    double sx = sin((double)pose[EM_RX]), cx = cos((double)pose[EM_RX]);
    double sy = sin((double)pose[EM_RY]), cy = cos((double)pose[EM_RY]);
    double sz = sin((double)pose[EM_RZ]), cz = cos((double)pose[EM_RZ]);

    em_ident(&t);
    t.m[3] = (double)(pose[EM_X] / 16.0f); t.m[7] = (double)(pose[EM_Y] / 16.0f); t.m[11] = (double)(pose[EM_Z] / 16.0f);
    em_mul(&t, parent, &t);
    /* Rz * Ry * Rx */
    r.m[0] = cz * cy;  r.m[1] = cz * sy * sx - sz * cx;  r.m[2] = cz * sy * cx + sz * sx;  r.m[3] = 0.0;
    r.m[4] = sz * cy;  r.m[5] = sz * sy * sx + cz * cx;  r.m[6] = sz * sy * cx - cz * sx;  r.m[7] = 0.0;
    r.m[8] = -sy;      r.m[9] = cy * sx;                  r.m[10] = cy * cx;                r.m[11] = 0.0;
    em_mul(&t, &t, &r);
    if (pose[EM_SX] != 1.0f || pose[EM_SY] != 1.0f || pose[EM_SZ] != 1.0f) em_scale(&t, (double)pose[EM_SX], (double)pose[EM_SY], (double)pose[EM_SZ]);
    *out = t;
}

/* ---- drawing ---- */

typedef struct {
    float su0, sv0, su1, sv1;    /* the texture's rectangle in the atlas */
    float r, g, b;               /* 0..1 tint (wool colour, the hurt flash) */
    int sky, blk;                /* 0..15 */
    int emissive;                /* full bright layer (eyes) */
} EmPaint;

/* Lighting.Entry.LEVEL: entity.vsh's minecraft_mix_light with the two fixed directions, on a world normal */
static float em_light(const double n[3])
{
    if (pm_flat) return 1.0f;
    static const double l0[3] = {0.2, 1.0, -0.7}, l1[3] = {-0.2, 1.0, 0.7};
    double a = (l0[0] * n[0] + l0[1] * n[1] + l0[2] * n[2]) / sqrt(0.2 * 0.2 + 1.0 + 0.7 * 0.7);
    double b = (l1[0] * n[0] + l1[1] * n[1] + l1[2] * n[2]) / sqrt(0.2 * 0.2 + 1.0 + 0.7 * 0.7);
    double v;

    if (a < 0.0) a = 0.0;
    if (b < 0.0) b = 0.0;
    v = (a + b) * 0.6 + 0.4;
    return (float)(v < 1.0 ? v : 1.0);
}

/* Model.renderToBuffer of one layer with the given pose: every cube of every part, transformed by `base` and
 * the part stack. Polygons of a mirrored cube keep their vertex order (the player's port draws unculled too). */
static void em_layer_mats(const EmLayer *L, const EmPose *po, const EmMat *base, EmMat *mats)
{
    int i;

    for (i = 0; i < L->nparts && i < EM_MAX_PARTS; i++) {
        const EmPart *part = em_part(L, i);

        em_part_mat(&mats[i], i == 0 ? base : &mats[part->parent - L->part0], po->v[i]);
    }
}

/* a convex polygon of the entity texture whose uv leave the tile (the energy swirl scrolls past its edge, the beams repeat): cut at
 * every whole uv unit and map each piece into the sprite rectangle (the atlas has no wrapping sampler) */
static void em_emit_wrapped(HVertexBuf *buf, const double w[4][3], const float uvt[4][2], const EmPaint *pt, float r, float g, float b, int a)
{
    float umin = uvt[0][0], umax = uvt[0][0], vmin = uvt[0][1], vmax = uvt[0][1];
    int cu, cv, k, n;

    for (k = 1; k < 4; k++) {
        if (uvt[k][0] < umin) umin = uvt[k][0];
        if (uvt[k][0] > umax) umax = uvt[k][0];
        if (uvt[k][1] < vmin) vmin = uvt[k][1];
        if (uvt[k][1] > vmax) vmax = uvt[k][1];
    }
    for (cu = (int)floorf(umin); (float)cu < umax || cu == (int)floorf(umin); cu++) {
        for (cv = (int)floorf(vmin); (float)cv < vmax || cv == (int)floorf(vmin); cv++) {
            double pp[10][5], qq[10][5];
            int np = 4, nq, edge;

            for (k = 0; k < 4; k++) { pp[k][0] = w[k][0]; pp[k][1] = w[k][1]; pp[k][2] = w[k][2]; pp[k][3] = (double)uvt[k][0]; pp[k][4] = (double)uvt[k][1]; }
            for (edge = 0; edge < 4; edge++) {
                int comp = edge < 2 ? 3 : 4;
                double lim = (double)(edge < 2 ? cu : cv) + ((edge & 1) ? 1.0 : 0.0);
                int sgn = (edge & 1) ? -1 : 1;   /* keep value*sgn >= lim*sgn */

                nq = 0;
                for (k = 0; k < np; k++) {
                    const double *c = pp[k], *d = pp[(k + 1) % np];
                    double dc = (c[comp] - lim) * (double)sgn, dd = (d[comp] - lim) * (double)sgn;

                    if (dc >= 0.0) { memcpy(qq[nq++], c, sizeof(qq[0])); }
                    if ((dc >= 0.0) != (dd >= 0.0)) {
                        double t = dc / (dc - dd);
                        int j;

                        for (j = 0; j < 5; j++) qq[nq][j] = c[j] + (d[j] - c[j]) * t;
                        nq++;
                    }
                }
                memcpy(pp, qq, sizeof(pp[0]) * (size_t)nq);
                np = nq;
                if (np < 3) break;
            }
            if (np < 3) continue;
            n = np;
            for (k = 1; k + 1 < n; k++) {
                HVertex vt[4];
                int idx[4] = {0, k, k + 1, k + 1}, j;

                for (j = 0; j < 4; j++) {
                    const double *c = pp[idx[j]];
                    float u = pt->su0 + (float)(c[3] - (double)cu) * (pt->su1 - pt->su0);
                    float v = pt->sv0 + (float)(c[4] - (double)cv) * (pt->sv1 - pt->sv0);

                    hv_set(buf, &vt[j], c[0], c[1], c[2], u, v, r, g, b, a, (float)((pt->emissive ? 15 : pt->sky) * 17),
                        (float)((pt->emissive ? 15 : pt->blk) * 17));
                }
                vbuf_push(buf, vt);
            }
        }
    }
}

/* Model.renderToBuffer of one layer with the given pose, every cube of every part (a part the pose hides, and its children,
 * are skipped). alpha 0..255; wrap: the uv are offset by (ou, ov) tiles and repeat. */
static void em_emit_layer_ex(HVertexBuf *buf, const EmLayer *L, const EmPose *po, const EmMat *base, const EmPaint *pt, int alpha, int wrap,
    float ou, float ov)
{
    EmMat mats[EM_MAX_PARTS];
    int skip[EM_MAX_PARTS];
    int i, c, k, q;

    em_layer_mats(L, po, base, mats);
    for (i = 0; i < L->nparts && i < EM_MAX_PARTS; i++) {
        const EmPart *part = em_part(L, i);

        skip[i] = ((po->hidden >> i) & 1U) != 0U || (i > 0 && skip[part->parent - L->part0]);
        if (skip[i]) continue;
        for (c = 0; c < part->ncubes; c++) {
            EmPoly polys[6];
            int np = em_cube_polys(L, &EM_CUBES[part->cube0 + c], polys);

            for (q = 0; q < np; q++) {
                const EmPoly *pl = &polys[q];
                const double *m = mats[i].m;
                double n[3], len, shade, wv[4][3];
                float uvt[4][2];
                HVertex vt[4];

                n[0] = m[0] * (double)pl->n[0] + m[1] * (double)pl->n[1] + m[2] * (double)pl->n[2];
                n[1] = m[4] * (double)pl->n[0] + m[5] * (double)pl->n[1] + m[6] * (double)pl->n[2];
                n[2] = m[8] * (double)pl->n[0] + m[9] * (double)pl->n[1] + m[10] * (double)pl->n[2];
                len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (len > 0.0) { n[0] /= len; n[1] /= len; n[2] /= len; }
                shade = pt->emissive ? 1.0 : (double)em_light(n);
                for (k = 0; k < 4; k++) {
                    double x = (double)(pl->v[k][0] / 16.0f), y = (double)(pl->v[k][1] / 16.0f), z = (double)(pl->v[k][2] / 16.0f);
                    double wx = m[0] * x + m[1] * y + m[2] * z + m[3];
                    double wy = m[4] * x + m[5] * y + m[6] * z + m[7];
                    double wz = m[8] * x + m[9] * y + m[10] * z + m[11];
                    float u = pt->su0 + pl->v[k][3] * (pt->su1 - pt->su0);
                    float v = pt->sv0 + pl->v[k][4] * (pt->sv1 - pt->sv0);

                    wv[k][0] = wx; wv[k][1] = wy; wv[k][2] = wz;
                    uvt[k][0] = pl->v[k][3] + ou; uvt[k][1] = pl->v[k][4] + ov;
                    if (wrap) continue;
                    hv_set(buf, &vt[k], wx, wy, wz, u, v, (float)(255.0 * shade) * pt->r, (float)(255.0 * shade) * pt->g,
                        (float)(255.0 * shade) * pt->b, alpha, (float)((pt->emissive ? 15 : pt->sky) * 17),
                        (float)((pt->emissive ? 15 : pt->blk) * 17));
                }
                if (wrap) {
                    em_emit_wrapped(buf, wv, uvt, pt, (float)(255.0 * shade) * pt->r, (float)(255.0 * shade) * pt->g, (float)(255.0 * shade) * pt->b, alpha);
                    continue;
                }
                vbuf_push(buf, vt);
            }
        }
    }
}

static void em_emit_layer(HVertexBuf *buf, const EmLayer *L, const EmPose *po, const EmMat *base, const EmPaint *pt)
{
    em_emit_layer_ex(buf, L, po, base, pt, 255, 0, 0.0f, 0.0f);
}

/* ---- what to draw for an entity ---- */

enum {
    EMT_CAVE_SPIDER = 22, EMT_CHICKEN = 26, EMT_COW = 30, EMT_CREEPER = 32, EMT_DROWNED = 39, EMT_HUSK = 68,
    EMT_MOOSHROOM = 87, EMT_PIG = 101, EMT_SHEEP = 114, EMT_SKELETON = 118, EMT_SPIDER = 127, EMT_STRAY = 131,
    EMT_VILLAGER = 143, EMT_WANDERING_TRADER = 145, EMT_WITHER_SKELETON = 150, EMT_ZOMBIE = 154, EMT_ZOMBIE_VILLAGER = 157,
    EMT_BOGGED = 16, EMT_AXOLOTL = 7, EMT_COD = 27, EMT_DOLPHIN = 36, EMT_GLOW_SQUID = 62, EMT_PUFFERFISH = 110, EMT_SALMON = 113,
    EMT_SQUID = 130, EMT_TADPOLE = 134, EMT_TROPICAL_FISH = 140, EMT_TURTLE = 141,
    EMT_IRON_GOLEM = 71, EMT_SNOW_GOLEM = 124, EMT_BLAZE = 14, EMT_GHAST = 58, EMT_ENDERMAN = 42, EMT_SILVERFISH = 117,
    EMT_ENDERMITE = 43, EMT_PHANTOM = 100, EMT_POLAR_BEAR = 105, EMT_HOGLIN = 65, EMT_ZOGLIN = 153, EMT_WITCH = 148,
    EMT_WOLF = 152, EMT_SLIME = 120, EMT_MAGMA_CUBE = 81,
    EMT_ELDER_GUARDIAN = 41, EMT_ENDER_DRAGON = 44, EMT_END_CRYSTAL = 46, EMT_GUARDIAN = 64, EMT_SHULKER = 115, EMT_WARDEN = 146,
    EMT_WITHER = 149
};

/* SynchedEntityData indices (tools/entity_model_oracle checks them against the real accessors) */
enum {
    EMD_MOB_FLAGS = 15, EMD_BABY = 16, EMD_SHEEP_WOOL = 18, EMD_CREEPER_SWELL_DIR = 16, EMD_CREEPER_POWERED = 17,
    EMD_CREEPER_IGNITED = 18, EMD_PIG_VARIANT = 19, EMD_COW_VARIANT = 18, EMD_CHICKEN_VARIANT = 18, EMD_MOOSHROOM_TYPE = 18,
    EMD_VILLAGER_UNHAPPY = 18, EMD_VILLAGER_DATA = 19, EMD_ZOMBIE_VILLAGER_DATA = 20,
    EMD_FISH_VARIANT = 17, EMD_AXOLOTL_VARIANT = 17,
    EMD_TAMABLE_FLAGS = 18, EMD_WOLF_VARIANT = 23, EMD_GHAST_CHARGING = 16, EMD_PHANTOM_SIZE = 16, EMD_CUBE_SIZE = 18,
    EMD_ENDERMAN_CREEPY = 17, EMD_POLAR_STANDING = 18,
    EMD_WITHER_TARGET_A = 16, EMD_WITHER_INV = 19, EMD_GUARDIAN_MOVING = 16, EMD_GUARDIAN_TARGET = 17,
    EMD_SHULKER_FACE = 16, EMD_SHULKER_PEEK = 17, EMD_SHULKER_COLOR = 18, EMD_DRAGON_PHASE = 16, EMD_WARDEN_ANGER = 16,
    EMD_CRYSTAL_BEAM = 8, EMD_CRYSTAL_BOTTOM = 9, EMD_SKULL_DANGEROUS = 8, EMD_POSE = 6
};

enum { EMR_NONE, EMR_COD, EMR_SALMON, EMR_TROPICAL, EMR_PUFFER, EMR_SQUID, EMR_IRON_GOLEM, EMR_PHANTOM, EMR_SLIME, EMR_WITHER, EMR_DRAGON,
    EMR_CRYSTAL, EMR_SHULKER };
/* how a pass is drawn: the model as is, the energy swirl (additive, scrolling uv), a translucent emissive layer with an alpha */
enum { EMM_NORMAL, EMM_SWIRL, EMM_EMISSIVE_ALPHA };
enum { EMA_ONE, EMA_PULSE1, EMA_PULSE2, EMA_TENDRIL, EMA_HEART };

typedef struct {
    const char *layer;          /* tables key: "pig" for "pig#main", "sheep#wool" ... */
    const char *anim;           /* EM_ANIMS name */
    char tex[80];               /* textures/<this>.png */
    float tint[3];
    int emissive;
    const char *hide;           /* a part that is not drawn (the egg of a turtle) */
    int mode, alphaKind;        /* EMM_*, EMA_* */
} EmPass;

typedef struct {
    EmPass pass[6];
    int npass;
    float shadow;               /* EntityRenderer.shadowRadius */
    float flip;                 /* LivingEntityRenderer.getFlipDegrees */
    float bodyScale;            /* the entity's scale (WitherSkeletonRenderer 1.2) */
    int swell;                  /* CreeperRenderer.scale */
    int rot;                    /* EMR_*: the renderer's own setupRotations */
    int fullBlock;              /* block light 15 (the glow squid) */
} EmDesc;

/* the registry id of a variant (pig_variant ...) -> its short name ("cold"), from the registry_data packets */
#define EM_REG_MAX 8
#define EM_REG_ENTRIES 40
typedef struct {
    char key[24];
    int n;
    char name[EM_REG_ENTRIES][28];
} EmRegistry;

/* what the boss families keep between client ticks (WitherBoss, Guardian, Shulker, EndCrystal, EnderDragon, Warden) */
typedef struct {
    int target[3], invul;                    /* WitherBoss DATA_TARGET_A..C, DATA_ID_INV */
    float xHead[2], yHead[2];                /* WitherBoss.xRotHeads / yRotHeads */
    int moving, attackTarget, attackTime;    /* Guardian DATA_ID_MOVING, DATA_ID_ATTACK_TARGET, clientSideAttackTime */
    float tail, tailO, tailSpeed, spikes, spikesO;
    uint32_t rng;
    int face, color;                         /* Shulker DATA_ATTACH_FACE_ID, DATA_COLOR_ID */
    float peek, peekO; int peekRaw;
    int beamSet, beamPos[3], showBottom;     /* EndCrystal DATA_BEAM_TARGET, DATA_SHOW_BOTTOM */
    int phase, histHead, deathTick;          /* EnderDragon DATA_PHASE, flight history head, dragonDeathTime */
    double histY[64]; float histYRot[64];
    float flapT, flapTO;
    int pose, anger, kfOn[6], kfStart[6];    /* Warden pose, anger, the six AnimationStates */
    int tendril, tendrilO, heart, heartO;
    int tgtOk[3]; double tgtX[3], tgtY[3], tgtZ[3], tpH[3], tpY[3];   /* the alternative targets of a wither (position, eye y) and the guardian beam target (0) */
    int nearOk; double nearPos[3]; int nearTime;      /* the end crystal nearest to a dragon */
    int crystalTime;                                  /* EndCrystal.time */
    int dyingTick;                                    /* EnderDragon.dragonDeathTime */
    int started;
} EmBoss;

typedef struct {
    int used, init;
    int32_t id;
    int type;
    EmBoss b;
    PmAnim a;
    int baby, alive;
    float health;
    int mobFlags;
    int wool;                    /* sheep: colour 0..15 | sheared 16 */
    int swell, swellO, swellDir, ignited, powered;
    float flap, flapO, flapSpeed, flapSpeedO, flapping;
    int unhappy;
    int villagerType, villagerProf, villagerLevel;
    int variant, mooshroom;
    int headStable;
    float lastStable;
    int swingSeen;
    int jeb;
    double eye;
    float walkScale;
    double lastDeltaY;
    int inWater, onGround;        /* LivingEntityRenderState.isInWater, Entity.onGround */
    int fishVariant;              /* salmon size, tropical fish packed variant, pufferfish puff state, axolotl variant */
    float tentMove, tentMoveO, tentSpeed, rotateSpeed, tentAngle, tentAngleO, xBody, xBodyO, zBody, zBodyO;   /* Squid.aiStep */
    double velX, velY, velZ;      /* Entity.deltaMovement */
    int equip[8];                 /* McEquipmentSlot item ids */
    int tamFlags, wolfVariant;    /* TamableAnimal.DATA_FLAGS_ID (1 sitting, 4 tame), Wolf variant registry id */
    int charging, creepy, standing, size;   /* Ghast, Enderman, PolarBear, Phantom / slime size */
    int attackTick, offerFlower;  /* IronGolem.attackAnimationTick / offerFlowerTick, Hoglin.attackAnimationRemainingTicks */
    float standAnim, standAnimO;  /* PolarBear.clientSideStandAnimation */
    float squish, squishO, targetSquish; int wasOnGround;   /* Slime.squish */
} EmEnt;

#define EM_MAX_ENTS 1024

typedef struct {
    EmEnt ent[EM_MAX_ENTS];
    int n;
    EmRegistry reg[EM_REG_MAX];
    int nreg;
} EmCtx;

static const uint32_t EM_DYE[16] = {0xF9FFFE, 0xF9801D, 0xC74EBD, 0x3AB3DA, 0xFED83D, 0x80C71F, 0xF38BAA, 0x474F52,
    0x9D9D97, 0x169C9C, 0x8932B8, 0x3C44AA, 0x835432, 0x5E7C16, 0xB02E26, 0x1D1D21};

/* ColorLerper.Type.SHEEP.getColor(dye): the diffuse colour * 0.75 (white is 0xE6E6E6) */
static uint32_t em_sheep_color(int dye)
{
    uint32_t c;
    int r, g, b;

    if (dye <= 0 || dye > 15) return 0xE6E6E6U;
    c = EM_DYE[dye];
    r = (int)floorf((float)((c >> 16) & 255U) * 0.75f);
    g = (int)floorf((float)((c >> 8) & 255U) * 0.75f);
    b = (int)floorf((float)(c & 255U) * 0.75f);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static int em_lerp_int(float a, int p0, int p1) { return p0 + (int)floorf(a * (float)(p1 - p0)); }

/* ColorLerper.getLerpedColor(SHEEP, ageInTicks): jeb_ */
static uint32_t em_jeb_color(float tick)
{
    int tickCount = (int)floorf(tick), value = tickCount / 25, c1 = value % 16, c2 = (value + 1) % 16;
    float sub = ((float)(tickCount % 25) + (tick - floorf(tick))) / 25.0f;
    uint32_t a = em_sheep_color(c1), b = em_sheep_color(c2);

    return ((uint32_t)em_lerp_int(sub, (int)(a >> 16) & 255, (int)(b >> 16) & 255) << 16) |
        ((uint32_t)em_lerp_int(sub, (int)(a >> 8) & 255, (int)(b >> 8) & 255) << 8) |
        (uint32_t)em_lerp_int(sub, (int)a & 255, (int)b & 255);
}

static const char *em_registry_name(const EmCtx *cx, const char *key, int id)
{
    int i;

    for (i = 0; i < cx->nreg; i++) {
        if (strcmp(cx->reg[i].key, key) == 0) return id >= 0 && id < cx->reg[i].n ? cx->reg[i].name[id] : "";
    }
    return "";
}

static void em_pass(EmDesc *d, const char *layer, const char *anim, const char *tex, float r, float g, float b, int emissive)
{
    EmPass *p = &d->pass[d->npass++];

    p->hide = NULL;
    p->mode = EMM_NORMAL; p->alphaKind = EMA_ONE;
    p->layer = layer; p->anim = anim;
    snprintf(p->tex, sizeof(p->tex), "%s", tex);
    p->tint[0] = r; p->tint[1] = g; p->tint[2] = b;
    p->emissive = emissive;
}

/* The renderer of an entity type: model layers, textures (variants from the registries), shadow, flip.
 * Returns 0 for the types that still have no model. */
static int em_describe(const EmCtx *cx, const EmEnt *e, EmDesc *d)
{
    char tex[96];
    const char *vn;

    memset(d, 0, sizeof(*d));
    d->flip = 90.0f;
    d->bodyScale = 1.0f;
    switch (e->type) {
    case EMT_PIG:
        vn = em_registry_name(cx, "pig_variant", e->variant);
        if (vn[0] == '\0') vn = "temperate";
        snprintf(tex, sizeof(tex), "entity/pig/pig_%s%s", vn, e->baby ? "_baby" : "");
        em_pass(d, e->baby ? "pig_baby#main" : strcmp(vn, "cold") == 0 ? "cold_pig#main" : "pig#main", e->baby ? "pig_baby" : "pig", tex, 1, 1, 1, 0);
        d->shadow = 0.7f;
        return 1;
    case EMT_COW:
        vn = em_registry_name(cx, "cow_variant", e->variant);
        if (vn[0] == '\0') vn = "temperate";
        snprintf(tex, sizeof(tex), "entity/cow/cow_%s%s", vn, e->baby ? "_baby" : "");
        em_pass(d, e->baby ? (strcmp(vn, "warm") == 0 ? "warm_cow_baby#main" : strcmp(vn, "cold") == 0 ? "cold_cow_baby#main" : "cow_baby#main")
            : (strcmp(vn, "warm") == 0 ? "warm_cow#main" : strcmp(vn, "cold") == 0 ? "cold_cow#main" : "cow#main"),
            e->baby ? "cow_baby" : "cow", tex, 1, 1, 1, 0);
        d->shadow = 0.7f;
        return 1;
    case EMT_MOOSHROOM:
        snprintf(tex, sizeof(tex), "entity/cow/mooshroom_%s%s", e->mooshroom == 1 ? "brown" : "red", e->baby ? "_baby" : "");
        em_pass(d, e->baby ? "mooshroom_baby#main" : "mooshroom#main", e->baby ? "cow_baby" : "cow", tex, 1, 1, 1, 0);
        d->shadow = 0.7f;
        return 1;
    case EMT_SHEEP: {
        uint32_t col = (e->jeb ? em_jeb_color((float)e->a.tickCount) : em_sheep_color(e->wool & 15));
        float r = (float)((col >> 16) & 255U) / 255.0f, g = (float)((col >> 8) & 255U) / 255.0f, b = (float)(col & 255U) / 255.0f;

        em_pass(d, e->baby ? "sheep_baby#main" : "sheep#main", e->baby ? "sheep_baby" : "sheep",
            e->baby ? "entity/sheep/sheep_baby" : "entity/sheep/sheep", 1, 1, 1, 0);
        if (!e->baby && (e->jeb || (e->wool & 15) != 0)) em_pass(d, "sheep#wool_undercoat", "sheep_wool", "entity/sheep/sheep_wool_undercoat", r, g, b, 0);
        if ((e->wool & 16) == 0) {
            em_pass(d, e->baby ? "sheep_baby#wool" : "sheep#wool", "sheep_wool", e->baby ? "entity/sheep/sheep_wool_baby" : "entity/sheep/sheep_wool",
                r, g, b, 0);
        }
        d->shadow = 0.7f;
        return 1;
    }
    case EMT_CHICKEN:
        vn = em_registry_name(cx, "chicken_variant", e->variant);
        if (vn[0] == '\0') vn = "temperate";
        snprintf(tex, sizeof(tex), "entity/chicken/chicken_%s%s", vn, e->baby ? "_baby" : "");
        em_pass(d, e->baby ? "chicken_baby#main" : strcmp(vn, "cold") == 0 ? "cold_chicken#main" : "chicken#main", e->baby ? "chicken_baby" : "chicken",
            tex, 1, 1, 1, 0);
        d->shadow = 0.3f;
        return 1;
    case EMT_CREEPER:
        em_pass(d, "creeper#main", "creeper", "entity/creeper/creeper", 1, 1, 1, 0);
        d->shadow = 0.5f;
        d->swell = 1;
        return 1;
    case EMT_SPIDER:
    case EMT_CAVE_SPIDER:
        em_pass(d, e->type == EMT_SPIDER ? "spider#main" : "cave_spider#main", "spider",
            e->type == EMT_SPIDER ? "entity/spider/spider" : "entity/spider/cave_spider", 1, 1, 1, 0);
        em_pass(d, e->type == EMT_SPIDER ? "spider#main" : "cave_spider#main", "spider", "entity/spider/spider_eyes", 1, 1, 1, 1);
        d->shadow = e->type == EMT_SPIDER ? 0.8f : 0.56f;
        d->flip = 180.0f;
        return 1;
    case EMT_ZOMBIE: case EMT_HUSK: case EMT_DROWNED:
        {
            const char *nm = e->type == EMT_ZOMBIE ? "zombie" : e->type == EMT_HUSK ? "husk" : "drowned";

            snprintf(tex, sizeof(tex), "entity/zombie/%s%s", nm, e->baby ? "_baby" : "");
            if (e->type == EMT_ZOMBIE) em_pass(d, e->baby ? "zombie_baby#main" : "zombie#main", e->baby ? "zombie_baby" : "zombie", tex, 1, 1, 1, 0);
            else if (e->type == EMT_HUSK) em_pass(d, e->baby ? "husk_baby#main" : "husk#main", e->baby ? "zombie_baby" : "zombie", tex, 1, 1, 1, 0);
            else {
                em_pass(d, e->baby ? "drowned_baby#main" : "drowned#main", e->baby ? "zombie_baby" : "zombie", tex, 1, 1, 1, 0);
                snprintf(tex, sizeof(tex), "entity/zombie/drowned_outer_layer%s", e->baby ? "_baby" : "");
                em_pass(d, e->baby ? "drowned_baby#outer" : "drowned#outer", e->baby ? "zombie_baby" : "zombie", tex, 1, 1, 1, 0);
            }
            d->shadow = 0.5f;
        }
        return 1;
    case EMT_SKELETON:
        em_pass(d, "skeleton#main", "skeleton", "entity/skeleton/skeleton", 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    case EMT_STRAY:
        em_pass(d, "stray#main", "skeleton", "entity/skeleton/stray", 1, 1, 1, 0);
        em_pass(d, "stray#outer", "skeleton", "entity/skeleton/stray_overlay", 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    case EMT_BOGGED:
        em_pass(d, "bogged#main", "skeleton", "entity/skeleton/bogged", 1, 1, 1, 0);
        em_pass(d, "bogged#outer", "skeleton", "entity/skeleton/bogged_overlay", 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    case EMT_WITHER_SKELETON:
        em_pass(d, "wither_skeleton#main", "skeleton", "entity/skeleton/wither_skeleton", 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    case EMT_VILLAGER: {
        static const char *const types[7] = {"desert", "jungle", "plains", "savanna", "snow", "swamp", "taiga"};
        static const char *const profs[15] = {"none", "armorer", "butcher", "cartographer", "cleric", "farmer", "fisherman", "fletcher",
            "leatherworker", "librarian", "mason", "nitwit", "shepherd", "toolsmith", "weaponsmith"};
        static const char *const levels[5] = {"stone", "iron", "gold", "emerald", "diamond"};

        em_pass(d, e->baby ? "villager_baby#main" : "villager#main", e->baby ? "villager_baby" : "villager",
            e->baby ? "entity/villager/villager_baby" : "entity/villager/villager", 1, 1, 1, 0);
        /* VillagerProfessionLayer: the biome type on the no-hat model, then the profession and its level badge */
        snprintf(tex, sizeof(tex), "entity/villager/%stype/%s", e->baby ? "baby/" : "", types[e->villagerType >= 0 && e->villagerType < 7 ? e->villagerType : 2]);
        em_pass(d, e->baby ? "villager_baby_no_hat#main" : "villager_no_hat#main", e->baby ? "villager_baby" : "villager", tex, 1, 1, 1, 0);
        if (!e->baby && e->villagerProf > 0 && e->villagerProf < 15) {
            snprintf(tex, sizeof(tex), "entity/villager/profession/%s", profs[e->villagerProf]);
            em_pass(d, "villager_no_hat#main", "villager", tex, 1, 1, 1, 0);
            if (e->villagerProf != 11 && e->villagerLevel >= 1 && e->villagerLevel <= 5) {
                snprintf(tex, sizeof(tex), "entity/villager/profession_level/%s", levels[e->villagerLevel - 1]);
                em_pass(d, "villager_no_hat#main", "villager", tex, 1, 1, 1, 0);
            }
        }
        d->shadow = 0.5f;
        if (e->baby) d->shadow *= 0.5f;
        return 1;
    }
    case EMT_COD:
        em_pass(d, "cod#main", "cod", "entity/fish/cod", 1, 1, 1, 0);
        d->shadow = 0.3f; d->rot = EMR_COD;
        return 1;
    case EMT_SALMON: {
        static const char *const lay[3] = {"salmon_small#main", "salmon#main", "salmon_large#main"};

        em_pass(d, lay[e->fishVariant >= 0 && e->fishVariant < 3 ? e->fishVariant : 1], "salmon", "entity/fish/salmon", 1, 1, 1, 0);
        d->shadow = 0.4f; d->rot = EMR_SALMON;
        return 1;
    }
    case EMT_TROPICAL_FISH: {
        int pat = e->fishVariant & 65535, large = pat & 255;
        uint32_t bc = EM_DYE[(e->fishVariant >> 16) & 15], pc = EM_DYE[(e->fishVariant >> 24) & 15];

        em_pass(d, large ? "tropical_fish_large#main" : "tropical_fish_small#main", "tropical", large ? "entity/fish/tropical_b" : "entity/fish/tropical_a",
            (float)((bc >> 16) & 255U) / 255.0f, (float)((bc >> 8) & 255U) / 255.0f, (float)(bc & 255U) / 255.0f, 0);
        snprintf(tex, sizeof(tex), "entity/fish/tropical_%c_pattern_%d", large ? 'b' : 'a', ((pat >> 8) & 255) % 6 + 1);
        em_pass(d, large ? "tropical_fish_large#pattern" : "tropical_fish_small#pattern", "tropical", tex,
            (float)((pc >> 16) & 255U) / 255.0f, (float)((pc >> 8) & 255U) / 255.0f, (float)(pc & 255U) / 255.0f, 0);
        d->shadow = 0.15f; d->rot = EMR_TROPICAL;
        return 1;
    }
    case EMT_PUFFERFISH: {
        static const char *const lay[3] = {"pufferfish_small#main", "pufferfish_medium#main", "pufferfish_big#main"};
        int ps = e->fishVariant < 0 ? 0 : e->fishVariant > 2 ? 2 : e->fishVariant;

        em_pass(d, lay[ps], "puffer", "entity/fish/pufferfish", 1, 1, 1, 0);
        d->shadow = 0.1f + 0.1f * (float)ps; d->rot = EMR_PUFFER;
        return 1;
    }
    case EMT_IRON_GOLEM:
        em_pass(d, "iron_golem#main", "iron_golem", "entity/iron_golem/iron_golem", 1, 1, 1, 0);
        d->shadow = 0.7f; d->rot = EMR_IRON_GOLEM;
        return 1;
    case EMT_SNOW_GOLEM:
        em_pass(d, "snow_golem#main", "snow_golem", "entity/snow_golem/snow_golem", 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    case EMT_BLAZE:
        em_pass(d, "blaze#main", "blaze", "entity/blaze/blaze", 1, 1, 1, 0);
        d->shadow = 0.5f; d->fullBlock = 1;   /* BlazeRenderer.getBlockLightLevel */
        return 1;
    case EMT_GHAST:
        em_pass(d, "ghast#main", "ghast", e->charging ? "entity/ghast/ghast_shooting" : "entity/ghast/ghast", 1, 1, 1, 0);
        d->shadow = 1.5f;
        return 1;
    case EMT_ENDERMAN:
        em_pass(d, "enderman#main", "enderman", "entity/enderman/enderman", 1, 1, 1, 0);
        em_pass(d, "enderman#main", "enderman", "entity/enderman/enderman_eyes", 1, 1, 1, 1);
        d->shadow = 0.5f;
        return 1;
    case EMT_SILVERFISH:
        em_pass(d, "silverfish#main", "silverfish", "entity/silverfish/silverfish", 1, 1, 1, 0);
        d->shadow = 0.3f; d->flip = 180.0f;
        return 1;
    case EMT_ENDERMITE:
        em_pass(d, "endermite#main", "endermite", "entity/endermite/endermite", 1, 1, 1, 0);
        d->shadow = 0.3f; d->flip = 180.0f;
        return 1;
    case EMT_PHANTOM:
        em_pass(d, "phantom#main", "phantom", "entity/phantom/phantom", 1, 1, 1, 0);
        em_pass(d, "phantom#main", "phantom", "entity/phantom/phantom_eyes", 1, 1, 1, 1);
        d->shadow = 0.75f + 0.1f * (float)e->size;   /* PhantomRenderer.extractRenderState: 0.2 * size, approximate */
        d->rot = EMR_PHANTOM;
        return 1;
    case EMT_POLAR_BEAR:
        em_pass(d, e->baby ? "polar_bear_baby#main" : "polar_bear#main", e->baby ? "polar_bear_baby" : "polar_bear",
            e->baby ? "entity/bear/polarbear_baby" : "entity/bear/polarbear", 1, 1, 1, 0);
        d->shadow = 0.9f * (e->baby ? 0.5f : 1.0f); d->bodyScale = 1.2f;   /* PolarBearRenderer.scale */
        return 1;
    case EMT_HOGLIN: case EMT_ZOGLIN:
        snprintf(tex, sizeof(tex), "entity/hoglin/%s%s", e->type == EMT_ZOGLIN ? "zoglin" : "hoglin", e->baby ? "_baby" : "");
        em_pass(d, e->baby ? "hoglin_baby#main" : "hoglin#main", e->baby ? "hoglin_baby" : "hoglin", tex, 1, 1, 1, 0);
        d->shadow = 0.7f * (e->baby ? 0.5f : 1.0f);
        return 1;
    case EMT_WITCH:
        em_pass(d, "witch#main", "witch", "entity/witch/witch", 1, 1, 1, 0);
        d->shadow = 0.5f; d->bodyScale = 0.9375f;   /* WitchRenderer.scale */
        return 1;
    case EMT_WOLF: {
        int tame = (e->tamFlags & 4) != 0;

        vn = em_registry_name(cx, "wolf_variant", e->wolfVariant);
        if (vn[0] == '\0' || strcmp(vn, "pale") == 0) snprintf(tex, sizeof(tex), "entity/wolf/wolf");
        else snprintf(tex, sizeof(tex), "entity/wolf/wolf_%s", vn);
        if (tame) { size_t n = strlen(tex); snprintf(tex + n, sizeof(tex) - n, "_tame"); }
        if (e->baby) { size_t n = strlen(tex); snprintf(tex + n, sizeof(tex) - n, "_baby"); }
        em_pass(d, e->baby ? "wolf_baby#main" : "wolf#main", e->baby ? "wolf_baby" : "wolf", tex, 1, 1, 1, 0);
        if (tame) {
            /* WolfCollarLayer: the collar, red when no dye component says otherwise */
            em_pass(d, e->baby ? "wolf_baby#main" : "wolf#main", e->baby ? "wolf_baby" : "wolf",
                e->baby ? "entity/wolf/wolf_collar_baby" : "entity/wolf/wolf_collar", 0.69f, 0.18f, 0.15f, 0);
        }
        d->shadow = 0.5f * (e->baby ? 0.5f : 1.0f);
        return 1;
    }
    case EMT_SLIME:
        em_pass(d, "slime#main", "none", "entity/slime/slime", 1, 1, 1, 0);
        em_pass(d, "slime#outer", "none", "entity/slime/slime", 1, 1, 1, 0);
        d->shadow = (float)(e->size > 0 ? e->size : 1) * 0.25f; d->rot = EMR_SLIME;
        return 1;
    case EMT_MAGMA_CUBE:
        em_pass(d, "magma_cube#main", "none", "entity/slime/magmacube", 1, 1, 1, 0);
        d->shadow = (float)(e->size > 0 ? e->size : 1) * 0.25f; d->rot = EMR_SLIME; d->fullBlock = 1;
        return 1;
    case EMT_SQUID: case EMT_GLOW_SQUID: {
        int glow = e->type == EMT_GLOW_SQUID;

        snprintf(tex, sizeof(tex), "entity/squid/%ssquid%s", glow ? "glow_" : "", e->baby ? "_baby" : "");
        em_pass(d, glow ? (e->baby ? "glow_squid_baby#main" : "glow_squid#main") : (e->baby ? "squid_baby#main" : "squid#main"), "squid", tex, 1, 1, 1, 0);
        d->shadow = 0.7f * (e->baby ? 0.5f : 1.0f); d->rot = EMR_SQUID; d->fullBlock = glow;
        return 1;
    }
    case EMT_DOLPHIN:
        em_pass(d, e->baby ? "dolphin_baby#main" : "dolphin#main", "dolphin", e->baby ? "entity/dolphin/dolphin_baby" : "entity/dolphin/dolphin", 1, 1, 1, 0);
        d->shadow = 0.7f;
        return 1;
    case EMT_TURTLE:
        em_pass(d, e->baby ? "turtle_baby#main" : "turtle#main", "turtle", e->baby ? "entity/turtle/turtle_baby" : "entity/turtle/turtle", 1, 1, 1, 0);
        if (!e->baby) d->pass[0].hide = "egg_belly";
        d->shadow = e->baby ? 0.7f * 0.83f : 0.7f;
        return 1;
    case EMT_AXOLOTL: {
        static const char *const names[5] = {"lucy", "wild", "gold", "cyan", "blue"};

        snprintf(tex, sizeof(tex), "entity/axolotl/axolotl_%s%s", names[e->fishVariant >= 0 && e->fishVariant < 5 ? e->fishVariant : 0], e->baby ? "_baby" : "");
        em_pass(d, e->baby ? "axolotl_baby#main" : "axolotl#main", "none", tex, 1, 1, 1, 0);
        d->shadow = 0.5f;
        return 1;
    }
    case EMT_TADPOLE:
        em_pass(d, "tadpole#main", "tadpole", "entity/tadpole/tadpole", 1, 1, 1, 0);
        d->shadow = 0.14f;
        return 1;
    case EMT_WITHER: {
        /* WitherBossRenderer.getTextureLocation: the invulnerable skin flickers for the last 80 ticks of the spawn */
        int inv = e->b.invul;
        const char *tx = inv > 0 && (inv > 80 || inv / 5 % 2 != 1) ? "entity/wither/wither_invulnerable" : "entity/wither/wither";

        em_pass(d, "wither#main", "wither", tx, 1, 1, 1, 0);
        d->pass[0].mode = EMM_NORMAL;
        if (e->health <= 150.0f && e->health > 0.0f) {   /* WitherBoss.isPowered: half of the 300 health */
            em_pass(d, "wither#armor", "wither", "entity/wither/wither_armor", 0.35f, 0.35f, 0.35f, 1);
            d->pass[1].mode = EMM_SWIRL;
        }
        d->shadow = 1.0f; d->rot = EMR_WITHER; d->fullBlock = 1;
        return 1;
    }
    case EMT_GUARDIAN: case EMT_ELDER_GUARDIAN:
        em_pass(d, e->type == EMT_GUARDIAN ? "guardian#main" : "elder_guardian#main", "guardian",
            e->type == EMT_GUARDIAN ? "entity/guardian/guardian" : "entity/guardian/guardian_elder", 1, 1, 1, 0);
        d->shadow = e->type == EMT_GUARDIAN ? 0.5f : 1.2f;
        if (e->type == EMT_ELDER_GUARDIAN) d->bodyScale = 2.35f;   /* EntityType.ELDER_GUARDIAN scale attribute */
        return 1;
    case EMT_SHULKER: {
        static const char *const dye[16] = {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray", "light_gray",
            "cyan", "purple", "blue", "brown", "green", "red", "black"};

        if (e->b.color >= 0 && e->b.color < 16) snprintf(tex, sizeof(tex), "entity/shulker/shulker_%s", dye[e->b.color]);
        else snprintf(tex, sizeof(tex), "entity/shulker/shulker");
        em_pass(d, "shulker#main", "shulker", tex, 1, 1, 1, 0);
        d->shadow = 0.0f; d->rot = EMR_SHULKER;
        return 1;
    }
    case EMT_END_CRYSTAL:
        em_pass(d, "end_crystal#main", "end_crystal", "entity/end_crystal/end_crystal", 1, 1, 1, 0);
        d->shadow = 0.5f; d->rot = EMR_CRYSTAL; d->fullBlock = 1;
        return 1;
    case EMT_WARDEN:
        em_pass(d, "warden#main", "warden", "entity/warden/warden", 1, 1, 1, 0);
        em_pass(d, "warden#bioluminescent", "warden", "entity/warden/warden_bioluminescent_layer", 1, 1, 1, 1);
        d->pass[1].mode = EMM_EMISSIVE_ALPHA; d->pass[1].alphaKind = EMA_ONE;
        em_pass(d, "warden#pulsating_spots", "warden", "entity/warden/warden_pulsating_spots_1", 1, 1, 1, 1);
        d->pass[2].mode = EMM_EMISSIVE_ALPHA; d->pass[2].alphaKind = EMA_PULSE1;
        em_pass(d, "warden#pulsating_spots", "warden", "entity/warden/warden_pulsating_spots_2", 1, 1, 1, 1);
        d->pass[3].mode = EMM_EMISSIVE_ALPHA; d->pass[3].alphaKind = EMA_PULSE2;
        em_pass(d, "warden#tendrils", "warden", "entity/warden/warden", 1, 1, 1, 1);
        d->pass[4].mode = EMM_EMISSIVE_ALPHA; d->pass[4].alphaKind = EMA_TENDRIL;
        em_pass(d, "warden#heart", "warden", "entity/warden/warden_heart", 1, 1, 1, 1);
        d->pass[5].mode = EMM_EMISSIVE_ALPHA; d->pass[5].alphaKind = EMA_HEART;
        d->shadow = 0.9f;
        return 1;
    case EMT_ENDER_DRAGON:
        em_pass(d, "ender_dragon#main", "dragon", "entity/enderdragon/dragon", 1, 1, 1, 0);
        em_pass(d, "ender_dragon#main", "dragon", "entity/enderdragon/dragon_eyes", 1, 1, 1, 1);
        d->pass[1].mode = EMM_EMISSIVE_ALPHA; d->pass[1].alphaKind = EMA_ONE;
        d->shadow = 0.0f; d->rot = EMR_DRAGON; d->fullBlock = 0;
        return 1;
    default:
        return 0;
    }
}

static int em_has_model(int type)
{
    switch (type) {
    case EMT_PIG: case EMT_COW: case EMT_MOOSHROOM: case EMT_SHEEP: case EMT_CHICKEN: case EMT_CREEPER: case EMT_SPIDER:
    case EMT_CAVE_SPIDER: case EMT_ZOMBIE: case EMT_HUSK: case EMT_DROWNED: case EMT_SKELETON: case EMT_STRAY: case EMT_BOGGED:
    case EMT_WITHER_SKELETON: case EMT_VILLAGER:
    case EMT_COD: case EMT_SALMON: case EMT_TROPICAL_FISH: case EMT_PUFFERFISH: case EMT_SQUID: case EMT_GLOW_SQUID: case EMT_DOLPHIN:
    case EMT_TURTLE: case EMT_AXOLOTL: case EMT_TADPOLE:
    case EMT_IRON_GOLEM: case EMT_SNOW_GOLEM: case EMT_BLAZE: case EMT_GHAST: case EMT_ENDERMAN: case EMT_SILVERFISH:
    case EMT_ENDERMITE: case EMT_PHANTOM: case EMT_POLAR_BEAR: case EMT_HOGLIN: case EMT_ZOGLIN: case EMT_WITCH: case EMT_WOLF:
    case EMT_SLIME: case EMT_MAGMA_CUBE:
    case EMT_WITHER: case EMT_GUARDIAN: case EMT_ELDER_GUARDIAN: case EMT_SHULKER: case EMT_END_CRYSTAL: case EMT_WARDEN:
    case EMT_ENDER_DRAGON:
        return 1;
    default:
        return 0;
    }
}

/* ---- the entities the world tracks ---- */

static EmEnt *em_find(EmCtx *cx, int32_t id)
{
    int i;

    for (i = 0; i < cx->n; i++) if (cx->ent[i].used && cx->ent[i].id == id) return &cx->ent[i];
    return NULL;
}

static void em_remove(EmCtx *cx, int32_t id)
{
    int i;

    for (i = 0; i < cx->n; i++) {
        if (cx->ent[i].used && cx->ent[i].id == id) {
            cx->ent[i] = cx->ent[--cx->n];
            return;
        }
    }
}

/* skips one network NBT tag payload of the given type; returns 0 on a malformed or truncated tag */
static int em_nbt_skip(const uint8_t **p, const uint8_t *end, int type, int depth)
{
    static const int fixed[7] = {0, 1, 2, 4, 8, 4, 8};
    uint32_t n;

    if (depth > 32) return 0;
    if (type >= 1 && type <= 6) {
        if (end - *p < fixed[type]) return 0;
        *p += fixed[type];
        return 1;
    }
    switch (type) {
    case 7: case 11: case 12:
        if (end - *p < 4) return 0;
        n = ((uint32_t)(*p)[0] << 24) | ((uint32_t)(*p)[1] << 16) | ((uint32_t)(*p)[2] << 8) | (*p)[3];
        *p += 4;
        n *= type == 7 ? 1U : type == 11 ? 4U : 8U;
        if ((uint32_t)(end - *p) < n) return 0;
        *p += n;
        return 1;
    case 8:
        if (end - *p < 2) return 0;
        n = ((uint32_t)(*p)[0] << 8) | (*p)[1];
        *p += 2;
        if ((uint32_t)(end - *p) < n) return 0;
        *p += n;
        return 1;
    case 9: {
        int et;
        uint32_t cnt, i;

        if (end - *p < 5) return 0;
        et = (*p)[0];
        cnt = ((uint32_t)(*p)[1] << 24) | ((uint32_t)(*p)[2] << 16) | ((uint32_t)(*p)[3] << 8) | (*p)[4];
        *p += 5;
        for (i = 0; i < cnt; i++) if (!em_nbt_skip(p, end, et, depth + 1)) return 0;
        return 1;
    }
    case 10:
        for (;;) {
            int t;

            if (end - *p < 1) return 0;
            t = *(*p)++;
            if (t == 0) return 1;
            if (end - *p < 2) return 0;
            n = ((uint32_t)(*p)[0] << 8) | (*p)[1];
            *p += 2;
            if ((uint32_t)(end - *p) < n) return 0;
            *p += n;
            if (!em_nbt_skip(p, end, t, depth + 1)) return 0;
        }
    default:
        return 0;
    }
}

static int em_read_string(const uint8_t **p, const uint8_t *end, char *out, size_t cap)
{
    int32_t len = 0;
    size_t n;

    if (!pm_read_varint(p, end, &len) || len < 0 || (int32_t)(end - *p) < len) return 0;
    n = (size_t)len < cap - 1U ? (size_t)len : cap - 1U;
    memcpy(out, *p, n);
    out[n] = '\0';
    *p += len;
    return 1;
}

/* Configuration registry_data: the entry names of the variant registries, in id order. */
static void em_on_registry(EmCtx *cx, const unsigned char *payload, size_t size)
{
    const uint8_t *p = payload, *end = payload + size;
    char key[64];
    int32_t count = 0, i;
    EmRegistry *r;

    if (!em_read_string(&p, end, key, sizeof(key)) || strncmp(key, "minecraft:", 10) != 0) return;
    if (strcmp(key + 10, "pig_variant") != 0 && strcmp(key + 10, "cow_variant") != 0 && strcmp(key + 10, "chicken_variant") != 0 &&
            strcmp(key + 10, "cat_variant") != 0 && strcmp(key + 10, "wolf_variant") != 0 && strcmp(key + 10, "frog_variant") != 0) {
        return;
    }
    if (!pm_read_varint(&p, end, &count) || count < 0) return;
    {
        int ri;

        for (ri = 0; ri < cx->nreg && strcmp(cx->reg[ri].key, key + 10) != 0; ri++) {}
        if (ri == EM_REG_MAX) return;
        if (ri == cx->nreg) cx->nreg++;
        r = &cx->reg[ri];
    }
    memset(r, 0, sizeof(*r));
    snprintf(r->key, sizeof(r->key), "%s", key + 10);
    for (i = 0; i < count; i++) {
        char id[64];
        const char *nm;

        if (!em_read_string(&p, end, id, sizeof(id)) || p >= end) break;
        nm = strncmp(id, "minecraft:", 10) == 0 ? id + 10 : id;
        if (i < EM_REG_ENTRIES) snprintf(r->name[i], sizeof(r->name[i]), "%s", nm);
        r->n = i + 1 < EM_REG_ENTRIES ? i + 1 : EM_REG_ENTRIES;
        if (*p++ != 0) {
            int nt;

            if (p >= end) break;
            nt = *p++;
            if (!em_nbt_skip(&p, end, nt, 0)) break;
        }
    }
}

/* the play packets that carry what the models need: add_entity (type, head yaw), remove_entities, rotate_head,
 * swing_animation, damage_event, set_entity_data */
static void em_on_packet(EmCtx *cx, int32_t id, const unsigned char *payload, size_t size)
{
    const uint8_t *p = payload, *end = payload + size;
    int32_t eid = 0;
    EmEnt *e;

    switch (id) {
    case 1: {
        int32_t type = 0;
        int k;
        EmEnt *slot;

        if (!pm_read_varint(&p, end, &eid) || (size_t)(end - p) < 16U) break;
        p += 16;
        if (!pm_read_varint(&p, end, &type) || !em_has_model(type)) break;
        if ((size_t)(end - p) < 24U + 1U) break;
        p += 24;
        if (p[0] == 0) { p += 1; }
        else {
            uint8_t first;

            if ((size_t)(end - p) < 6U) break;
            first = p[0];
            p += 6;
            if (first & 4U) { int32_t skip; if (!pm_read_varint(&p, end, &skip)) break; }
        }
        if ((size_t)(end - p) < 3U) break;
        em_remove(cx, eid);
        if (cx->n >= EM_MAX_ENTS) break;
        slot = &cx->ent[cx->n++];
        memset(slot, 0, sizeof(*slot));
        slot->used = 1;
        slot->id = eid;
        slot->type = type;
        slot->a.yHeadRot = pm_angle(p[2]);
        slot->a.yRot = pm_angle(p[1]);
        slot->swellDir = -1;
        slot->variant = -1;   /* the accessor default is TEMPERATE; it is only sent when it differs */
        slot->villagerType = 2;
        slot->fishVariant = type == EMT_SALMON ? 1 : 0;   /* Salmon.Variant.DEFAULT is MEDIUM */
        {
            float rnd = (float)(((uint32_t)eid * 2654435761U) >> 8 & 0xFFFFU) / 65536.0f;

            slot->tentSpeed = 1.0f / (rnd + 1.0f) * 0.2f;   /* Squid's constructor: the client's own random */
        }
        slot->walkScale = 1.0f;
        slot->b.color = 16;                       /* Shulker DATA_COLOR_ID default: no dye */
        slot->b.showBottom = 1;                   /* EndCrystal DATA_SHOW_BOTTOM default true */
        slot->b.peekRaw = 0;
        slot->b.histHead = -1;
        slot->b.crystalTime = (int)(((uint32_t)eid * 2654435761U) >> 7 & 0xFFFFU);   /* EndCrystal.time starts at a random int */
        for (k = 0; k < 6; k++) slot->b.kfStart[k] = 0;
        break;
    }
    case 78: {
        int32_t n = 0, k;

        if (!pm_read_varint(&p, end, &n)) break;
        for (k = 0; k < n; k++) {
            if (!pm_read_varint(&p, end, &eid)) break;
            em_remove(cx, eid);
        }
        break;
    }
    case 85:
        if (pm_read_varint(&p, end, &eid) && p < end && (e = em_find(cx, eid)) != NULL) {
            if (e->a.init) pm_anim_head_to(&e->a, pm_angle(*p));
            else e->a.yHeadRot = pm_angle(*p);
        }
        break;
    case 123: {
        int32_t hand = 0, type = 0, dur = 0;

        if (pm_read_varint(&p, end, &eid) && pm_read_varint(&p, end, &hand) && pm_read_varint(&p, end, &type) &&
                pm_read_varint(&p, end, &dur) && (e = em_find(cx, eid)) != NULL && e->a.init) {
            pm_anim_swing(&e->a, hand == 0 ? 0 : 1, type, dur);
        }
        break;
    }
    case 34:
        /* ClientboundEntityEventPacket: Squid.handleEntityEvent 19 restarts the tentacle movement */
        if (size >= 5U) {
            int32_t who = (int32_t)(((uint32_t)payload[0] << 24) | ((uint32_t)payload[1] << 16) | ((uint32_t)payload[2] << 8) | payload[3]);

            if ((e = em_find(cx, who)) != NULL && (e->type == EMT_SQUID || e->type == EMT_GLOW_SQUID) && payload[4] == 19U) e->tentMove = 0.0f;
            /* IronGolem.handleEntityEvent 4 attack, 11 offer a flower, 34 stop; Hoglin / Zoglin 4 attack */
            if (e != NULL && (e->type == EMT_IRON_GOLEM || e->type == EMT_HOGLIN || e->type == EMT_ZOGLIN) && payload[4] == 4U) e->attackTick = 10;
            if (e != NULL && e->type == EMT_IRON_GOLEM && payload[4] == 11U) e->offerFlower = 400;
            if (e != NULL && e->type == EMT_IRON_GOLEM && payload[4] == 34U) e->offerFlower = 0;
            if (e != NULL && e->type == EMT_WARDEN) {
                /* Warden.handleEntityEvent: 4 attack (stops the roar), 61 tendrils, 62 sonic boom */
                if (payload[4] == 4U) { e->b.kfOn[4] = 0; e->b.kfOn[0] = 1; e->b.kfStart[0] = e->a.tickCount; }
                else if (payload[4] == 61U) e->b.tendril = 10;
                else if (payload[4] == 62U) { e->b.kfOn[1] = 1; e->b.kfStart[1] = e->a.tickCount; }
            }
        }
        break;
    case 25:
        if (pm_read_varint(&p, end, &eid) && (e = em_find(cx, eid)) != NULL) {
            e->a.walkSpeed = 1.5f;
            e->a.hurtTime = 10;
        }
        break;
    case 101: {
        McEntityMetadataPacket packet;
        McEntityMetadataIterator it;
        McEntityMetadataEntry entry;
        McPacketFamily family = MC_FAMILY_ENTITY_METADATA;
        McError err;

        memset(&packet, 0, sizeof(packet));
        mc_error_clear(&err);
        if (mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id, payload, size, MC_DECODE_VANILLA_COMPAT,
                &packet, sizeof(packet), &family, &err) != 0) {
            break;
        }
        if ((e = em_find(cx, packet.entity_id)) == NULL) break;
        if (!mc_entity_metadata_iterator(&packet, 777, &it)) break;
        while (mc_entity_metadata_iterator_next(&it, &entry)) {
            const uint8_t *v = entry.value.data;
            const uint8_t *vend = v + entry.value.size;
            int32_t num = 0;

            if (entry.index == EMD_MOB_FLAGS && v < vend) { e->mobFlags = v[0]; continue; }
            if (entry.index == EMD_POSE && e->type == EMT_WARDEN && pm_read_varint(&v, vend, &num)) {
                /* Warden.onSyncedDataUpdated: a pose starts its animation (ROARING 11, SNIFFING 12, EMERGING 13, DIGGING 14) */
                static const int kfOfPose[4] = {4, 5, 3, 2};

                e->b.pose = num;
                if (num >= 11 && num <= 14) { e->b.kfOn[kfOfPose[num - 11]] = 1; e->b.kfStart[kfOfPose[num - 11]] = e->a.tickCount; }
                continue;
            }
            switch (e->type) {
            case EMT_WITHER:
                if (entry.index >= EMD_WITHER_TARGET_A && entry.index < EMD_WITHER_TARGET_A + 3 && pm_read_varint(&v, vend, &num)) e->b.target[entry.index - EMD_WITHER_TARGET_A] = num;
                else if (entry.index == EMD_WITHER_INV && pm_read_varint(&v, vend, &num)) e->b.invul = num;
                break;
            case EMT_GUARDIAN: case EMT_ELDER_GUARDIAN:
                if (entry.index == EMD_GUARDIAN_MOVING && v < vend) e->b.moving = v[0];
                else if (entry.index == EMD_GUARDIAN_TARGET && pm_read_varint(&v, vend, &num)) { e->b.attackTarget = num; e->b.attackTime = 0; }
                break;
            case EMT_SHULKER:
                if (entry.index == EMD_SHULKER_FACE && pm_read_varint(&v, vend, &num)) e->b.face = num;
                else if (entry.index == EMD_SHULKER_PEEK && v < vend) e->b.peekRaw = v[0];
                else if (entry.index == EMD_SHULKER_COLOR && v < vend) e->b.color = v[0];
                break;
            case EMT_ENDER_DRAGON:
                if (entry.index == EMD_DRAGON_PHASE && pm_read_varint(&v, vend, &num)) e->b.phase = num;
                break;
            case EMT_WARDEN:
                if (entry.index == EMD_WARDEN_ANGER && pm_read_varint(&v, vend, &num)) e->b.anger = num;
                break;
            case EMT_END_CRYSTAL:
                if (entry.index == EMD_CRYSTAL_BEAM && v < vend) {
                    e->b.beamSet = v[0] != 0;
                    if (e->b.beamSet && vend - v >= 9) {
                        uint64_t pk = 0;
                        int q;

                        for (q = 0; q < 8; q++) pk = (pk << 8) | v[1 + q];
                        /* BlockPos.of(long): x 26 bits (signed) << 38, z 26 bits << 12, y 12 bits */
                        e->b.beamPos[0] = (int)((int64_t)pk >> 38);
                        e->b.beamPos[2] = (int)((int64_t)(pk << 26) >> 38);
                        e->b.beamPos[1] = (int)((int64_t)(pk << 52) >> 52);
                    }
                } else if (entry.index == EMD_CRYSTAL_BOTTOM && v < vend) e->b.showBottom = v[0];
                break;
            case EMT_SHEEP:
                if (entry.index == EMD_SHEEP_WOOL && v < vend) e->wool = v[0];
                break;
            case EMT_CREEPER:
                if (entry.index == EMD_CREEPER_SWELL_DIR && pm_read_varint(&v, vend, &num)) e->swellDir = num;
                else if (entry.index == EMD_CREEPER_POWERED && v < vend) e->powered = v[0];
                else if (entry.index == EMD_CREEPER_IGNITED && v < vend) e->ignited = v[0];
                break;
            case EMT_SALMON: case EMT_TROPICAL_FISH: case EMT_PUFFERFISH: case EMT_AXOLOTL:
                if (entry.index == EMD_FISH_VARIANT && pm_read_varint(&v, vend, &num)) e->fishVariant = num;
                break;
            case EMT_PIG:
                if (entry.index == EMD_PIG_VARIANT && pm_read_varint(&v, vend, &num)) e->variant = num;
                break;
            case EMT_COW:
                if (entry.index == EMD_COW_VARIANT && pm_read_varint(&v, vend, &num)) e->variant = num;
                break;
            case EMT_CHICKEN:
                if (entry.index == EMD_CHICKEN_VARIANT && pm_read_varint(&v, vend, &num)) e->variant = num;
                break;
            case EMT_MOOSHROOM:
                if (entry.index == EMD_MOOSHROOM_TYPE && pm_read_varint(&v, vend, &num)) e->mooshroom = num;
                break;
            case EMT_WOLF:
                if (entry.index == EMD_TAMABLE_FLAGS && v < vend) e->tamFlags = v[0];
                else if (entry.index == EMD_WOLF_VARIANT && pm_read_varint(&v, vend, &num)) e->wolfVariant = num;
                break;
            case EMT_GHAST:
                if (entry.index == EMD_GHAST_CHARGING && v < vend) e->charging = v[0];
                break;
            case EMT_ENDERMAN:
                if (entry.index == EMD_ENDERMAN_CREEPY && v < vend) e->creepy = v[0];
                break;
            case EMT_POLAR_BEAR:
                if (entry.index == EMD_POLAR_STANDING && v < vend) e->standing = v[0];
                break;
            case EMT_PHANTOM:
                if (entry.index == EMD_PHANTOM_SIZE && pm_read_varint(&v, vend, &num)) e->size = num;
                break;
            case EMT_SLIME: case EMT_MAGMA_CUBE:
                if (entry.index == EMD_CUBE_SIZE && pm_read_varint(&v, vend, &num)) e->size = num;
                break;
            case EMT_VILLAGER:
            case EMT_WANDERING_TRADER:
                if (entry.index == EMD_VILLAGER_UNHAPPY && pm_read_varint(&v, vend, &num)) e->unhappy = num > 0;
                else if (entry.index == EMD_VILLAGER_DATA) {
                    int32_t t = 0, pr = 0, lv = 0;

                    if (pm_read_varint(&v, vend, &t) && pm_read_varint(&v, vend, &pr) && pm_read_varint(&v, vend, &lv)) {
                        e->villagerType = t; e->villagerProf = pr; e->villagerLevel = lv;
                    }
                }
                break;
            default:
                break;
            }
        }
        break;
    }
    default:
        break;
    }
}

/* ---- the per tick state: LivingEntity.tick for a Mob on the client ---- */

static float em_rotate_if_necessary(float base, float target, float maxDiff)
{
    float delta = pm_wrap_degrees(target - base);

    return target - pm_clamp(delta, -maxDiff, maxDiff);
}

/* Mob.tickHeadTurn -> BodyRotationControl.clientTick */
static void em_body_control(EmEnt *e)
{
    PmAnim *a = &e->a;
    double xd = a->x - a->xo, zd = a->z - a->zo;

    if (xd * xd + zd * zd > (double)2.5000003e-7f) {
        a->yBodyRot = a->yRot;
        a->yHeadRot = em_rotate_if_necessary(a->yHeadRot, a->yBodyRot, 75.0f);
        e->lastStable = a->yHeadRot;
        e->headStable = 0;
    } else {
        if (fabsf(a->yHeadRot - e->lastStable) > 15.0f) {
            e->headStable = 0;
            e->lastStable = a->yHeadRot;
            a->yBodyRot = em_rotate_if_necessary(a->yBodyRot, a->yHeadRot, 75.0f);
        } else {
            e->headStable++;
            if (e->headStable > 10) {
                float fraction = pm_clamp((float)(e->headStable - 10) / 10.0f, 0.0f, 1.0f);
                float remaining = 75.0f * (1.0f - fraction);

                a->yBodyRot = em_rotate_if_necessary(a->yBodyRot, a->yHeadRot, remaining);
            }
        }
    }
}

/* the camera, for the guardian's eye (the entity it looks at when it has no target) */
static double em_cam[3];

static float em_rotlerp(float a, float b, float max)
{
    float diff = pm_wrap_degrees(b - a);

    if (diff > max) diff = max;
    if (diff < -max) diff = -max;
    return a + diff;
}

/* the per type client tick of the boss families: WitherBoss.aiStep (head turn), Guardian.aiStep (tail, spikes, attack time),
 * Shulker.updatePeekAmount, EnderDragon.aiStep (flap, flight history), Warden.tick (tendrils, heart), EndCrystal.tick */
static void em_boss_tick(EmEnt *e, const McEntityState *es)
{
    EmBoss *b = &e->b;
    PmAnim *a = &e->a;
    int i;

    switch (e->type) {
    case EMT_WITHER:
        for (i = 0; i < 2; i++) {
            if (b->tgtOk[i + 1]) {
                float rot = (a->yBodyRot + 180.0f * (float)i) * (float)(3.14159265358979323846 / 180.0);
                double hx = a->x + (double)pm_cos((double)rot) * 1.3, hy = a->y + 2.2, hz = a->z + (double)pm_sin((double)rot) * 1.3;
                double xd = b->tgtX[i + 1] - hx, yd = b->tgtY[i + 1] - hy, zd = b->tgtZ[i + 1] - hz, sd = sqrt(xd * xd + zd * zd);
                float yRotD = (float)(atan2(zd, xd) * 180.0 / 3.14159265358979323846) - 90.0f;
                float xRotD = (float)(-(atan2(yd, sd) * 180.0 / 3.14159265358979323846));

                b->xHead[i] = em_rotlerp(b->xHead[i], xRotD, 40.0f);
                b->yHead[i] = em_rotlerp(b->yHead[i], yRotD, 10.0f);
            } else {
                b->yHead[i] = em_rotlerp(b->yHead[i], a->yBodyRot, 10.0f);
            }
        }
        break;
    case EMT_GUARDIAN: case EMT_ELDER_GUARDIAN:
        b->tailO = b->tail;
        if (!e->inWater) b->tailSpeed = 2.0f;
        else if (b->moving) b->tailSpeed = b->tailSpeed < 0.5f ? 4.0f : b->tailSpeed + (0.5f - b->tailSpeed) * 0.1f;
        else b->tailSpeed = b->tailSpeed + (0.125f - b->tailSpeed) * 0.2f;
        b->tail += b->tailSpeed;
        b->spikesO = b->spikes;
        if (!e->inWater) {
            b->rng = b->rng * 1664525U + 1013904223U + (uint32_t)e->id;
            b->spikes = (float)(b->rng >> 8) / 16777216.0f;   /* random.nextFloat() */
        } else if (b->moving) b->spikes = b->spikes + (0.0f - b->spikes) * 0.25f;
        else b->spikes = b->spikes + (1.0f - b->spikes) * 0.06f;
        if (b->attackTarget > 0 && b->attackTime < (e->type == EMT_ELDER_GUARDIAN ? 60 : 80)) b->attackTime++;
        break;
    case EMT_SHULKER: {
        /* Shulker.updatePeekAmount */
        float target = (float)b->peekRaw * 0.01f;

        b->peekO = b->peek;
        if (b->peek != target) {
            if (b->peek > target) b->peek = pm_clamp(b->peek - 0.05f, target, 1.0f);
            else b->peek = pm_clamp(b->peek + 0.05f, 0.0f, target);
        }
        break;
    }
    case EMT_END_CRYSTAL:
        b->crystalTime++;
        break;
    case EMT_ENDER_DRAGON: {
        /* EnderDragon.aiStep: the flap speed from the motion, the flight history (y and yRot) */
        float hspeed = (float)sqrt(e->velX * e->velX + e->velZ * e->velZ), flapSpeed = 0.2f / (hspeed * 10.0f + 1.0f);
        int sitting = b->phase >= 5 && b->phase <= 7;

        b->flapTO = b->flapT;
        flapSpeed *= (float)pow(2.0, e->velY);
        if (e->alive) {
            b->flapT += sitting ? 0.1f : flapSpeed;
            b->dyingTick = 0;
            {
                float yr = pm_wrap_degrees(a->yRot);

                if (b->histHead < 0) {
                    for (i = 0; i < 64; i++) { b->histY[i] = a->y; b->histYRot[i] = yr; }
                    b->histHead = 0;
                } else {
                    b->histHead = (b->histHead + 1) & 63;
                    b->histY[b->histHead] = a->y; b->histYRot[b->histHead] = yr;
                }
            }
        } else {
            b->dyingTick++;   /* EnderDragon.tickDeath */
        }
        break;
    }
    case EMT_WARDEN:
        /* Warden.tick (client): the heart beats every getHeartBeatDelay ticks, the tendril and heart animations count down */
        {
            float anger = (float)b->anger / 80.0f;   /* AngerLevel.ANGRY minimum anger */
            int delay = 40 - (int)floorf(pm_clamp(anger, 0.0f, 1.0f) * 30.0f);

            if (a->tickCount % delay == 0) b->heart = 10;
            b->tendrilO = b->tendril; if (b->tendril > 0) b->tendril--;
            b->heartO = b->heart; if (b->heart > 0) b->heart--;
        }
        break;
    default:
        break;
    }
    (void)es;
}

/* One tick of a tracked mob: the client LivingEntity.tick with the position and rotation MEDIUM interpolated. */
static void em_tick_one(EmEnt *e, const McEntityState *es)
{
    PmAnim *a = &e->a;
    float distance;

    e->velX = es->delta_x; e->velY = es->delta_y; e->velZ = es->delta_z;
    memcpy(e->equip, es->equipment_item, sizeof(e->equip));
    e->onGround = fabs(es->delta_y) < 0.003;
    e->baby = es->baby;
    e->health = es->health;
    e->alive = es->alive && es->health > 0.0f;
    if (e->type == EMT_END_CRYSTAL) e->alive = 1;   /* not a living entity: no health, never dies on the client */
    e->walkScale = es->baby ? 3.0f : 1.0f;
    /* LivingEntity.baseTick: swingState.tick(), setOldPosAndRot, hurt time */
    a->swingOld = a->swingAnim;
    if (a->swingActive) {
        if (a->swingDur > 0) {
            float r = (float)a->swingTicks / (float)a->swingDur;

            a->swingAnim = r < 1.0f ? r : 1.0f;
        }
        if (a->swingTicks++ > a->swingDur) { a->swingActive = 0; a->swingAnim = 0.0f; }
    } else {
        a->swingAnim = 0.0f;
    }
    a->xo = a->x; a->yo = a->y; a->zo = a->z;
    a->yRotO = a->yRot;
    a->xRotO = a->xRot;
    a->yHeadRotO = a->yHeadRot;
    a->yBodyRotO = a->yBodyRot;
    a->tickCount++;
    if (a->hurtTime > 0) a->hurtTime--;
    /* aiStep: the interpolated position and rotation, the head turn, then the walk animation */
    a->x = es->x; a->y = es->y; a->z = es->z;
    a->yRot = es->y_rot;
    a->xRot = es->x_rot;
    if (a->headSteps > 0) {
        a->yHeadRot = (float)pm_rot_lerp_d(1.0 / (double)a->headSteps, (double)a->yHeadRot, (double)a->headTarget);
        a->headSteps--;
    }
    distance = (float)sqrt((a->x - a->xo) * (a->x - a->xo) + (a->z - a->zo) * (a->z - a->zo));
    if (e->alive) {
        float target = distance * 4.0f;

        if (target > 1.0f) target = 1.0f;
        a->walkSpeedOld = a->walkSpeed;
        a->walkSpeed = a->walkSpeed + (target - a->walkSpeed) * 0.4f;
        a->walkPosRaw = a->walkPosRaw + a->walkSpeed;
    } else {
        a->walkSpeedOld = a->walkSpeed = a->walkPosRaw = 0.0f;
    }
    em_body_control(e);
    while (a->yRot - a->yRotO < -180.0f) a->yRotO -= 360.0f;
    while (a->yRot - a->yRotO >= 180.0f) a->yRotO += 360.0f;
    while (a->yBodyRot - a->yBodyRotO < -180.0f) a->yBodyRotO -= 360.0f;
    while (a->yBodyRot - a->yBodyRotO >= 180.0f) a->yBodyRotO += 360.0f;
    while (a->xRot - a->xRotO < -180.0f) a->xRotO -= 360.0f;
    while (a->xRot - a->xRotO >= 180.0f) a->xRotO += 360.0f;
    while (a->yHeadRot - a->yHeadRotO < -180.0f) a->yHeadRotO -= 360.0f;
    while (a->yHeadRot - a->yHeadRotO >= 180.0f) a->yHeadRotO += 360.0f;
    if (e->alive) a->deathTime = 0; else if (a->deathTime < 20) a->deathTime++;
    /* the per type tick */
    if (e->type == EMT_SQUID || e->type == EMT_GLOW_SQUID) {
        /* Squid.aiStep on the client */
        float pi_ = 3.14159265f;

        e->xBodyO = e->xBody; e->zBodyO = e->zBody; e->tentMoveO = e->tentMove; e->tentAngleO = e->tentAngle;
        e->tentMove += e->tentSpeed;
        if (e->tentMove > pi_ * 2.0f) e->tentMove = pi_ * 2.0f;
        if (e->inWater) {
            float h = (float)sqrt(e->velX * e->velX + e->velZ * e->velZ);

            if (e->tentMove < pi_) {
                float f = e->tentMove / pi_;

                e->tentAngle = pm_sin((double)(f * f * pi_)) * pi_ * 0.25f;
                if (f > 0.75f) e->rotateSpeed = 1.0f; else e->rotateSpeed *= 0.8f;
            } else {
                e->tentAngle = 0.0f;
                e->rotateSpeed *= 0.99f;
            }
            a->yBodyRot += (-(float)atan2(e->velX, e->velZ) * (180.0f / pi_) - a->yBodyRot) * 0.1f;
            e->zBody += pi_ * e->rotateSpeed * 1.5f;
            e->xBody += (-(float)atan2((double)h, e->velY) * (180.0f / pi_) - e->xBody) * 0.1f;
        } else {
            e->tentAngle = fabsf(pm_sin((double)e->tentMove)) * pi_ * 0.25f;
            e->xBody += (-90.0f - e->xBody) * 0.02f;
        }
    } else if (e->type == EMT_CREEPER) {
        e->swellO = e->swell;
        if (e->ignited) e->swellDir = 1;
        e->swell += e->swellDir;
        if (e->swell < 0) e->swell = 0;
        if (e->swell >= 30) e->swell = 30;
    } else if (e->type == EMT_CHICKEN) {
        /* Chicken.aiStep: the flap of the wings; on the ground when it does not fall */
        int onGround = es->on_ground ? 1 : 0;

        e->flapO = e->flap;
        e->flapSpeedO = e->flapSpeed;
        e->flapSpeed += (onGround ? -1.0f : 4.0f) * 0.3f;
        e->flapSpeed = pm_clamp(e->flapSpeed, 0.0f, 1.0f);
        if (!onGround && e->flapping < 1.0f) e->flapping = 1.0f;
        e->flapping *= 0.9f;
        e->flap += e->flapping * 2.0f;
    }
    em_boss_tick(e, es);
    if (e->attackTick > 0) e->attackTick--;
    if (e->offerFlower > 0) e->offerFlower--;
    if (e->type == EMT_POLAR_BEAR) {
        /* PolarBear.tick: the stand animation follows the standing flag */
        e->standAnimO = e->standAnim;
        e->standAnim = pm_clamp(e->standAnim + (e->standing ? 1.0f : -1.0f), 0.0f, 6.0f);
    }
    if (e->type == EMT_SLIME || e->type == EMT_MAGMA_CUBE) {
        /* Slime.tick / decreaseSquish */
        e->squish += (e->targetSquish - e->squish) * 0.5f;
        e->squishO = e->squish;
        if (e->onGround && !e->wasOnGround) e->targetSquish = -0.5f;
        else if (!e->onGround && e->wasOnGround) e->targetSquish = 1.0f;
        e->wasOnGround = e->onGround;
        e->targetSquish *= 0.6f;
    }
}

typedef int (*EmFluidFn)(void *ctx, int x, int y, int z);

static void em_tick(EmCtx *cx, const McWorld *world, EmFluidFn fluid, void *fctx)
{
    int i;

    for (i = 0; i < cx->n; i++) {
        EmEnt *e = &cx->ent[i];
        McEntityState es;

        if (!e->used || !mc_world_entity_state(world, e->id, &es)) continue;
        if (!e->a.init) {
            float head = e->a.yHeadRot;

            pm_anim_spawn(&e->a, es.x, es.y, es.z, es.y_rot, es.x_rot, head);
            e->headStable = 0;
            e->lastStable = head;
        }
        e->eye = hud_entity_eye(&es);
        if (e->type == EMT_WITHER || e->type == EMT_GUARDIAN || e->type == EMT_ELDER_GUARDIAN) {
            /* the entities a wither aims its heads at / a guardian beams (the tracker has them when they are near) */
            int n = e->type == EMT_WITHER ? 3 : 1, q;

            for (q = 0; q < n; q++) {
                int32_t tid = e->type == EMT_WITHER ? e->b.target[q] : e->b.attackTarget;
                McEntityState ts;

                e->b.tgtOk[q] = tid > 0 && mc_world_entity_state(world, tid, &ts);
                if (e->b.tgtOk[q]) { e->b.tgtX[q] = ts.x; e->b.tgtY[q] = ts.y + hud_entity_eye(&ts); e->b.tgtZ[q] = ts.z; e->b.tpH[q] = (double)ts.height; e->b.tpY[q] = ts.y; }
            }
        }
        if (e->type == EMT_ENDER_DRAGON) {
            /* EnderDragon.checkCrystals: the nearest end crystal within 32 blocks */
            double best = 1.0e300;
            int q;

            e->b.nearOk = 0;
            for (q = 0; q < cx->n; q++) {
                const EmEnt *c = &cx->ent[q];
                double dx, dy, dz, dd;

                if (!c->used || c->type != EMT_END_CRYSTAL || !c->a.init) continue;
                dx = c->a.x - es.x; dy = c->a.y - es.y; dz = c->a.z - es.z; dd = dx * dx + dy * dy + dz * dz;
                if (fabs(dx) > 32.0 || fabs(dz) > 32.0 || dd >= best) continue;
                best = dd; e->b.nearOk = 1; e->b.nearPos[0] = c->a.x; e->b.nearPos[1] = c->a.y; e->b.nearPos[2] = c->a.z; e->b.nearTime = c->b.crystalTime;
            }
        }
        if (fluid != NULL) {
            int r = fluid(fctx, (int)floor((es.min_x + es.max_x) * 0.5), (int)floor((es.min_y + es.max_y) * 0.5), (int)floor((es.min_z + es.max_z) * 0.5));

            if (r >= 0) e->inWater = r;   /* -1: the mesher was busy, keep the last answer */
        }
        em_tick_one(e, &es);
    }
}

/* ---- one frame of one entity ---- */

/* the render state fields of the boss families (WitherRenderState, GuardianRenderState, ShulkerRenderState, EndCrystalRenderState,
 * EnderDragonRenderState, WardenRenderState) */
static void em_boss_state(const EmEnt *e, float partial, EmState *s, float bodyRot)
{
    const EmBoss *b = &e->b;
    const PmAnim *a = &e->a;
    int i;

    s->bodyRot = bodyRot;
    switch (e->type) {
    case EMT_WITHER:
        s->invulnerableTicks = b->invul > 0 ? (float)b->invul - partial : 0.0f;
        for (i = 0; i < 2; i++) { s->xHeadRots[i] = b->xHead[i]; s->yHeadRots[i] = b->yHead[i]; }
        s->isPowered = e->health <= 150.0f;
        break;
    case EMT_GUARDIAN: case EMT_ELDER_GUARDIAN: {
        /* GuardianRenderer.extractRenderState: the eye follows the target, else the camera */
        double ex = pm_lerpd((double)partial, a->xo, a->x), ey = pm_lerpd((double)partial, a->yo, a->y) + e->eye, ez = pm_lerpd((double)partial, a->zo, a->z);
        double lx, ly, lz, vx, vz, dx, dz, dl, dot, hr;
        float yaw, pitch;

        s->spikesAnimation = pm_lerp(partial, b->spikesO, b->spikes);
        s->tailAnimation = pm_lerp(partial, b->tailO, b->tail);
        if (b->attackTarget > 0 && b->tgtOk[0]) { lx = b->tgtX[0]; ly = b->tgtY[0]; lz = b->tgtZ[0]; }
        else { lx = em_cam[0]; ly = em_cam[1]; lz = em_cam[2]; }
        hr = (double)pm_lerp(partial, a->yHeadRotO, a->yHeadRot);
        yaw = (float)(-hr * (3.14159265358979323846 / 180.0));
        pitch = s->xRot * (float)(3.14159265358979323846 / 180.0);
        vx = (double)(pm_sin((double)yaw) * pm_cos((double)pitch)); vz = (double)(pm_cos((double)yaw) * pm_cos((double)pitch));
        /* GuardianModel.setupAnim: eye.y from the height difference, eye.x from the sideways dot product */
        s->eyeLook = 1;
        s->eyeY = ly - ey > 0.0 ? 0.0f : 1.0f;
        dx = ex - lx; dz = ez - lz; dl = sqrt(dx * dx + dz * dz);
        if (dl > 0.0) {
            double nx = dx / dl, nz = dz / dl, rx, rz;

            /* Vec3.yRot(PI/2) */
            rx = nx * cos(3.14159265358979323846 / 2.0) + nz * sin(3.14159265358979323846 / 2.0);
            rz = nz * cos(3.14159265358979323846 / 2.0) - nx * sin(3.14159265358979323846 / 2.0);
            dot = vx * rx + vz * rz;
        } else dot = 0.0;
        s->eyeX = pm_sqrtf((float)fabs(dot)) * 2.0f * (float)(dot > 0.0 ? 1.0 : dot < 0.0 ? -1.0 : 0.0);
        break;
    }
    case EMT_SHULKER:
        s->peekAmount = pm_lerp(partial, b->peekO, b->peek);
        s->yHeadRot = pm_rot_lerp(partial, a->yHeadRotO, a->yHeadRot);
        s->yBodyRot = bodyRot;
        break;
    case EMT_END_CRYSTAL:
        s->ageInTicks = (float)b->crystalTime + partial;
        s->showsBottom = b->showBottom;
        break;
    case EMT_ENDER_DRAGON:
        s->flapTime = pm_lerp(partial, b->flapTO, b->flapT);
        s->deathTime = b->dyingTick > 0 ? (float)b->dyingTick + partial : 0.0f;
        s->isLandingOrTakingOff = b->phase == 3 || b->phase == 4;
        s->isSitting = b->phase >= 5 && b->phase <= 7;
        /* the distance to the podium egg: the egg block is not known to the client, the podium column at the origin stands in for it */
        {
            double dx = a->x - 0.5, dy = a->y - 65.5, dz = a->z - 0.5;

            s->distanceToEgg = dx * dx + dy * dy + dz * dz;
        }
        s->partialTicks = e->alive ? partial : 0.0f;
        for (i = 0; i < 64; i++) {
            int h = (b->histHead - i) & 63;

            s->histY[i] = b->histHead < 0 ? a->y : b->histY[h];
            s->histYRot[i] = b->histHead < 0 ? a->yRot : b->histYRot[h];
        }
        break;
    case EMT_WARDEN:
        s->tendrilAnimation = pm_lerp(partial, (float)b->tendrilO, (float)b->tendril) / 10.0f;
        s->heartAnimation = pm_lerp(partial, (float)b->heartO, (float)b->heart) / 10.0f;
        for (i = 0; i < 6; i++) { s->kfOn[i] = b->kfOn[i]; s->kfStart[i] = b->kfStart[i]; }
        break;
    default:
        break;
    }
}

/* LivingEntityRenderer.extractRenderState + the model specific fields */
static void em_make_state(const EmEnt *e, float partial, EmState *s, float *bodyRot)
{
    const PmAnim *a = &e->a;
    float headRot = pm_rot_lerp(partial, a->yHeadRotO, a->yHeadRot);
    float spd;

    memset(s, 0, sizeof(*s));
    *bodyRot = pm_rot_lerp(partial, a->yBodyRotO, a->yBodyRot);
    s->yRot = pm_wrap_degrees(headRot - *bodyRot);
    s->xRot = pm_lerp(partial, a->xRotO, a->xRot);
    if (e->alive) {
        s->walkAnimationPos = (a->walkPosRaw - a->walkSpeed * (1.0f - partial)) * e->walkScale;
        spd = pm_lerp(partial, a->walkSpeedOld, a->walkSpeed);
        s->walkAnimationSpeed = spd < 1.0f ? spd : 1.0f;
    }
    s->ageInTicks = (float)a->tickCount + partial;
    s->scale = 1.0f;
    s->isBaby = e->baby;
    s->ageScale = e->baby ? 0.5f : 1.0f;
    s->headEatAngleScale = s->xRot * (float)(3.14159265358979323846 / 180.0);
    s->flap = pm_lerp(partial, e->flapO, e->flap);
    s->flapSpeed = pm_lerp(partial, e->flapSpeedO, e->flapSpeed);
    s->swelling = pm_lerp(partial, (float)e->swellO, (float)e->swell) / 28.0f;
    s->isUnhappy = e->unhappy;
    s->isInWater = e->inWater;
    s->isOnLand = !e->inWater && e->onGround;
    s->isMoving = e->velX * e->velX + e->velZ * e->velZ > 1.0e-7;
    s->tentacleAngle = pm_lerp(partial, e->tentAngleO, e->tentAngle);
    s->xBodyRot = pm_lerp(partial, e->xBodyO, e->xBody);
    s->zBodyRot = pm_lerp(partial, e->zBodyO, e->zBody);
    s->attackTicksRemaining = e->attackTick > 0 ? (float)e->attackTick - partial : 0.0f;   /* IronGolem.getAttackAnimationTick */
    s->offerFlowerTick = e->offerFlower;
    s->attackAnimationRemainingTicks = e->attackTick;                                         /* Hoglin */
    s->standScale = pm_lerp(partial, e->standAnimO, e->standAnim) / 6.0f;                     /* PolarBear.getStandingAnimationScale */
    s->flapTime = (float)(e->id * 3) + (float)a->tickCount + partial;                         /* Phantom.getUniqueFlapTickOffset */
    s->entityId = e->id;
    s->isCreepy = e->creepy;
    s->isSitting = (e->tamFlags & 1) != 0;
    s->tailAngle = (float)(3.14159265358979323846 / 5.0);
    if ((e->tamFlags & 4) != 0) s->tailAngle = (0.55f - (40.0f - e->health) * 0.02f) * (float)3.14159265358979323846;   /* Wolf.getTailAngle */
    s->cubeSize = (float)(e->size > 0 ? e->size : 1);
    s->squish = pm_lerp(partial, e->squishO, e->squish);
    em_boss_state(e, partial, s, *bodyRot);
    {
        PmState *h = &s->hm;

        h->xRot = s->xRot; h->yRot = s->yRot;
        h->walkPos = s->walkAnimationPos; h->walkSpeed = s->walkAnimationSpeed;
        h->speedValue = 1.0f;
        h->ageInTicks = s->ageInTicks;
        h->ageScale = s->ageScale;
        h->maxCharge = 25.0f;
        h->swingHand = a->swingActive ? a->swingHand : -1;
        h->swingType = a->swingType;
        h->swingAnimation = pm_swing_animation(a, partial);
        h->isBabyMob = e->baby;
        h->aggressive = (e->mobFlags & 4) != 0;
        h->hasMainItem = e->equip[0] > 0;
        h->mainArm = (e->mobFlags & 2) != 0;   /* Mob.isLeftHanded */
        {
            const char *mk = e->equip[0] > 0 ? mc_item_key(e->equip[0]) : NULL;

            h->holdingBow = mk != NULL && strcmp(mk, "minecraft:bow") == 0;   /* SkeletonRenderState.isHoldingBow */
        }
        switch (e->type) {
        case EMT_ZOMBIE: case EMT_HUSK: case EMT_DROWNED: case EMT_ZOMBIE_VILLAGER:
            h->mobArms = 1;
            break;
        case EMT_SKELETON: case EMT_STRAY: case EMT_BOGGED: case EMT_WITHER_SKELETON:
            h->mobArms = h->aggressive ? 2 : 0;
            /* AbstractSkeletonRenderer.getArmPose */
            if (h->aggressive && h->holdingBow) { if (h->mainArm == 0) h->rightPose = PM_ARM_BOW; else h->leftPose = PM_ARM_BOW; }
            break;
        default:
            break;
        }
    }
}

/* LivingEntityRenderer.submit's transform of a mob at pos, with the CreeperRenderer.scale hook */
static void em_frame(EmMat *m, const EmDesc *d, const EmEnt *e, const EmState *s, float bodyRot, float partial, const double pos[3])
{
    em_ident(m);
    em_translate(m, pos[0], pos[1], pos[2]);
    if (d->rot == EMR_CRYSTAL) {
        /* EndCrystalRenderer.submit: the model is not flipped like a living one */
        em_scale(m, 2.0, 2.0, 2.0);
        em_translate(m, 0.0, -0.5, 0.0);
        return;
    }
    if (d->rot == EMR_DRAGON) {
        /* EnderDragonRenderer.submit: yaw of the 7th sample back, tilt from the climb between the 5th and the 10th */
        double y5, y10, y7;
        float yr7, ya, yb;

        em_dragon_hist(s, 7, &y7, &yr7);
        em_dragon_hist(s, 5, &y5, &ya);
        em_dragon_hist(s, 10, &y10, &yb);
        em_rot_y(m, (double)(-yr7));
        em_rot_x(m, (double)((float)(y5 - y10) * 10.0f));
        em_translate(m, 0.0, 0.0, 1.0);
        em_scale(m, -1.0, -1.0, 1.0);
        em_translate(m, 0.0, -1.501, 0.0);
        (void)y7;
        return;
    }
    if (d->rot == EMR_PUFFER) em_translate(m, 0.0, (double)(pm_cos((double)(s->ageInTicks * 0.05f)) * 0.08f), 0.0);
    if (d->rot == EMR_SQUID) {
        /* SquidRenderer.setupRotations */
        em_translate(m, 0.0, e->baby ? 0.25 : 0.5, 0.0);
        em_rot_y(m, (double)(180.0f - bodyRot));
        em_rot_x(m, (double)s->xBodyRot);
        em_rot_y(m, (double)s->zBodyRot);
        em_translate(m, 0.0, e->baby ? -0.6 : -1.2, 0.0);
    } else {
    em_rot_y(m, (double)(180.0f - bodyRot - (d->rot == EMR_SHULKER ? 180.0f : 0.0f)));
    if (d->rot == EMR_SHULKER) {
        /* ShulkerRenderer.setupRotations: rotateAround the opposite of the attach face's rotation at (0, 0.5, 0) */
        static const int opp[6] = {1, 0, 3, 2, 5, 4};

        em_translate(m, 0.0, 0.5, 0.0);
        switch (opp[e->b.face >= 0 && e->b.face < 6 ? e->b.face : 0]) {
        case 0: em_rot_x(m, 180.0); break;
        case 2: em_rot_x(m, 90.0); em_rot_z(m, 180.0); break;
        case 3: em_rot_x(m, 90.0); break;
        case 4: em_rot_x(m, 90.0); em_rot_z(m, 90.0); break;
        case 5: em_rot_x(m, 90.0); em_rot_z(m, -90.0); break;
        default: break;
        }
        em_translate(m, 0.0, -0.5, 0.0);
    }
    if (!e->alive && e->a.deathTime > 0) {
        float fall = pm_sqrtf(((float)e->a.deathTime + partial - 1.0f) / 20.0f * 1.6f);

        em_rot_z(m, (double)((fall < 1.0f ? fall : 1.0f) * d->flip));
    }
    if (d->rot == EMR_COD || d->rot == EMR_TROPICAL) {
        /* CodRenderer / TropicalFishRenderer.setupRotations */
        em_rot_y(m, (double)(4.3f * pm_sin((double)(0.6f * s->ageInTicks))));
        if (!s->isInWater) {
            if (d->rot == EMR_COD) em_translate(m, 0.1, 0.1, -0.1); else em_translate(m, 0.2, 0.1, 0.0);
            em_rot_z(m, 90.0);
        }
    } else if (d->rot == EMR_IRON_GOLEM) {
        /* IronGolemRenderer.setupRotations: the waddle */
        if (s->walkAnimationSpeed >= 0.01f) {
            float wp = s->walkAnimationPos + 6.0f;

            em_rot_z(m, (double)(6.5f * (fabsf(fmodf(wp, 13.0f) - 6.5f) - 3.25f) / 3.25f));
        }
    } else if (d->rot == EMR_PHANTOM) {
        em_rot_x(m, (double)s->xRot);   /* PhantomRenderer.setupRotations */
    } else if (d->rot == EMR_SALMON) {
        float amp = s->isInWater ? 1.0f : 1.3f, ang = s->isInWater ? 1.0f : 1.7f;

        em_rot_y(m, (double)(amp * 4.3f * pm_sin((double)(ang * 0.6f * s->ageInTicks))));
        if (!s->isInWater) { em_translate(m, 0.2, 0.1, 0.0); em_rot_z(m, 90.0); }
    }
    }
    em_scale(m, -1.0, -1.0, 1.0);
    if (d->swell) {
        float g = s->swelling;
        float wobble = 1.0f + pm_sin((double)(g * 100.0f)) * g * 0.01f;
        float sc, hs;

        g = pm_clamp(g, 0.0f, 1.0f);
        g *= g;
        g *= g;
        sc = (1.0f + g * 0.4f) * wobble;
        hs = (1.0f + g * 0.1f) / wobble;
        em_scale(m, (double)sc, (double)hs, (double)sc);
    }
    if (d->bodyScale != 1.0f) em_scale(m, (double)d->bodyScale, (double)d->bodyScale, (double)d->bodyScale);
    if (d->rot == EMR_WITHER) {
        /* WitherBossRenderer.scale: 2, shrinking while it charges */
        float ws = 2.0f;

        if (s->invulnerableTicks > 0.0f) ws -= s->invulnerableTicks / 220.0f * 0.5f;
        em_scale(m, (double)ws, (double)ws, (double)ws);
    }
    if (d->rot == EMR_PHANTOM) {
        /* PhantomRenderer.scale */
        float ps = 1.0f + 0.15f * (float)(e->size > 0 ? e->size : 0);

        em_scale(m, (double)ps, (double)ps, (double)ps);
        em_translate(m, 0.0, 1.3125, 0.1875);
    }
    if (d->rot == EMR_SLIME) {
        /* AbstractCubeMobRenderer.applySizeAndSquish */
        float ss = s->squish / (s->cubeSize * 0.5f + 1.0f), w = 1.0f / (ss + 1.0f);

        em_scale(m, (double)(w * s->cubeSize), (double)(1.0f / w * s->cubeSize), (double)(w * s->cubeSize));
    }
    em_translate(m, 0.0, -1.501, 0.0);
}

/* the sprite rectangles of the textures of an entity (the atlas; the caller holds nothing locked) */
typedef struct {
    char path[80];
    float u0, v0, u1, v1;
} EmSprite;

#define EM_MAX_SPRITES 160
typedef struct {
    EmSprite s[EM_MAX_SPRITES];
    int n;
} EmSpriteCache;

static const EmSprite *em_sprite(EmSpriteCache *c, HMesher *mesher, const char *path)
{
    int i;
    Sprite *sp;

    for (i = 0; i < c->n; i++) if (strcmp(c->s[i].path, path) == 0) return &c->s[i];
    if (c->n >= EM_MAX_SPRITES || mesher == NULL) return NULL;
    if (!pm_lock_held) pthread_mutex_lock(&mesher->lock);
    sp = get_sprite(mesher, path);
    if (!pm_lock_held) pthread_mutex_unlock(&mesher->lock);
    if (sp == NULL) return NULL;
    snprintf(c->s[c->n].path, sizeof(c->s[c->n].path), "%s", path);
    c->s[c->n].u0 = sp->u0; c->s[c->n].v0 = sp->v0; c->s[c->n].u1 = sp->u1; c->s[c->n].v1 = sp->v1;
    return &c->s[c->n++];
}

/* ItemStackRenderState.LayerRenderState.submit: the model of an item (THIRD_PERSON display transform) under m, lit
 * like an entity (the normal in world space) */
static void em_emit_item(HVertexBuf *buf, const HItemMesh *mesh, const EmMat *m, int left, int sky, int blk)
{
    int pi, qi, k, c;

    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];
        HDisp d = part->disp[left && part->disp[HD_TP_LEFT].present ? HD_TP_LEFT : HD_TP_RIGHT];

        if (left) { d.tr[0] = -d.tr[0]; d.rot[1] = -d.rot[1]; d.rot[2] = -d.rot[2]; }   /* ItemTransform.apply(leftHand) */
        for (qi = 0; qi < part->nq; qi++) {
            const Quad *q = &part->q[qi];
            double w[4][3], e1[3], e2[3], n[3], len, shade;
            uint32_t tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
            HVertex vt[4];

            for (k = 0; k < 4; k++) {
                float loc[3];

                hud_display_point(&d, q->p[k], loc);
                for (c = 0; c < 3; c++) {
                    w[k][c] = m->m[c * 4] * (double)loc[0] + m->m[c * 4 + 1] * (double)loc[1] + m->m[c * 4 + 2] * (double)loc[2] + m->m[c * 4 + 3];
                }
            }
            for (c = 0; c < 3; c++) { e1[c] = w[1][c] - w[0][c]; e2[c] = w[2][c] - w[1][c]; }
            n[0] = e1[1] * e2[2] - e1[2] * e2[1];
            n[1] = e1[2] * e2[0] - e1[0] * e2[2];
            n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (len < 1e-12) continue;
            for (c = 0; c < 3; c++) n[c] /= len;
            shade = (double)em_light(n);
            for (k = 0; k < 4; k++) {
                hv_set(buf, &vt[k], w[k][0], w[k][1], w[k][2], q->uv[k][0], q->uv[k][1], (float)((double)((tint >> 16) & 255U) * shade),
                    (float)((double)((tint >> 8) & 255U) * shade), (float)((double)(tint & 255U) * shade), 255, (float)sky * 17.0f, (float)blk * 17.0f);
            }
            vbuf_push(buf, vt);
        }
    }
}

/* the GROUND/THIRD_PERSON mesh of an item id, baked under the mesher lock when it is not cached yet */
static const HItemMesh *em_item_mesh(HMesher *mesher, int item, int ctx)
{
    const HItemMesh *mesh;

    if (item > 0 && item < HUD_ITEM_CACHE && hud_cache[ctx] != NULL && hud_cache[ctx][item].state == 1) return &hud_cache[ctx][item].mesh;
    if (mesher == NULL || item <= 0) return NULL;
    if (!pm_lock_held) pthread_mutex_lock(&mesher->lock);
    mesh = hud_item_cached(mesher, item, ctx);
    if (!pm_lock_held) pthread_mutex_unlock(&mesher->lock);
    return mesh;
}

/* ItemInHandLayer.submit: the items of both hands of a humanoid model. hands: 1 HumanoidModel.translateToHand,
 * 2 SkeletonModel.translateToHand (the arm pivot moves one unit toward the body) */
static void em_emit_hands(HVertexBuf *itm, HMesher *mesher, const EmLayer *L, const EmPose *po, const EmMat *frame, const EmEnt *e,
    int hands, int sky, int blk)
{
    int arm;

    for (arm = 0; arm < 2; arm++) {   /* HumanoidArm.RIGHT, LEFT */
        int pi = em_p(L, arm == 0 ? "right_arm" : "left_arm");
        int mainArm = (e->mobFlags & 2) != 0;
        int item = e->equip[arm == mainArm ? 0 : 1];   /* ArmedEntityRenderState: the main hand is on the main arm */
        const HItemMesh *mesh;
        EmPose p2;
        EmMat mats[EM_MAX_PARTS], hm;
        float offX = e->baby ? 0.0f : 1.0f, offY = e->baby ? 1.0f : 2.0f, offZ = e->baby ? -4.5f : -10.0f;

        if (pi < 0 || item <= 0) continue;
        mesh = em_item_mesh(mesher, item, arm == 0 ? HC_TP_RIGHT : HC_TP_LEFT);
        if (mesh == NULL) continue;
        p2 = *po;
        if (hands == 2) p2.v[pi][EM_X] += arm == 0 ? 1.0f : -1.0f;
        em_layer_mats(L, &p2, frame, mats);
        hm = mats[pi];
        em_rot_x(&hm, -90.0);
        em_rot_y(&hm, 180.0);
        em_translate(&hm, (double)((arm == 1 ? -1.0f : 1.0f) * offX / 16.0f), (double)(offY / 16.0f), (double)(offZ / 16.0f));
        em_emit_item(itm, mesh, &hm, arm == 1, sky, blk);
    }
}

/* ---- HumanoidArmorLayer ---- */

/* the equipment asset of an armour item worn in a slot (the item's equippable component: 2 feet, 3 legs, 4 chest, 5 head) */
static const char *em_armor_asset(int item, int slot)
{
    static const struct { const char *suffix; int slot; } SUF[4] = {{"_boots", 2}, {"_leggings", 3}, {"_chestplate", 4}, {"_helmet", 5}};
    static const struct { const char *item; const char *asset; } MAT[] = {
        {"leather", "leather"}, {"chainmail", "chainmail"}, {"iron", "iron"}, {"golden", "gold"}, {"diamond", "diamond"},
        {"netherite", "netherite"}, {"copper", "copper"}, {"turtle", "turtle_scute"}
    };
    const char *key = item > 0 ? mc_item_key(item) : NULL;
    size_t kl, i, j;

    if (key == NULL) return NULL;
    if (strncmp(key, "minecraft:", 10) == 0) key += 10;
    kl = strlen(key);
    for (i = 0; i < 4; i++) {
        size_t sl = strlen(SUF[i].suffix);

        if (SUF[i].slot != slot || kl <= sl || strcmp(key + kl - sl, SUF[i].suffix) != 0) continue;
        for (j = 0; j < sizeof(MAT) / sizeof(MAT[0]); j++) {
            if (strlen(MAT[j].item) == kl - sl && strncmp(key, MAT[j].item, kl - sl) == 0) return MAT[j].asset;
        }
    }
    return NULL;
}

/* HumanoidArmorLayer.submit: the four armour models posed like the body (the same setupAnim on the same state),
 * each with its equipment textures (leather: the undyed colour, then the overlay) */
static void em_emit_armor(HVertexBuf *buf, EmSpriteCache *sc, HMesher *mesher, const char *prefix, int baby, const int32_t equip[8],
    const PmPose *pp, const EmMat *frame, int sky, int blk, float tr, float tg, float tb)
{
    static const char *const partNames[PM_NPARTS] = {"head", "body", "right_arm", "left_arm", "right_leg", "left_leg"};
    static const int order[4] = {4, 3, 2, 5};   /* chest, legs, feet, head */
    static const char *const slotName[6] = {NULL, NULL, "boots", "leggings", "chestplate", "helmet"};
    int n, k, i;

    for (n = 0; n < 4; n++) {
        int slot = order[n];
        const char *asset = em_armor_asset(equip[slot], slot);
        char lname[64], tex[2][96];
        const EmLayer *L;
        EmPose po;
        int passes = 0;

        if (asset == NULL) continue;
        snprintf(lname, sizeof(lname), "%s#%s", prefix, slotName[slot]);
        L = em_layer(lname);
        if (L == NULL) continue;
        em_pose_reset(L, &po);
        for (i = 0; i < PM_NPARTS; i++) {
            int pi = em_p(L, partNames[i]);

            if (pi < 0) continue;
            po.v[pi][EM_X] = pp->p[i].x; po.v[pi][EM_Y] = pp->p[i].y; po.v[pi][EM_Z] = pp->p[i].z;
            po.v[pi][EM_RX] = pp->p[i].rx; po.v[pi][EM_RY] = pp->p[i].ry; po.v[pi][EM_RZ] = pp->p[i].rz;
        }
        {
            const char *dir = baby ? "humanoid_baby" : slot == 3 ? "humanoid_leggings" : "humanoid";

            snprintf(tex[0], sizeof(tex[0]), "entity/equipment/%s/%s", dir, asset);
            passes = 1;
            if (strcmp(asset, "leather") == 0) { snprintf(tex[1], sizeof(tex[1]), "entity/equipment/%s/leather_overlay", dir); passes = 2; }
        }
        for (k = 0; k < passes; k++) {
            const EmSprite *sp = em_sprite(sc, mesher, tex[k]);
            EmPaint pt;

            if (sp == NULL) continue;
            pt.su0 = sp->u0; pt.sv0 = sp->v0; pt.su1 = sp->u1; pt.sv1 = sp->v1;
            /* Equippable dyeable: color_when_undyed -6265536 (0xA06540) on the first layer of leather */
            pt.r = (k == 0 && passes == 2 ? 160.0f / 255.0f : 1.0f) * tr;
            pt.g = (k == 0 && passes == 2 ? 101.0f / 255.0f : 1.0f) * tg;
            pt.b = (k == 0 && passes == 2 ? 64.0f / 255.0f : 1.0f) * tb;
            pt.sky = sky; pt.blk = blk; pt.emissive = 0;
            em_emit_layer(buf, L, &po, frame, &pt);
        }
    }
}

static EmSpriteCache em_sprites;

/* the armour of a player: the LivingEntityRenderer stack of pm_frame_point as a matrix */
static void em_emit_player_armor(HVertexBuf *buf, HMesher *mesher, const PmEnt *e, const PmPose *pose, const PmFrame *fr, int sky, int blk)
{
    EmMat m;
    double sc = (double)fr->scale;

    em_ident(&m);
    em_translate(&m, fr->pos[0], fr->pos[1], fr->pos[2]);
    em_rot_y(&m, (double)(180.0f - fr->bodyRot));
    if (fr->deathRoll != 0.0f) em_rot_z(&m, (double)fr->deathRoll);
    if (fr->swimAngle != 0.0f) em_rot_x(&m, (double)fr->swimAngle);
    if (fr->swimming) em_translate(&m, 0.0, -1.0, 0.3);
    em_scale(&m, -sc, -sc, sc);
    em_translate(&m, 0.0, -1.501, 0.0);
    em_emit_armor(buf, &em_sprites, mesher, pm_skin_slim(e->skin) ? "player_slim" : "player", 0, e->equip, pose, &m, sky, blk, 1.0f, 1.0f, 1.0f);
}

static const char *em_armor_prefix(int type, int baby)
{
    switch (type) {
    case EMT_ZOMBIE: return baby ? "zombie_baby" : "zombie";
    case EMT_HUSK: return baby ? "husk_baby" : "husk";
    case EMT_DROWNED: return baby ? "drowned_baby" : "drowned";
    case EMT_SKELETON: return "skeleton";
    case EMT_STRAY: return "stray";
    case EMT_BOGGED: return "bogged";
    case EMT_WITHER_SKELETON: return "wither_skeleton";
    default: return NULL;
    }
}

/* the buffers of the translucent and the additive layers of the frame (set by the render loop; NULL: those layers are not drawn) */
static HVertexBuf *em_buf_trans, *em_buf_add;

/* Draws one entity: every pass of its renderer (the body, then the layers), the animation of each model
 * ticked and posed for this frame. pos is the interpolated position, sky and blk the light there. */
static void em_emit_entity(HVertexBuf *buf, HVertexBuf *itm, EmCtx *cx, EmSpriteCache *sc, HMesher *mesher, const EmEnt *e, float partial,
    const double pos[3], int sky, int blk)
{
    EmDesc d;
    EmState st;
    EmMat frame;
    float bodyRot, tr = 1.0f, tg = 1.0f, tb = 1.0f;
    int k;

    if (!e->a.init || !em_describe(cx, e, &d)) return;
    em_make_state(e, partial, &st, &bodyRot);
    em_frame(&frame, &d, e, &st, bodyRot, partial, pos);
    if (e->a.hurtTime > 0 || e->a.deathTime > 0) { tg = 0.55f; tb = 0.55f; }   /* the red overlay (approximated by a tint) */
    for (k = 0; k < d.npass; k++) {
        const EmPass *ps = &d.pass[k];
        const EmLayer *L = em_layer(ps->layer);
        EmAnimFn fn = em_anim_by_name(ps->anim);
        const EmSprite *sp = em_sprite(sc, mesher, ps->tex);
        EmPose po;
        EmPaint pt;
        EmState pst = st;

        if (L == NULL || fn == NULL || sp == NULL) continue;
        if (st.hm.mobArms == 0 && e->type >= 0) { /* nothing: mobArms is already set per type */ }
        em_pose_reset(L, &po);
        fn(L, &po, &pst);
        if (ps->hide != NULL) {
            int hp = em_p(L, ps->hide);

            if (hp >= 0) { po.v[hp][EM_SX] = 0.0f; po.v[hp][EM_SY] = 0.0f; po.v[hp][EM_SZ] = 0.0f; }
        }
        pt.su0 = sp->u0; pt.sv0 = sp->v0; pt.su1 = sp->u1; pt.sv1 = sp->v1;
        pt.r = ps->tint[0] * tr; pt.g = ps->tint[1] * tg; pt.b = ps->tint[2] * tb;
        pt.sky = sky; pt.blk = d.fullBlock ? 15 : blk;
        pt.emissive = ps->emissive;
        if (ps->mode != EMM_NORMAL || (e->type == EMT_ENDER_DRAGON && st.deathTime > 0.0f && k == 0)) {
            /* the translucent and additive layers go to their own buffers (drawn after the opaque ones) */
            HVertexBuf *dst = ps->mode == EMM_SWIRL ? em_buf_add : em_buf_trans;
            float alpha = 1.0f, t = st.ageInTicks;

            if (dst == NULL) continue;
            switch (ps->alphaKind) {
            case EMA_PULSE1: alpha = pm_cos((double)(t * 0.045f)) * 0.25f; if (alpha < 0.0f) alpha = 0.0f; break;
            case EMA_PULSE2: alpha = pm_cos((double)(t * 0.045f + 3.14159265f)) * 0.25f; if (alpha < 0.0f) alpha = 0.0f; break;
            case EMA_TENDRIL: alpha = st.tendrilAnimation; break;
            case EMA_HEART: alpha = st.heartAnimation; break;
            default: break;
            }
            if (e->type == EMT_ENDER_DRAGON && st.deathTime > 0.0f && k == 0) alpha = 1.0f - st.deathTime / 200.0f;   /* approximates the dissolve */
            if (alpha <= 0.0f) continue;
            if (ps->emissive) { pt.r = ps->tint[0]; pt.g = ps->tint[1]; pt.b = ps->tint[2]; }
            em_emit_layer_ex(dst, L, &po, &frame, &pt, (int)(alpha * 255.0f + 0.5f), ps->mode == EMM_SWIRL,
                ps->mode == EMM_SWIRL ? fmodf(pm_cos((double)(t * 0.02f)) * 3.0f, 1.0f) : 0.0f, ps->mode == EMM_SWIRL ? fmodf(t * 0.01f, 1.0f) : 0.0f);
            continue;
        }
        em_emit_layer(buf, L, &po, &frame, &pt);
        if (fn == em_anim_humanoid && k == 0 && itm != NULL) {
            em_emit_hands(itm, mesher, L, &po, &frame, e, e->type == EMT_SKELETON || e->type == EMT_STRAY || e->type == EMT_BOGGED ||
                e->type == EMT_WITHER_SKELETON ? 2 : 1, sky, blk);
        }
        if (fn == em_anim_humanoid && k == 0 && em_armor_prefix(e->type, e->baby) != NULL) {
            static const char *const names[PM_NPARTS] = {"head", "body", "right_arm", "left_arm", "right_leg", "left_leg"};
            PmPose pp;
            int q;

            memset(&pp, 0, sizeof(pp));
            for (q = 0; q < PM_NPARTS; q++) {
                int pi = em_p(L, names[q]);

                if (pi < 0) continue;
                pp.p[q].x = po.v[pi][EM_X]; pp.p[q].y = po.v[pi][EM_Y]; pp.p[q].z = po.v[pi][EM_Z];
                pp.p[q].rx = po.v[pi][EM_RX]; pp.p[q].ry = po.v[pi][EM_RY]; pp.p[q].rz = po.v[pi][EM_RZ];
            }
            em_emit_armor(buf, sc, mesher, em_armor_prefix(e->type, e->baby), e->baby, e->equip, &pp, &frame, sky, blk, tr, tg, tb);
        }
    }
}

static EmCtx em_ctx;

/* ===== ENTITY MODELS END ===== */

/* ===== PROJECTILES BEGIN ===== */
/* The projectiles of 26.3 (arrows, tridents, thrown items, fireballs, wind charges, fireworks): what the renderer
 * of each type draws (ArrowRenderer / ThrownTridentRenderer / WindChargeRenderer model layers, the camera facing
 * item of ThrownItemRenderer and FireworkEntityRenderer) and the client side tick that keeps them moving between
 * the sparse packets the server sends for them (the vanilla client ticks a projectile with its own physics and the
 * server only corrects it). Pure C; tests/high_projectile_test.c checks the physics and the orientation. */

typedef struct {
    int8_t noGravity;            /* Entity.DATA_NO_GRAVITY (index 5) */
    int8_t inGround;             /* AbstractArrow.IN_GROUND (index 10) */
    int8_t foil;                 /* ThrownTrident.ID_FOIL (index 12) */
    int8_t angled;               /* FireworkRocketEntity.DATA_SHOT_AT_ANGLE (index 10) */
    int32_t color;               /* Arrow.ID_EFFECT_COLOR (index 11), -1 none */
} PjMeta;

enum { PJK_NONE, PJK_ARROW, PJK_TRIDENT, PJK_WIND, PJK_ITEM };
enum {
    PJT_ARROW = 6, PJT_BREEZE_WIND_CHARGE = 18, PJT_EGG = 40, PJT_ENDER_PEARL = 45, PJT_EXPERIENCE_BOTTLE = 49,
    PJT_EYE_OF_ENDER = 51, PJT_FIREBALL = 53, PJT_FIREWORK_ROCKET = 54, PJT_SPLASH_POTION = 108, PJT_LINGERING_POTION = 109,
    PJT_SMALL_FIREBALL = 121, PJT_SNOWBALL = 123, PJT_SPECTRAL_ARROW = 126, PJT_TRIDENT = 139, PJT_WIND_CHARGE = 147
};

typedef struct {
    int type, kind;
    const char *item;            /* the item whose model a thrown item shows (the entity's own stack wins) */
    float scale;                 /* ThrownItemRenderer.scale */
    int fullBright;              /* ThrownItemRenderer.fullBright: block light 15 */
    double gravity, inertia;     /* Entity.getDefaultGravity, the air inertia of the type's tick */
    int rotates;                 /* Projectile.updateRotation: the rotation follows the velocity */
    int firework;                /* FireworkRocketEntity.tick: *1.15 horizontal, +0.04 up */
} PjDesc;

static const PjDesc PJ_TYPES[] = {
    {PJT_ARROW, PJK_ARROW, NULL, 1.0f, 0, 0.05, 0.99, 1, 0},
    {PJT_SPECTRAL_ARROW, PJK_ARROW, NULL, 1.0f, 0, 0.05, 0.99, 1, 0},
    {PJT_TRIDENT, PJK_TRIDENT, NULL, 1.0f, 0, 0.05, 0.99, 1, 0},
    {PJT_WIND_CHARGE, PJK_WIND, NULL, 1.0f, 0, 0.0, 1.0, 0, 0},
    {PJT_BREEZE_WIND_CHARGE, PJK_WIND, NULL, 1.0f, 0, 0.0, 1.0, 0, 0},
    {PJT_SNOWBALL, PJK_ITEM, "minecraft:snowball", 1.0f, 0, 0.03, 0.99, 0, 0},
    {PJT_EGG, PJK_ITEM, "minecraft:egg", 1.0f, 0, 0.03, 0.99, 0, 0},
    {PJT_ENDER_PEARL, PJK_ITEM, "minecraft:ender_pearl", 1.0f, 0, 0.03, 0.99, 0, 0},
    {PJT_EXPERIENCE_BOTTLE, PJK_ITEM, "minecraft:experience_bottle", 1.0f, 0, 0.07, 0.99, 0, 0},
    {PJT_SPLASH_POTION, PJK_ITEM, "minecraft:splash_potion", 1.0f, 0, 0.05, 0.99, 0, 0},
    {PJT_LINGERING_POTION, PJK_ITEM, "minecraft:lingering_potion", 1.0f, 0, 0.05, 0.99, 0, 0},
    {PJT_FIREBALL, PJK_ITEM, "minecraft:fire_charge", 3.0f, 1, 0.0, 1.0, 0, 0},
    {PJT_SMALL_FIREBALL, PJK_ITEM, "minecraft:fire_charge", 0.75f, 1, 0.0, 1.0, 0, 0},
    {PJT_EYE_OF_ENDER, PJK_ITEM, "minecraft:ender_eye", 1.0f, 1, 0.0, 1.0, 0, 0},
    {PJT_FIREWORK_ROCKET, PJK_ITEM, "minecraft:firework_rocket", 1.0f, 0, 0.0, 1.0, 0, 1},
};

static const PjDesc *pj_describe(int type_id)
{
    size_t i;

    for (i = 0; i < sizeof(PJ_TYPES) / sizeof(PJ_TYPES[0]); i++) if (PJ_TYPES[i].type == type_id) return &PJ_TYPES[i];
    return NULL;
}

/* what the tracker of a projectile keeps between client ticks */
typedef struct {
    int init;
    long tick;                   /* the client tick of the last update */
    int stuck;                   /* the simulation ran into a block: it waits for the world's word */
    double pos[3], prev[3], vel[3];
    double off[3], offPrev[3];   /* the visual offset that hides the correction by a server packet (decays) */
    double apos[3], avel[3];     /* the last position and delta the world reported */
    float yRot, xRot, yRotO, xRotO;
} PjTrack;

/* Projectile.lerpRotation */
static float pj_lerp_rotation(float rotO, float rot)
{
    while (rot - rotO < -180.0f) rotO -= 360.0f;
    while (rot - rotO >= 180.0f) rotO += 360.0f;
    return rotO + 0.2f * (rot - rotO);
}

typedef int (*PjSolidFn)(void *ctx, int x, int y, int z);

/* the movement of one tick from `from` by `vel`: stops at the surface of the first solid block on the way (bisection
 * on the segment); returns 1 when it hit one */
static int pj_move(double pos[3], const double vel[3], PjSolidFn solid, void *ctx)
{
    double to[3];
    int k;

    for (k = 0; k < 3; k++) to[k] = pos[k] + vel[k];
    if (solid == NULL || !solid(ctx, (int)floor(to[0]), (int)floor(to[1]), (int)floor(to[2]))) {
        for (k = 0; k < 3; k++) pos[k] = to[k];
        return 0;
    }
    if (solid(ctx, (int)floor(pos[0]), (int)floor(pos[1]), (int)floor(pos[2]))) return 1;
    {
        double lo = 0.0, hi = 1.0;
        int it;

        for (it = 0; it < 10; it++) {
            double mid = (lo + hi) * 0.5;

            if (solid(ctx, (int)floor(pos[0] + vel[0] * mid), (int)floor(pos[1] + vel[1] * mid), (int)floor(pos[2] + vel[2] * mid))) hi = mid;
            else lo = mid;
        }
        for (k = 0; k < 3; k++) pos[k] += vel[k] * hi;   /* just inside the block, like an arrow stuck in it */
    }
    return 1;
}

/* One client tick of a projectile. The world's position and delta (apos, avel: Entity.position, deltaMovement as the
 * packets and their interpolation left them) correct the simulation whenever they changed since the last tick; in
 * between the projectile is moved like the vanilla client tick does: position += delta, delta *= inertia,
 * delta.y -= gravity (an arrow in the ground stays, a block stops the movement), the rotation of an arrow or trident
 * following the delta. A correction of the position leaves a visual offset that fades, so the packet does not
 * jerk the projectile. */
static void pj_tick(PjTrack *t, const PjDesc *d, const double apos[3], const double avel[3], float ayRot, float axRot,
    const PjMeta *m, PjSolidFn solid, void *ctx)
{
    int k, posChanged = 0, velChanged = 0;

    for (k = 0; k < 3; k++) {
        if (apos[k] != t->apos[k]) posChanged = 1;
        if (avel[k] != t->avel[k]) velChanged = 1;
    }
    if (!t->init) {
        for (k = 0; k < 3; k++) { t->pos[k] = t->prev[k] = apos[k]; t->vel[k] = avel[k]; t->off[k] = t->offPrev[k] = 0.0; }
        t->yRot = t->yRotO = ayRot; t->xRot = t->xRotO = axRot;
        t->init = 1;
    } else {
        double sim[3];
        double ox = 0.0;

        for (k = 0; k < 3; k++) { t->prev[k] = t->pos[k]; t->offPrev[k] = t->off[k]; sim[k] = t->pos[k]; }
        t->yRotO = t->yRot; t->xRotO = t->xRot;
        if (velChanged) for (k = 0; k < 3; k++) t->vel[k] = avel[k];
        if (!t->stuck && !m->inGround) {
            if (pj_move(sim, t->vel, solid, ctx)) { t->stuck = 1; }
            else if (d->firework) {
                t->vel[0] *= 1.15; t->vel[2] *= 1.15;
                t->vel[1] += 0.04;
            } else {
                for (k = 0; k < 3; k++) t->vel[k] *= d->inertia;
                if (!m->noGravity) t->vel[1] -= d->gravity;
            }
        }
        if (posChanged) {
            double err2 = 0.0;

            for (k = 0; k < 3; k++) err2 += (sim[k] - apos[k]) * (sim[k] - apos[k]);
            for (k = 0; k < 3; k++) {
                t->off[k] = err2 < 4.0 ? t->off[k] + sim[k] - apos[k] : 0.0;
                t->pos[k] = apos[k];
            }
            t->stuck = 0;
        } else {
            for (k = 0; k < 3; k++) t->pos[k] = sim[k];
        }
        for (k = 0; k < 3; k++) t->off[k] *= 0.5;
        (void)ox;
        if (m->inGround) {
            t->yRot = ayRot; t->xRot = axRot;
            t->yRotO = t->yRot; t->xRotO = t->xRot;
        } else if (d->rotates) {
            double h = sqrt(t->vel[0] * t->vel[0] + t->vel[2] * t->vel[2]);

            if (h > 1e-7 || fabs(t->vel[1]) > 1e-7) {
                t->xRot = pj_lerp_rotation(t->xRotO, (float)(atan2(t->vel[1], h) * 180.0 / 3.14159265358979323846));
                t->yRot = pj_lerp_rotation(t->yRotO, (float)(atan2(t->vel[0], t->vel[2]) * 180.0 / 3.14159265358979323846));
            }
        }
    }
    for (k = 0; k < 3; k++) { t->apos[k] = apos[k]; t->avel[k] = avel[k]; }
}

/* the interpolated position and rotation (Entity.getPosition / getYRot / getXRot with a partial tick) */
static void pj_interp(const PjTrack *t, float partial, double pos[3], float *yRot, float *xRot)
{
    int k;

    for (k = 0; k < 3; k++) {
        pos[k] = t->prev[k] + (t->pos[k] - t->prev[k]) * (double)partial +
            t->offPrev[k] + (t->off[k] - t->offPrev[k]) * (double)partial;
    }
    *yRot = t->yRotO + (t->yRot - t->yRotO) * partial;
    *xRot = t->xRotO + (t->xRot - t->xRotO) * partial;
}

/* The transform of a model projectile: ArrowRenderer.submit (YP yRot - 90, ZP xRot), ThrownTridentRenderer.submit
 * (YP yRot - 90, ZP xRot + 90); the wind charge model is drawn at the entity position unrotated. */
static void pj_model_frame(EmMat *m, int kind, const double pos[3], float yRot, float xRot)
{
    em_ident(m);
    em_translate(m, pos[0], pos[1], pos[2]);
    if (kind == PJK_ARROW) { em_rot_y(m, (double)(yRot - 90.0f)); em_rot_z(m, (double)xRot); }
    else if (kind == PJK_TRIDENT) { em_rot_y(m, (double)(yRot - 90.0f)); em_rot_z(m, (double)(xRot + 90.0f)); }
}

/* the arrow model, the trident and the wind charge, at pos (camera relative like the rest of the entities) */
static void pj_emit_model(HVertexBuf *buf, EmSpriteCache *sc, HMesher *mesher, const PjDesc *d, const PjMeta *meta,
    const double pos[3], float yRot, float xRot, float age, int sky, int blk)
{
    const char *layer, *tex;
    const EmLayer *L;
    const EmSprite *sp;
    EmMat frame;
    EmPose po;
    EmPaint pt;

    switch (d->kind) {
    case PJK_ARROW:
        layer = "arrow#main";
        tex = d->type == PJT_SPECTRAL_ARROW ? "entity/projectiles/arrow_spectral" : meta->color != -1 ? "entity/projectiles/arrow_tipped" : "entity/projectiles/arrow";
        break;
    case PJK_TRIDENT: layer = "trident#main"; tex = "entity/trident/trident"; break;
    case PJK_WIND: layer = "wind_charge#main"; tex = "entity/projectiles/wind_charge"; break;
    default: return;
    }
    L = em_layer(layer);
    sp = em_sprite(sc, mesher, tex);
    if (L == NULL || sp == NULL) return;
    pj_model_frame(&frame, d->kind, pos, yRot, xRot);
    em_pose_reset(L, &po);
    if (d->kind == PJK_WIND) {
        /* WindChargeModel.setupAnim */
        int w = em_p(L, "wind"), c = em_p(L, "wind_charge");

        if (c >= 0) po.v[c][EM_RY] = -age * 16.0f * EM_RAD;
        if (w >= 0) po.v[w][EM_RY] = age * 16.0f * EM_RAD;
    }
    pt.su0 = sp->u0; pt.sv0 = sp->v0; pt.su1 = sp->u1; pt.sv1 = sp->v1;
    pt.r = pt.g = pt.b = 1.0f;
    pt.sky = sky; pt.blk = blk;
    pt.emissive = 0;
    em_emit_layer(buf, L, &po, &frame, &pt);
}

/* ThrownItemRenderer.submit / FireworkEntityRenderer.submit: the item model (GROUND display) scaled and turned to
 * face the camera (poseStack.rotate(camera.orientation): model x to the camera's right, y to its up, z to the
 * viewer) at pos. Flat sprites are lit flat; fullBright is block light 15. */
static void pj_emit_billboard(HVertexBuf *buf, const HItemMesh *mesh, const double pos[3], const float right[3],
    const float up[3], const float back[3], float scale, int fullBright, int sky, int blk)
{
    int pi, qi, k, c;

    if (fullBright) blk = 15;
    for (pi = 0; pi < mesh->np; pi++) {
        const HItemPart *part = &mesh->part[pi];
        const HDisp *d = &part->disp[HD_GROUND];

        for (qi = 0; qi < part->nq; qi++) {
            const Quad *q = &part->q[qi];
            float loc[4][3], e1[3], e2[3], n[3], len, shade;
            uint32_t tint = q->tint >= 0 && q->tint < 4 ? part->tint[q->tint] : 0xFFFFFFU;
            HVertex vt[4];

            for (k = 0; k < 4; k++) {
                hud_display_point(d, q->p[k], loc[k]);
                for (c = 0; c < 3; c++) loc[k][c] *= scale;
            }
            for (c = 0; c < 3; c++) { e1[c] = loc[1][c] - loc[0][c]; e2[c] = loc[2][c] - loc[1][c]; }
            n[0] = e1[1] * e2[2] - e1[2] * e2[1];
            n[1] = e1[2] * e2[0] - e1[0] * e2[2];
            n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (len < 1e-8f) continue;
            for (c = 0; c < 3; c++) n[c] /= len;
            shade = n[2] > 0.99f ? 1.0f : hud_diffuse(n, HUD_LIGHT_ITEMS_3D[0], HUD_LIGHT_ITEMS_3D[1]);
            for (k = 0; k < 4; k++) {
                double w[3];

                for (c = 0; c < 3; c++) w[c] = (double)(loc[k][0] * right[c] + loc[k][1] * up[c] + loc[k][2] * back[c]);
                hv_set(buf, &vt[k], pos[0] + w[0], pos[1] + w[1], pos[2] + w[2], q->uv[k][0], q->uv[k][1],
                    (float)((tint >> 16) & 255U) * shade, (float)((tint >> 8) & 255U) * shade, (float)(tint & 255U) * shade,
                    255, (float)sky * 17.0f, (float)blk * 17.0f);
            }
            vbuf_push(buf, vt);
        }
    }
}

typedef struct { const McWorld *world; HMesher *mesher; } PjWorld;

/* EmFluidFn: 1 when the cell holds water (a waterlogged block counts), 0 when not, -1 when the mesher is busy */
static int pj_water(void *ctx, int x, int y, int z)
{
    const PjWorld *w = (const PjWorld *)ctx;
    int st = mc_world_get_block(w->world, x, y, z), r;
    BakedState *bs;

    if (st <= 0) return 0;
    if (pthread_mutex_trylock(&w->mesher->lock) != 0) return -1;
    bs = state_get(w->mesher, st);
    r = bs != NULL && bs->fluid == 1;
    pthread_mutex_unlock(&w->mesher->lock);
    return r;
}

/* a full opaque cube (the shadow code's test): what stops a projectile */
static int pj_solid(void *ctx, int x, int y, int z)
{
    const PjWorld *w = (const PjWorld *)ctx;
    int st = mc_world_get_block(w->world, x, y, z);

    return st > 0 && hm_state_occlusion(w->mesher, st) == 63;
}

/* the item id of a registry key, cached (the item table does not change) */
static int pj_item_id(const char *key)
{
    static const char *keys[32];
    static int ids[32];
    static int n;
    int i;

    for (i = 0; i < n; i++) if (strcmp(keys[i], key) == 0) return ids[i];
    for (i = 1; i < 1658; i++) {
        const char *k = mc_item_key(i);

        if (k != NULL && strcmp(k, key) == 0) {
            if (n < 32) { keys[n] = key; ids[n++] = i; }
            return i;
        }
    }
    return 0;
}

/* the GROUND mesh of an item: once baked it is read without the mesher lock (the cache entries never move),
 * so a frame with the lock busy does not drop the projectile */
static const HItemMesh *pj_mesh(HMesher *m, int item, int locked)
{
    if (item > 0 && item < HUD_ITEM_CACHE && hud_cache[HC_GROUND] != NULL && hud_cache[HC_GROUND][item].state == 1) {
        return &hud_cache[HC_GROUND][item].mesh;
    }
    return locked ? hud_item_cached(m, item, HC_GROUND) : NULL;
}

/* ===== PROJECTILES END ===== */

/* END PURE C */

#ifndef RENDER_NO_METAL

/* ------------------------------------------------------------------------
 * Objective-C: Metal renderer, window, input, connection
 * ---------------------------------------------------------------------- */

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#include <stdatomic.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <mach/mach.h>
#include <sys/sysctl.h>

/* ---- shaders (compiled at run time) ---- */

#define MSL(...) #__VA_ARGS__

/* One vertex function and one fragment function; the three terrain passes are
 * function-constant specialisations of the fragment function. The fragment
 * shader is a texture sample, an alpha test and fog; the light is computed
 * per vertex. */
static const char *const kShaderSource =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    MSL(
    struct Frame {
        float4x4 vp;
        float4 fogColor;
        float4 skyTop;
        float4 camRight;
        float4 camUp;
        float4 camFwd;
        float4 params;
        float4 view;
        float4 fog2;
    };
    struct VIn {
        float3 pos [[attribute(0)]];
        float2 uv [[attribute(1)]];
        float2 light [[attribute(2)]];
        float4 color [[attribute(3)]];
    };
    struct VOut {
        float4 position [[position]];
        float2 uv;
        float4 color;
        float3 rel;
    };
    constant int kPass [[function_constant(0)]];

    /* the lightmap (lightmap.fsh, computed by the sky region on the CPU): x block level, y sky level */
    vertex VOut vs_main(VIn in [[stage_in]], constant Frame &f [[buffer(1)]],
                        constant float4 &origin [[buffer(2)]],
                        texture2d<float> lightmap [[texture(1)]]) {
        constexpr sampler ls(coord::normalized, filter::nearest, address::clamp_to_edge);
        float3 p = in.pos / 512.0 + origin.xyz;
        VOut o;
        o.position = f.vp * float4(p, 1.0);
        float3 lm = lightmap.sample(ls, float2((in.light.y * 15.0 + 0.5) / 16.0,
                                               (in.light.x * 15.0 + 0.5) / 16.0)).rgb;
        o.color = float4(in.color.rgb * lm, in.color.a);
        o.uv = in.uv;
        o.rel = p;
        return o;
    }

    float linFog(float d, float s, float e) {
        return d <= s ? 0.0 : (d >= e ? 1.0 : (d - s) / (e - s));
    }

    /* texture_sampling.glsl sampleNearest of the vanilla terrain shader: the sampler is bilinear with
     * trilinear mips, and the UV is moved towards the centre of the texel by the size of a texel on
     * screen, so a texel bigger than a pixel is sharp with a one pixel blend at its edge and a texel
     * smaller than a pixel is filtered over the pixel. Plain point sampling shimmers on thin plants
     * as the camera moves. The atlas tiles touch (no padding), so the sample point is also kept half
     * a texel of the coarsest level in use away from the edge of the 16x16 tile it is in: the
     * bilinear taps never read the neighbouring sprite. */
    float4 sampleNearestAA(texture2d<float> atlas, sampler smp, float2 uv) {
        const float size = 2048.0;
        float2 du = dfdx(uv), dv = dfdy(uv);
        float2 screen = max(sqrt(du * du + dv * dv), float2(1e-9));
        float2 t = uv * size;
        float2 center = round(t) - 0.5;
        float2 off = clamp((t - center - 0.5) * (1.0 / size) / screen + 0.5, 0.0, 1.0);
        float2 p = center + off;
        float rho = max(length(du * size), length(dv * size));
        float margin = 0.5 * exp2(ceil(clamp(log2(max(rho, 1e-6)), 0.0, 4.0)));
        float2 lo = floor(t / 16.0) * 16.0 + margin;
        p = clamp(p, lo, lo + (16.0 - 2.0 * margin));
        return atlas.sample(smp, p / size, gradient2d(du, dv));
    }

    fragment float4 fs_main(VOut in [[stage_in]], constant Frame &f [[buffer(1)]],
                            texture2d<float> atlas [[texture(0)]],
                            sampler smp [[sampler(0)]]) {
        float4 c = sampleNearestAA(atlas, smp, in.uv);
        if (kPass == 1 && c.a < 0.5) discard_fragment();
        /* fog.glsl total_fog_value: the spherical environmental fog and the cylindrical render distance fog */
        float fv = max(linFog(length(in.rel), f.params.x, f.params.y),
                       linFog(max(length(in.rel.xz), fabs(in.rel.y)), f.fog2.x, f.fog2.y));
        float3 rgb = mix(c.rgb * in.color.rgb, f.fogColor.rgb, fv);
        float a = (kPass == 2) ? c.a * in.color.a : 1.0;
        return float4(rgb, a);
    }

    struct SOut {
        float4 position [[position]];
        float2 ndc;
    };
    vertex SOut vs_sky(uint vid [[vertex_id]]) {
        float2 p = float2(float((vid << 1) & 2), float(vid & 2));
        SOut o;
        o.ndc = p * 2.0 - 1.0;
        o.position = float4(o.ndc, 0.0, 1.0);
        return o;
    }
    fragment float4 fs_sky(SOut in [[stage_in]], constant Frame &f [[buffer(1)]]) {
        float3 d = normalize(f.camFwd.xyz + in.ndc.x * f.view.x * f.camRight.xyz +
                             in.ndc.y * f.view.y * f.camUp.xyz);
        float t = smoothstep(0.0, 0.45, d.y);
        return float4(mix(f.fogColor.rgb, f.skyTop.rgb, t), 1.0);
    }

    struct HIn {
        float3 pos [[attribute(0)]];
        float2 uv [[attribute(1)]];
        float4 color [[attribute(2)]];
    };
    struct HOut {
        float4 position [[position]];
        float2 uv;
        float4 color;
    };
    vertex HOut vs_hud(HIn in [[stage_in]], constant float4x4 &m [[buffer(1)]]) {
        HOut o;
        o.position = m * float4(in.pos, 1.0);
        o.uv = in.uv;
        o.color = in.color;
        return o;
    }
    fragment float4 fs_hud(HOut in [[stage_in]], texture2d<float> atlas [[texture(0)]],
                           sampler smp [[sampler(0)]]) {
        float4 c = atlas.sample(smp, in.uv) * in.color;
        if (c.a < 0.004) discard_fragment();
        return c;
    }
    fragment float4 fs_crumble(VOut in [[stage_in]], texture2d<float> atlas [[texture(0)]],
                               sampler smp [[sampler(0)]]) {
        float4 c = sampleNearestAA(atlas, smp, in.uv);
        if (c.a < 0.1) discard_fragment();
        return float4(c.rgb, 1.0);
    }

    vertex float4 vs_overlay(uint vid [[vertex_id]], constant float2 *p [[buffer(0)]]) {
        return float4(p[vid], 0.0, 1.0);
    }
    fragment float4 fs_overlay() {
        return float4(1.0, 1.0, 1.0, 0.8);
    }

    /* the sky geometry (SkyRenderer): vertices already carry their colour; the model matrix and the
     * colour modulator are per draw */
    struct SkIn {
        float3 pos [[attribute(0)]];
        float2 uv [[attribute(1)]];
        float4 color [[attribute(2)]];
    };
    struct SkOut {
        float4 position [[position]];
        float2 uv;
        float4 color;
    };
    vertex SkOut vs_skyg(SkIn in [[stage_in]], constant float4x4 &m [[buffer(1)]],
                         constant float4 &mod [[buffer(2)]]) {
        SkOut o;
        o.position = m * float4(in.pos, 1.0);
        o.uv = in.uv;
        o.color = in.color * mod;
        return o;
    }
    fragment float4 fs_skyc(SkOut in [[stage_in]]) {
        return in.color;
    }
    fragment float4 fs_skyt(SkOut in [[stage_in]], texture2d<float> tex [[texture(0)]],
                            sampler smp [[sampler(0)]]) {
        float4 c = tex.sample(smp, in.uv) * in.color;
        if (c.a == 0.0) discard_fragment();
        return c;
    }

    /* clouds.vsh / clouds.fsh: the mesh is in cells, the offset and the colour are per frame */
    struct CIn {
        float3 pos [[attribute(0)]];
        float4 color [[attribute(1)]];
    };
    struct CU {
        float4x4 vp;
        float4 color;
        float4 offset;
        float4 fog;
    };
    struct COut {
        float4 position [[position]];
        float4 color;
        float dist;
    };
    vertex COut vs_cloud(CIn in [[stage_in]], constant CU &u [[buffer(1)]]) {
        float3 p = in.pos * float3(12.0, 4.0, 12.0) + u.offset.xyz;
        COut o;
        o.position = u.vp * float4(p, 1.0);
        o.color = float4(in.color.rgb * u.color.rgb, u.color.a);
        o.dist = length(p);
        return o;
    }
    fragment float4 fs_cloud(COut in [[stage_in]], constant CU &u [[buffer(1)]]) {
        float4 c = in.color;
        c.a *= 1.0 - linFog(in.dist, 0.0, u.fog.x);
        return c;
    }

    );

typedef struct {
    float vp[16];
    float fogColor[4];
    float skyTop[4];
    float camRight[4];
    float camUp[4];
    float camFwd[4];
    float params[4];   /* environmental fog start, end (the lightmap replaces the old light factor and gamma) */
    float view[4];     /* tan(fov x / 2), tan(fov y / 2) */
    float fog2[4];     /* render distance fog start, end */
} FrameUniforms;

#define FRAMES_IN_FLIGHT 3
#define MAX_QUADS_PER_DRAW 65536U
#define DYN_BUFFER_SIZE (2048U * 1024U)
#define HUD_BUFFER_SIZE (3U * 1024U * 1024U)

/* ---- small math ---- */

static void mat_mul(const float *a, const float *b, float *out)
{
    float r[16];
    int c, row, k;

    for (c = 0; c < 4; c++) {
        for (row = 0; row < 4; row++) {
            float s = 0.0f;

            for (k = 0; k < 4; k++) s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    }
    memcpy(out, r, sizeof(r));
}

static double now_seconds(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return x < y ? -1 : (x > y ? 1 : 0);
}

/* Fixed capacity sample set for the --stats line. */
typedef struct {
    double v[16384];
    int n;
} Samples;

static void samples_add(Samples *s, double x)
{
    if (s->n < 16384) s->v[s->n++] = x;
}

static void samples_report(Samples *s, double *avg, double *p95)
{
    int i;
    double sum = 0.0;

    *avg = 0.0;
    *p95 = 0.0;
    if (s->n == 0) return;
    for (i = 0; i < s->n; i++) sum += s->v[i];
    *avg = sum / (double)s->n;
    qsort(s->v, (size_t)s->n, sizeof(double), cmp_double);
    *p95 = s->v[(int)((double)(s->n - 1) * 0.95)];
}

/* ---- sections and mesh jobs ---- */

@interface SectionGPU : NSObject {
@public
    int sx, sy, sz;
    id<MTLBuffer> buffer;
    NSUInteger offset[HM_LAYERS];
    uint32_t quads[HM_LAYERS];
    BOOL dirty;
    BOOL queued;
    BOOL inDraw;
    BOOL removed;
    uint32_t lightHash;  /* of the light the mesh was built from (hm_section_light_hash) */
    int lightChecks;     /* comparisons with the light engine left (see watchLight) */
    double nextCheck;
}
@end
@implementation SectionGPU
@end

@interface MeshResult : NSObject {
@public
    long long key;
    int sx, sy, sz;
    id<MTLBuffer> buffer;
    NSUInteger offset[HM_LAYERS];
    uint32_t quads[HM_LAYERS];
    unsigned atlasVersion;
    uint32_t lightHash;
}
@end
@implementation MeshResult
@end

typedef struct {
    int sx, sy, sz;
    float d2;
} Candidate;

static long long section_key(int sx, int sy, int sz)
{
    return ((long long)(sx & 0xFFFFF) << 40) | ((long long)(sz & 0xFFFFF) << 20) |
        (long long)(sy & 0xFFFFF);
}

static int cmp_candidate(const void *a, const void *b)
{
    float x = ((const Candidate *)a)->d2, y = ((const Candidate *)b)->d2;

    return x < y ? -1 : (x > y ? 1 : 0);
}

/* ---- packet helpers ---- */

typedef struct {
    const unsigned char *p;
    size_t n;
    int bad;
} PReader;

static int32_t pr_varint(PReader *r)
{
    uint32_t v = 0;
    int shift = 0;

    for (;;) {
        unsigned char b;

        if (r->n == 0U || shift > 28) { r->bad = 1; return 0; }
        b = *r->p++;
        r->n--;
        v |= (uint32_t)(b & 0x7FU) << shift;
        if ((b & 0x80U) == 0U) break;
        shift += 7;
    }
    return (int32_t)v;
}

static int64_t pr_long(PReader *r)
{
    uint64_t v = 0;
    int i;

    if (r->n < 8U) { r->bad = 1; return 0; }
    for (i = 0; i < 8; i++) v = (v << 8) | r->p[i];
    r->p += 8;
    r->n -= 8U;
    return (int64_t)v;
}

static int32_t pr_int(PReader *r)
{
    uint32_t v = 0;
    int i;

    if (r->n < 4U) { r->bad = 1; return 0; }
    for (i = 0; i < 4; i++) v = (v << 8) | r->p[i];
    r->p += 4;
    r->n -= 4U;
    return (int32_t)v;
}

#define PKT_ADD_ENTITY 1
#define PKT_BLOCK_UPDATE 8
#define PKT_DISCONNECT 32
#define PKT_FORGET_CHUNK 38
#define PKT_LEVEL_CHUNK 46
#define PKT_LIGHT_UPDATE 49
#define PKT_LOGIN 50
#define PKT_PLAYER_POSITION 73
#define PKT_SET_HEALTH 106
#define PKT_TAKE_ITEM_ENTITY 127
#define PKT_REMOVE_ENTITIES 78
#define PKT_SET_ENTITY_DATA 101
#define ENTITY_TYPE_ITEM 72
#define PKT_SECTION_BLOCKS_UPDATE 86
#define HC_PKT_ACTION_BAR 89         /* protocol 777 play, clientbound */
#define HC_PKT_SYSTEM_CHAT 124
#define HC_PKT_PLAYERLIST_HEADER 125

#define MIN_SECTION (-4)
#define MAX_SECTION 20
#define LIGHT_CHECKS 8          /* comparisons with the light engine after a change */
#define LIGHT_CHECK_GAP 0.3     /* seconds between two of them */

/* ---- command line ---- */

typedef struct {
    const char *host;
    int port;
    const char *name;
    const char *assets;
    const char *screenshot;
    const char *audit;   /* --audit REPORT.txt: write the block audit of the loaded world */
    int frames;
    int stats;
    int f3;              /* start with the F3 debug screen on */
    int distance;
    int width, height;
    int has_yaw, has_pitch;
    float yaw, pitch;
    const char *hold;    /* dev: keys held for the whole run, e.g. "w", "wc" (c = ctrl) */
    int perspective;     /* 0 first person, 1 third person back, 2 third person front (F5 cycles) */
    int no_hud;          /* --no-hud */
    int vsync;           /* --vsync: keep the display's frame cap */
    int fullscreen;      /* --fullscreen: start in native full screen */
    const char *record;  /* --record PREFIX: write PREFIXnnn.png for every frame after the scene settles */
    float record_step;   /* --record-step DEG: yaw added after every recorded frame */
    int record_count;    /* --record-count N */
    float record_dx, record_dz; /* --record-walk DX,DZ: camera moved by this many blocks after every recorded frame */
    int inventory;       /* --inventory: open the player inventory screen */
    int hotbar;          /* --hotbar N: select hotbar slot N (1-9) */
    int has_mouse;       /* --mouse X,Y: cursor position in pixels */
    float mouse_x, mouse_y;
    int has_tick;        /* --tick N / --partial F: deterministic hand animation frame */
    long tick;
    float partial;
    float fov;           /* --fov DEG */
    float wait;          /* --wait S: seconds before the screenshot is taken */
    const char *skin;    /* --skin NAME[:slim]: the arm skin (default steve) */
    int left_handed;     /* --left-handed: the main arm is the left one */
    const char *use_pose; /* --use eat|drink|bow|block|brush|trident|crossbow: pin the use animation (with --tick) */
    const char *fake_menu; /* dev: --fake-menu chest|furnace|crafting|dispenser|hopper: injects an open_screen */
    const char *open_screen; /* dev: --open chat|pause|tab: starts with that screen (tab: Tab held) */
    const char *chat_text;   /* dev: --chat-text TEXT: the text typed in the chat input of --open chat */
    int chat_enter;          /* dev: --chat-enter: press Enter in the chat screen once in the world */
    const char *send[8];     /* dev: --send TEXT (repeatable): sent as chat or command once in the world */
    int nsend;
} Options;
static double recordOffset[2];   /* --record-walk: accumulated camera offset (x, z) */

static int assets_ok(const char *dir)
{
    char probe[1100];
    FILE *f;

    if (dir == NULL || dir[0] == '\0') return 0;
    snprintf(probe, sizeof(probe), "%s/reports/blocks.json", dir);
    f = fopen(probe, "rb");
    if (f == NULL) return 0;
    fclose(f);
    snprintf(probe, sizeof(probe), "%s/minecraft/blockstates/stone.json", dir);
    f = fopen(probe, "rb");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

static const char *assets_find(const char *arg)
{
    static char path[1024];
    const char *env = getenv("MC_ASSETS");
    const char *candidates[3];
    int i;

    candidates[0] = arg;
    candidates[1] = "./assets";
    candidates[2] = env;
    for (i = 0; i < 3; i++) {
        if (assets_ok(candidates[i])) {
            snprintf(path, sizeof(path), "%s", candidates[i]);
            return path;
        }
    }
    return NULL;
}

/* ---- engine ---- */

@class HighEngine;

@interface HighView : MTKView
@property(nonatomic, weak) HighEngine *engine;
@end

@interface HighEngine : NSObject <MTKViewDelegate, NSWindowDelegate, NSApplicationDelegate> {
@public
    Options opt;
    PmCtx pm;                /* the player model region: F5 camera and the player models */
    const char *assetsDir;
    HBlocks *blocks;
    HMesher *mesher;

    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLRenderPipelineState> psSolid, psCutout, psTranslucent, psSky, psOverlay;
    id<MTLRenderPipelineState> psHud, psHudInvert, psCrumble, psAdd;
    id<MTLSamplerState> samplerUI;
    id<MTLBuffer> hudRing[FRAMES_IN_FLIGHT];
    HudBatch hudMain, hudCross;
    HudResult hudRes;
    BOOL screenRequested, guiOpen, recapture;
    float mouseX, mouseY;
    float scrollAcc;
    double lastClickTime;
    int lastClickSlot;
    int dragButton, dragN, dragType, dragSlots[96];   /* AbstractContainerScreen quick craft (drag a carried stack over slots) */
    BOOL dragOn, dragDouble, dragSkip, pressActive;
    int lastClickButton;
    BOOL ctrlLeft;           /* the left button is held as a Ctrl click (macOS reports it as a right click) */
    float crumbleUV[10][4];
    float shadowUV[4];     /* textures/misc/shadow.png in the atlas */
    BOOL shadowReady;
    BOOL crumbleReady, hotbarApplied, fakeDone;
    id<MTLDepthStencilState> dsWrite, dsNoWrite, dsNone;
    id<MTLSamplerState> sampler;
    id<MTLBuffer> indexBuffer;
    id<MTLBuffer> uniformRing;
    id<MTLBuffer> dynRing[FRAMES_IN_FLIGHT];
    id<MTLTexture> atlasTexture;
    dispatch_semaphore_t inflightSemaphore;
    int frameSlot;
    unsigned atlasUploaded;
    unsigned animAtlasSeen;   /* atlasUploaded when the animated sprites were last written */
    int animPendingTicks;     /* client ticks the animated sprites have not run yet */
    MTLPixelFormat colorFormat;

    McSession *session;
    int joined, gotPosition, disconnected;
    char disconnectReason[256];
    McPlayerState prevState, curState;
    int deadTicks;           /* ticks spent with health <= 0 (respawn is requested after 30) */
    float lastHealth;        /* from the set_health packet */
    double accumulator;
    double lastTime;
    float yaw, pitch;
    BOOL keys[256];
    BOOL mouseLeft, mouseRight, captured;
    long ticks;
    int tickWarned;
    HHands hands;
    int handsSince, lastMainItem;
    float xBob, yBob, xBobO, yBobO;
    BOOL joinedView;

    NSMutableDictionary<NSNumber *, SectionGPU *> *sections;
    NSMutableArray<SectionGPU *> *drawList;
    Candidate *cands;
    int ncands, candCursor, candCap;
    BOOL needScan;
    int scanCountdown;
    int lastChunkX, lastChunkZ;
    dispatch_queue_t workQueue;
    NSLock *resultLock;
    NSMutableArray<MeshResult *> *results;
    NSMutableArray<MeshResult *> *held;
    atomic_int inflight;
    HMesh workMesh;

    int32_t entityIds[4096];
    int32_t entityItem[4096];      /* the item id of a dropped item (0 until its entity data arrives) */
    int32_t entityStack[4096];     /* the stack size of a dropped item (ItemStack.getCount; 0 = gone) */
    float entityBob[4096];         /* ItemEntity.bobOffs */
    long entityBorn[4096];         /* the client tick the entity was added: tickCount = ticks - born */
    PjMeta entityPj[4096];         /* the projectile fields of the entity data (parallel to entityIds) */
    PjTrack pjTrack[4096];         /* the client tick state of a projectile */
    int32_t localEntityId;         /* the entity id of the local player (Login) */
    /* ItemPickupParticle: a picked-up item flies to its collector for 3 ticks. The render state is
     * frozen when the packet arrives (EntityRenderDispatcher.extractEntity at partial 1) */
    struct {
        double x, y, z;
        float age, bob;
        int32_t item, who, count;
        int sky, blk, nshadow;           /* nshadow -1: the shadow is built on the first frame */
        HShadowPiece shadow[8];
        long start;
    } pickups[32];
    int pickupCount;
    int entityCount;
    struct { double prev[3], cur[3]; long tick; } entTrack[4096];   /* parallel to entityIds */

    Samples cpuSamples, gpuSamples, meshSamples, snapSamples, meshAll, snapAll;
    double lastFrameTime;
    int lightCursor;
    NSLock *statsLock;
    double statsStart;
    size_t statVertices;
    int statSections, statDrawn, statDraws;
    long statFrames;

    /* the F3 debug screen */
    BOOL showDebug;
    char cpuBrand[128];
    double physicalMB, residentMB, residentTime;
    double fpsWindowStart, emaCpu, emaGpu;
    int fpsFrames, fpsShown;
    int statEntitiesDrawn;

    /* the sky region: clocks, environment of the last and this tick, lightmap, meshes */
    SkWorld skw;
    SkEnv skPrev, skCur, skNow;
    SkFlicker skFlick;
    int skInit, skWaterTime, skLavaNow;
    float skRainFog, skFogRgb[3];
    SkFog skFog;
    uint8_t skLightBytes[1024];
    id<MTLTexture> skLightTex[FRAMES_IN_FLIGHT];
    id<MTLBuffer> skRing[FRAMES_IN_FLIGHT];
    id<MTLTexture> skSunTex, skEndTex, skMoonTex[8];
    id<MTLBuffer> skSunBuf, skMoonBuf, skSunriseBuf, skStarBuf, skEndBuf, skCloudBuf;
    int skSunriseVerts, skStarVerts;
    SkCloudTex skCloudTex;
    size_t skCloudQuads;
    int skCloudCx, skCloudCz, skCloudRel;
    id<MTLRenderPipelineState> psSkyC, psSkyCAdd, psSkyT, psSkyTAdd, psCloud, psCloudDepth;
    id<MTLDepthStencilState> dsGreaterEqual;
    id<MTLSamplerState> samplerRepeat;

    /* the chat region: log, input, pause menu, player list (HUD CHAT) */
    HcChat hcChat;
    HcChatUi hcUi;
    HcView hcView;
    HcTabList hcTab;
    int hcScreen;            /* HC_SCREEN_NONE, _CHAT or _PAUSE */
    double hcFocusTime;
    float hcScrollAcc;
    HcText hcOverlay, hcHeader, hcFooter;
    long hcOverlayTick;
    HcText hcSysQ[64];       /* styled system_chat texts waiting for their MEDIUM chat line */
    int hcSysN, hcSendDone;

    MTKView *view;
    NSWindow *window;
}
- (instancetype)initWithOptions:(Options)options;
- (BOOL)setup;
- (BOOL)connectToServer;
- (void)shutdown;
- (void)releaseMouse;
- (void)captureMouse;
- (void)pumpGame;
- (void)renderToPass:(MTLRenderPassDescriptor *)pass width:(NSUInteger)w height:(NSUInteger)h
             drawable:(id<MTLDrawable>)drawable commandBuffer:(id<MTLCommandBuffer>)cb;
- (int)runScreenshot;
- (int)runAudit;
- (BOOL)skSetup:(id<MTLLibrary>)lib;
- (void)skTick;
- (void)skFrame;
- (void)skLightRgb:(int)sky block:(int)blk out:(float *)rgb;
@end

static void engine_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size);

@implementation HighEngine

- (instancetype)initWithOptions:(Options)options
{
    self = [super init];
    if (self != nil) {
        opt = options;
        pm_init(&pm);
        pm.perspective = options.perspective;
        sections = [NSMutableDictionary dictionary];
        drawList = [NSMutableArray array];
        results = [NSMutableArray array];
        held = [NSMutableArray array];
        resultLock = [[NSLock alloc] init];
        statsLock = [[NSLock alloc] init];
        atomic_init(&inflight, 0);
        showDebug = options.f3 != 0;
        yaw = options.has_yaw ? options.yaw : 0.0f;
        pitch = options.has_pitch ? options.pitch : 0.0f;
        lastChunkX = lastChunkZ = 1 << 30;
        screenRequested = options.inventory != 0;
        mouseX = options.has_mouse ? options.mouse_x : -1000.0f;
        mouseY = options.has_mouse ? options.mouse_y : -1000.0f;
        lastClickSlot = -2;
        needScan = YES;
        if (options.open_screen != NULL && strcmp(options.open_screen, "chat") == 0) {
            hcScreen = HC_SCREEN_CHAT;
            hc_ui_open(&hcUi, &hcChat, options.chat_text != NULL ? options.chat_text : "");
        } else if (options.open_screen != NULL && strcmp(options.open_screen, "pause") == 0) {
            hcScreen = HC_SCREEN_PAUSE;
        } else if (options.open_screen != NULL && strcmp(options.open_screen, "tab") == 0) {
            keys[48] = YES;
        }
        for (const char *h = options.hold; h != NULL && *h != '\0'; h++) {
            switch (*h) {
            case 'w': keys[13] = YES; break;
            case 's': keys[1] = YES; break;
            case 'a': keys[0] = YES; break;
            case 'd': keys[2] = YES; break;
            case 'j': keys[49] = YES; break;
            case 'k': keys[56] = YES; break;
            case 't': keys[48] = YES; break;   /* the player list */
            case 'c': keys[59] = YES; break;
            case 'l': mouseLeft = YES; captured = YES; break;   /* attack held */
            case 'r': mouseRight = YES; captured = YES; break;  /* use held */
            default: break;
            }
        }
    }
    return self;
}

/* ---- setup ---- */

- (id<MTLRenderPipelineState>)pipelineWithLibrary:(id<MTLLibrary>)lib vertex:(NSString *)vs
    fragment:(NSString *)fs pass:(int)pass blend:(int)blend vertexDesc:(MTLVertexDescriptor *)vd
    depth:(BOOL)hasDepth
{
    NSError *error = nil;
    MTLRenderPipelineDescriptor *d = [[MTLRenderPipelineDescriptor alloc] init];
    MTLFunctionConstantValues *cv = [[MTLFunctionConstantValues alloc] init];
    int p = pass;
    id<MTLRenderPipelineState> state;

    [cv setConstantValue:&p type:MTLDataTypeInt atIndex:0];
    d.vertexFunction = [lib newFunctionWithName:vs];
    if (pass >= 0) {
        d.fragmentFunction = [lib newFunctionWithName:fs constantValues:cv error:&error];
    } else {
        d.fragmentFunction = [lib newFunctionWithName:fs];
    }
    if (d.vertexFunction == nil || d.fragmentFunction == nil) {
        fprintf(stderr, "render: shader function %s/%s: %s\n", vs.UTF8String, fs.UTF8String,
            error != nil ? error.localizedDescription.UTF8String : "missing");
        return nil;
    }
    d.vertexDescriptor = vd;
    d.colorAttachments[0].pixelFormat = colorFormat;
    d.depthAttachmentPixelFormat = hasDepth ? MTLPixelFormatDepth32Float : MTLPixelFormatInvalid;
    if (blend) {
        MTLRenderPipelineColorAttachmentDescriptor *c = d.colorAttachments[0];

        c.blendingEnabled = YES;
        c.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
        c.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        c.sourceAlphaBlendFactor = MTLBlendFactorOne;
        c.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        if (blend == 2) {            /* the crosshair: invert the colours under it */
            c.sourceRGBBlendFactor = MTLBlendFactorOneMinusDestinationColor;
            c.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceColor;
            c.sourceAlphaBlendFactor = MTLBlendFactorOne;
            c.destinationAlphaBlendFactor = MTLBlendFactorZero;
        } else if (blend == 4) {     /* the sun, the moon and the stars: SRC_ALPHA, ONE */
            c.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            c.destinationRGBBlendFactor = MTLBlendFactorOne;
            c.sourceAlphaBlendFactor = MTLBlendFactorOne;
            c.destinationAlphaBlendFactor = MTLBlendFactorZero;
        } else if (blend == 5) {     /* the cloud depth pre-pass: no colour */
            c.writeMask = MTLColorWriteMaskNone;
        } else if (blend == 3) {     /* destroy stages: dst * src + src * dst */
            c.sourceRGBBlendFactor = MTLBlendFactorDestinationColor;
            c.destinationRGBBlendFactor = MTLBlendFactorSourceColor;
            c.sourceAlphaBlendFactor = MTLBlendFactorOne;
            c.destinationAlphaBlendFactor = MTLBlendFactorZero;
        }
    }
    state = [device newRenderPipelineStateWithDescriptor:d error:&error];
    if (state == nil) {
        fprintf(stderr, "render: pipeline %s/%s: %s\n", vs.UTF8String, fs.UTF8String,
            error.localizedDescription.UTF8String);
    }
    return state;
}

- (BOOL)setup
{
    char path[1200];
    NSError *error = nil;
    id<MTLLibrary> lib;
    MTLVertexDescriptor *vd;
    MTLDepthStencilDescriptor *dd;
    MTLSamplerDescriptor *sd;
    MTLTextureDescriptor *td;
    uint32_t *idx;
    uint32_t q;

    assetsDir = assets_find(opt.assets);
    if (assetsDir == NULL) {
        fprintf(stderr,
            "render: assets not found. Give --assets DIR (or set MC_ASSETS) where DIR holds\n"
            "  minecraft/{blockstates,models,textures} (extracted from the 26.3 client) and\n"
            "  reports/blocks.json (run `make high-data` once: it uses the 26.3 server jar).\n");
        return NO;
    }
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assetsDir);
    blocks = hb_load(path);
    if (blocks == NULL) {
        fprintf(stderr, "render: cannot read %s\n", path);
        return NO;
    }
    mesher = hm_create(assetsDir, blocks);
    if (mesher == NULL) {
        fprintf(stderr, "render: cannot create the mesher\n");
        return NO;
    }
    device = MTLCreateSystemDefaultDevice();
    if (device == nil) {
        fprintf(stderr, "render: no Metal device\n");
        return NO;
    }
    queue = [device newCommandQueue];
    colorFormat = MTLPixelFormatBGRA8Unorm;

    /* all pipeline states and the library are created here, once */
    lib = [device newLibraryWithSource:[NSString stringWithUTF8String:kShaderSource]
                               options:nil error:&error];
    if (lib == nil) {
        fprintf(stderr, "render: shader compile failed: %s\n",
            error.localizedDescription.UTF8String);
        return NO;
    }
    vd = [[MTLVertexDescriptor alloc] init];
    vd.attributes[0].format = MTLVertexFormatShort3;
    vd.attributes[0].offset = 0;
    vd.attributes[0].bufferIndex = 0;
    vd.attributes[1].format = MTLVertexFormatUShort2Normalized;
    vd.attributes[1].offset = 6;
    vd.attributes[1].bufferIndex = 0;
    vd.attributes[2].format = MTLVertexFormatUChar2Normalized;
    vd.attributes[2].offset = 10;
    vd.attributes[2].bufferIndex = 0;
    vd.attributes[3].format = MTLVertexFormatUChar4Normalized;
    vd.attributes[3].offset = 12;
    vd.attributes[3].bufferIndex = 0;
    vd.layouts[0].stride = sizeof(HVertex);
    vd.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    psSolid = [self pipelineWithLibrary:lib vertex:@"vs_main" fragment:@"fs_main" pass:0 blend:NO
                             vertexDesc:vd depth:YES];
    psCutout = [self pipelineWithLibrary:lib vertex:@"vs_main" fragment:@"fs_main" pass:1 blend:NO
                              vertexDesc:vd depth:YES];
    psTranslucent = [self pipelineWithLibrary:lib vertex:@"vs_main" fragment:@"fs_main" pass:2
                                        blend:YES vertexDesc:vd depth:YES];
    psSky = [self pipelineWithLibrary:lib vertex:@"vs_sky" fragment:@"fs_sky" pass:-1 blend:NO
                           vertexDesc:nil depth:YES];
    psOverlay = [self pipelineWithLibrary:lib vertex:@"vs_overlay" fragment:@"fs_overlay" pass:-1
                                    blend:YES vertexDesc:nil depth:YES];
    {
        MTLVertexDescriptor *hd = [[MTLVertexDescriptor alloc] init];

        hd.attributes[0].format = MTLVertexFormatFloat3;
        hd.attributes[0].offset = 0;
        hd.attributes[0].bufferIndex = 0;
        hd.attributes[1].format = MTLVertexFormatFloat2;
        hd.attributes[1].offset = 12;
        hd.attributes[1].bufferIndex = 0;
        hd.attributes[2].format = MTLVertexFormatUChar4Normalized;
        hd.attributes[2].offset = 20;
        hd.attributes[2].bufferIndex = 0;
        hd.layouts[0].stride = sizeof(HudVert);
        hd.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
        psHud = [self pipelineWithLibrary:lib vertex:@"vs_hud" fragment:@"fs_hud" pass:-1 blend:1
                               vertexDesc:hd depth:YES];
        psHudInvert = [self pipelineWithLibrary:lib vertex:@"vs_hud" fragment:@"fs_hud" pass:-1
                                          blend:2 vertexDesc:hd depth:YES];
        psCrumble = [self pipelineWithLibrary:lib vertex:@"vs_main" fragment:@"fs_crumble" pass:-1
                                        blend:3 vertexDesc:vd depth:YES];
        /* the energy swirl and the beams of the bosses: additive over the scene */
        psAdd = [self pipelineWithLibrary:lib vertex:@"vs_main" fragment:@"fs_main" pass:2 blend:4 vertexDesc:vd depth:YES];
    }
    if (psSolid == nil || psCutout == nil || psTranslucent == nil || psSky == nil ||
            psOverlay == nil || psHud == nil || psHudInvert == nil || psCrumble == nil || psAdd == nil) {
        return NO;
    }
    if (![self skSetup:lib]) return NO;
    dd = [[MTLDepthStencilDescriptor alloc] init];
    /* reversed Z: the projection maps the near plane to 1 and the far plane to 0 and the depth buffer
     * is cleared to 0, so a float depth keeps its precision far from the camera (a fire plane 0.01/16
     * in front of a wall z-fought at 20 blocks with the standard mapping) */
    dd.depthCompareFunction = MTLCompareFunctionGreater;
    dd.depthWriteEnabled = YES;
    dsWrite = [device newDepthStencilStateWithDescriptor:dd];
    dd.depthWriteEnabled = NO;
    dsNoWrite = [device newDepthStencilStateWithDescriptor:dd];
    dd.depthCompareFunction = MTLCompareFunctionAlways;
    dsNone = [device newDepthStencilStateWithDescriptor:dd];

    sd = [[MTLSamplerDescriptor alloc] init];
    sd.minFilter = MTLSamplerMinMagFilterLinear;   /* the vanilla terrain sampler: LINEAR, with sampleNearestAA */
    sd.magFilter = MTLSamplerMinMagFilterLinear;
    sd.mipFilter = MTLSamplerMipFilterLinear;
    sd.lodMaxClamp = 4.0f;
    sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
    sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
    sampler = [device newSamplerStateWithDescriptor:sd];
    sd.mipFilter = MTLSamplerMipFilterNotMipmapped;
    sd.lodMaxClamp = 0.0f;
    /* the hands, the HUD and the text sample plain texels: no bilinear blur or colour fringes */
    sd.minFilter = MTLSamplerMinMagFilterNearest;
    sd.magFilter = MTLSamplerMinMagFilterNearest;
    samplerUI = [device newSamplerStateWithDescriptor:sd];

    /* one shared quad index buffer serves every draw */
    indexBuffer = [device newBufferWithLength:(NSUInteger)MAX_QUADS_PER_DRAW * 6U * 4U
                                      options:MTLResourceStorageModeShared];
    idx = (uint32_t *)indexBuffer.contents;
    for (q = 0; q < MAX_QUADS_PER_DRAW; q++) {
        idx[q * 6U + 0U] = q * 4U + 0U; idx[q * 6U + 1U] = q * 4U + 1U;
        idx[q * 6U + 2U] = q * 4U + 2U; idx[q * 6U + 3U] = q * 4U + 0U;
        idx[q * 6U + 4U] = q * 4U + 2U; idx[q * 6U + 5U] = q * 4U + 3U;
    }
    uniformRing = [device newBufferWithLength:256U * FRAMES_IN_FLIGHT
                                      options:MTLResourceStorageModeShared];
    {
        int i;

        for (i = 0; i < FRAMES_IN_FLIGHT; i++) {
            dynRing[i] = [device newBufferWithLength:DYN_BUFFER_SIZE
                                             options:MTLResourceStorageModeShared];
            hudRing[i] = [device newBufferWithLength:HUD_BUFFER_SIZE
                                             options:MTLResourceStorageModeShared];
        }
    }
    /* static data: the atlas lives in private storage, uploaded through a blit */
    td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                            width:2048 height:2048
                                                        mipmapped:NO];
    td.mipmapLevelCount = 5;
    td.storageMode = MTLStorageModePrivate;
    td.usage = MTLTextureUsageShaderRead;
    atlasTexture = [device newTextureWithDescriptor:td];
    /* what the F3 screen reports about the machine */
    {
        size_t len = sizeof(cpuBrand);
        uint64_t mem = 0;
        size_t memLen = sizeof(mem);

        if (sysctlbyname("machdep.cpu.brand_string", cpuBrand, &len, NULL, 0) != 0) cpuBrand[0] = '\0';
        cpuBrand[sizeof(cpuBrand) - 1U] = '\0';
        if (sysctlbyname("hw.memsize", &mem, &memLen, NULL, 0) == 0) {
            physicalMB = (double)mem / 1048576.0;
        }
    }
    inflightSemaphore = dispatch_semaphore_create(FRAMES_IN_FLIGHT);
    workQueue = dispatch_queue_create("high.mesh", DISPATCH_QUEUE_SERIAL);
    statsStart = now_seconds();
    return YES;
}

/* ---- connection ---- */

- (BOOL)connectToServer
{
    char error[512] = {0};
    McCallbacks callbacks;
    McClientInformation info;

    session = mc_session_create(error, sizeof(error));
    if (session == NULL) {
        fprintf(stderr, "render: cannot create the session: %s\n", error);
        return NO;
    }
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = engine_on_packet;
    mc_session_set_callbacks(session, &callbacks, (__bridge void *)self);
    if (mc_session_connect(session, opt.host, (uint16_t)opt.port, opt.name, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "render: cannot connect to %s:%d as %s: %s\n", opt.host, opt.port,
            opt.name, error);
        return NO;
    }
    memset(&info, 0, sizeof(info));
    info.locale = "en_us";
    info.view_distance = (int8_t)opt.distance;
    info.chat_colors = true;
    info.skin_parts = 0x7FU;
    info.show_cape = true;
    info.main_hand = 1;
    info.server_listing = true;
    if (mc_client_send_client_information(mc_session_client(session), &info, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "render: client information: %s\n", error);
        return NO;
    }
    lastTime = now_seconds();
    return YES;
}

- (void)markSection:(int)sx y:(int)sy z:(int)sz
{
    SectionGPU *s = sections[@(section_key(sx, sy, sz))];

    if (s != nil) { s->dirty = YES; s->lightChecks = LIGHT_CHECKS; s->nextCheck = 0.0; }
    needScan = YES;
}

/* The light engine of the client runs after the packet that feeds it and says
 * nothing when it is done: every mesh built from a column and its neighbours
 * is compared with the light a few times (watchLight), and meshed again when
 * the light differs, instead of guessing when the engine has caught up. */
- (void)watchColumn:(int)cx z:(int)cz
{
    int dx, dz, sy;

    for (dx = -1; dx <= 1; dx++) {
        for (dz = -1; dz <= 1; dz++) {
            for (sy = MIN_SECTION; sy < MAX_SECTION; sy++) {
                SectionGPU *s = sections[@(section_key(cx + dx, sy, cz + dz))];

                if (s != nil) { s->lightChecks = LIGHT_CHECKS; s->nextCheck = 0.0; }
            }
        }
    }
}

/* Compares the light of meshed sections that are being watched with the light
 * they were built from; a section whose light changed is marked dirty. Bounded
 * work per frame. */
- (void)watchLight
{
    McWorld *world = mc_session_world(session);
    NSUInteger n = drawList.count, seen;
    double now = now_seconds(), stop = now + 0.0015;

    if (world == NULL || n == 0U) return;
    for (seen = 0; seen < n; seen++) {
        SectionGPU *s;

        if (lightCursor < 0 || (NSUInteger)lightCursor >= n) lightCursor = 0;
        s = drawList[(NSUInteger)lightCursor++];
        if (s->lightChecks <= 0 || s->queued || s->dirty || s->removed || now < s->nextCheck) continue;
        s->lightChecks--;
        s->nextCheck = now + LIGHT_CHECK_GAP;
        if (hm_section_light_hash(world, s->sx, s->sy, s->sz) != s->lightHash) {
            s->dirty = YES;
            s->lightChecks = LIGHT_CHECKS;
            needScan = YES;
        }
        now = now_seconds();
        if (now >= stop) break;
    }
}

- (void)markAround:(int)sx y:(int)sy z:(int)sz
{
    int d;

    [self markSection:sx y:sy z:sz];
    for (d = 0; d < 6; d++) [self markSection:sx + DV[d][0] y:sy + DV[d][1] z:sz + DV[d][2]];
}

- (void)packet:(int32_t)id state:(McState)state payload:(const unsigned char *)payload
    size:(size_t)size
{
    PReader r = {payload, size, 0};
    int sy;

    if (state == MC_STATE_CONFIGURATION && id == 7) em_on_registry(&em_ctx, payload, size);   /* registry_data */
    if (state != MC_STATE_PLAY) return;
    [self hcPacket:id payload:payload size:size];
    pm_on_packet(&pm, id, payload, size);
    em_on_packet(&em_ctx, id, payload, size);
    sk_on_packet(&skw, id, payload, size);
    switch (id) {
    case PKT_LOGIN: {
        joined = 1; lastHealth = 20.0f; deadTicks = 0; pickupCount = 0;
        localEntityId = pr_int(&r);
        break;
    }
    case PKT_TAKE_ITEM_ENTITY: {
        /* ClientPacketListener.handleTakeItemEntity: the render state of the item is extracted
         * (partial 1) and flies to the collector as an ItemPickupParticle; then the stack of
         * the item entity shrinks by the amount and the entity goes only when it is empty */
        int32_t item = pr_varint(&r), who = pr_varint(&r), amount = pr_varint(&r);
        McEntityState es, cs;
        McWorld *world = mc_session_world(session);
        int k;

        if (r.bad) break;
        for (k = 0; k < entityCount && entityIds[k] != item; k++) {}
        if (k == entityCount) break;
        if (entityItem[k] > 0 && entityStack[k] > 0 && pickupCount < 32 &&
                (who == localEntityId || mc_world_entity_state(world, who, &cs))) {
            if (mc_world_entity_state(world, item, &es)) {
                pickups[pickupCount].x = es.x; pickups[pickupCount].y = es.y; pickups[pickupCount].z = es.z;
            } else {
                pickups[pickupCount].x = entTrack[k].cur[0]; pickups[pickupCount].y = entTrack[k].cur[1];
                pickups[pickupCount].z = entTrack[k].cur[2];
            }
            pickups[pickupCount].item = entityItem[k];
            pickups[pickupCount].who = who;
            pickups[pickupCount].count = entityStack[k];
            pickups[pickupCount].bob = entityBob[k];
            pickups[pickupCount].age = (float)(ticks - entityBorn[k]) + 1.0f;
            pickups[pickupCount].start = ticks;
            pickups[pickupCount].nshadow = -1;
            hud_entity_light(world, pickups[pickupCount].x, pickups[pickupCount].y + ITEM_EYE_HEIGHT,
                pickups[pickupCount].z, &pickups[pickupCount].sky, &pickups[pickupCount].blk);
            pickupCount++;
        }
        /* the stack shrinks; an emptied item entity is removed at once (the server sends its
         * removal as well) */
        if (entityStack[k] > 0) entityStack[k] -= amount > 0 ? amount : 0;
        if (entityStack[k] < 0) entityStack[k] = 0;
        break;
    }
    case PKT_PLAYER_POSITION: gotPosition = 1; break;
    case PKT_SET_HEALTH: {
        int32_t bits = pr_int(&r);
        float h;

        if (!r.bad) { memcpy(&h, &bits, sizeof(h)); lastHealth = h; }
        break;
    }
    case PKT_DISCONNECT:
        disconnected = 1;
        snprintf(disconnectReason, sizeof(disconnectReason), "the server closed the connection");
        break;
    case PKT_LEVEL_CHUNK: {
        int32_t cx = pr_int(&r), cz = pr_int(&r);
        int dx, dz;

        if (r.bad) break;
        for (dx = -1; dx <= 1; dx++) {
            for (dz = -1; dz <= 1; dz++) {
                for (sy = MIN_SECTION; sy < MAX_SECTION; sy++) {
                    [self markSection:cx + dx y:sy z:cz + dz];
                }
            }
        }
        break;
    }
    case PKT_BLOCK_UPDATE: {
        int64_t pos = pr_long(&r);

        if (r.bad) break;
        [self markAround:(int)(pos >> 38 >> 4) y:(int)((pos << 52 >> 52) >> 4)
                       z:(int)((pos << 26 >> 38) >> 4)];
        [self watchColumn:(int)(pos >> 38 >> 4) z:(int)((pos << 26 >> 38) >> 4)];
        break;
    }
    case PKT_SECTION_BLOCKS_UPDATE: {
        int64_t pos = pr_long(&r);

        if (r.bad) break;
        [self markAround:(int)(pos >> 42) y:(int)(pos << 44 >> 44) z:(int)(pos << 22 >> 42)];
        [self watchColumn:(int)(pos >> 42) z:(int)(pos << 22 >> 42)];
        break;
    }
    case PKT_LIGHT_UPDATE: {
        int32_t cx = pr_varint(&r), cz = pr_varint(&r);

        /* light changes spread to the neighbours: compare all of them with the engine */
        if (!r.bad) [self watchColumn:cx z:cz];
        break;
    }
    case PKT_ADD_ENTITY: {
        int32_t eid = pr_varint(&r);

        if (!r.bad && entityCount < 4096) {
            memset(&entTrack[entityCount], 0, sizeof(entTrack[0]));
            entTrack[entityCount].tick = -1;
            entityItem[entityCount] = 0;
            entityStack[entityCount] = 1;
            entityBob[entityCount] = hud_item_bob_offset(eid);
            entityBorn[entityCount] = ticks;
            memset(&entityPj[entityCount], 0, sizeof(entityPj[0]));
            entityPj[entityCount].color = -1;
            memset(&pjTrack[entityCount], 0, sizeof(pjTrack[0]));
            entityIds[entityCount++] = eid;
        }
        break;
    }
    case PKT_SET_ENTITY_DATA: {
        /* ItemEntity.DATA_ITEM (index 8, the item stack serializer 7): the entries before it are
         * walked by serializer; the first one this walk cannot skip ends it */
        int32_t eid = pr_varint(&r);
        int k;

        for (k = 0; k < entityCount && entityIds[k] != eid; k++) {}
        if (k == entityCount || r.bad) break;
        while (!r.bad && r.n > 0U) {
            unsigned idx = *r.p++;
            int32_t ser;

            r.n--;
            if (idx == 0xFFU) break;
            ser = pr_varint(&r);
            if (r.bad) break;
            if (ser == 7) {
                McReader rd;
                McItemStack st;
                McError e;

                mc_item_stack_init(&st);
                mc_error_clear(&e);
                mc_reader_init(&rd, r.p, r.n);
                if (!mc_item_stack_read(&st, &rd, &e)) { mc_item_stack_clear(&st); break; }
                r.p += r.n - mc_reader_remaining(&rd);
                r.n = mc_reader_remaining(&rd);
                if (idx == 8U) {
                    entityItem[k] = mc_item_stack_is_empty(&st) ? 0 : st.item_id;
                    entityStack[k] = mc_item_stack_is_empty(&st) ? 0 : st.count;
                }
                mc_item_stack_clear(&st);
            } else if (ser == 0 || ser == 8) {
                if (r.n < 1U) break;
                /* the projectile fields: NO_GRAVITY 5, IN_GROUND 10 (arrows), FOIL 12 (trident), SHOT_AT_ANGLE 10 (firework) */
                if (ser == 8 && idx == 5U) entityPj[k].noGravity = r.p[0] != 0U;
                else if (ser == 8 && idx == 10U) { entityPj[k].inGround = r.p[0] != 0U; entityPj[k].angled = r.p[0] != 0U; }
                else if (ser == 8 && idx == 12U) entityPj[k].foil = r.p[0] != 0U;
                r.p++; r.n--;
            } else if (ser == 1 || ser == 12 || ser == 20) {
                int32_t iv = pr_varint(&r);

                if (ser == 1 && idx == 11U) entityPj[k].color = iv;
            } else if (ser == 3) {
                (void)pr_int(&r);
            } else if (ser == 2) {
                (void)pr_long(&r);
            } else if (ser == 6) {
                if (r.n < 1U || r.p[0] != 0U) break;   /* an optional name: absent */
                r.p++; r.n--;
            } else {
                break;
            }
        }
        break;
    }
    case PKT_REMOVE_ENTITIES: {
        int32_t n = pr_varint(&r), i;

        for (i = 0; i < n && !r.bad; i++) {
            int32_t eid = pr_varint(&r);
            int k;

            for (k = 0; k < entityCount; k++) {
                if (entityIds[k] == eid) {
                    entityIds[k] = entityIds[--entityCount];
                    entTrack[k] = entTrack[entityCount];
                    entityItem[k] = entityItem[entityCount];
                    entityStack[k] = entityStack[entityCount];
                    entityBob[k] = entityBob[entityCount];
                    entityBorn[k] = entityBorn[entityCount];
                    entityPj[k] = entityPj[entityCount];
                    pjTrack[k] = pjTrack[entityCount];
                    break;
                }
            }
        }
        break;
    }
    default: break;
    }
}

/* ---- game ---- */

/* ---- sky (the Metal side of the SKY region) ---- */

- (id<MTLTexture>)skTexture:(NSString *)rel
{
    char path[1300];
    size_t n = 0;
    char *data;
    HImage img;
    id<MTLTexture> tex = nil;

    snprintf(path, sizeof(path), "%s/minecraft/textures/%s", assetsDir, rel.UTF8String);
    data = read_file(path, &n);
    memset(&img, 0, sizeof(img));
    if (data != NULL && hpng_decode((const uint8_t *)data, n, &img) == 0) {
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
            width:(NSUInteger)img.width height:(NSUInteger)img.height mipmapped:NO];

        tex = [device newTextureWithDescriptor:td];
        [tex replaceRegion:MTLRegionMake2D(0, 0, (NSUInteger)img.width, (NSUInteger)img.height) mipmapLevel:0
            withBytes:img.rgba bytesPerRow:(NSUInteger)img.width * 4U];
        himage_free(&img);
    } else {
        fprintf(stderr, "render: sky texture %s missing\n", path);
    }
    free(data);
    return tex;
}

- (BOOL)skSetup:(id<MTLLibrary>)lib
{
    MTLVertexDescriptor *sv = [[MTLVertexDescriptor alloc] init], *cv = [[MTLVertexDescriptor alloc] init];
    MTLDepthStencilDescriptor *dd = [[MTLDepthStencilDescriptor alloc] init];
    MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
    MTLTextureDescriptor *ld = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:16 height:16 mipmapped:NO];
    static const char *const moonNames[8] = {"full_moon", "waning_gibbous", "third_quarter", "waning_crescent",
        "new_moon", "waxing_crescent", "first_quarter", "waxing_gibbous"};
    SkVert *tmp;
    int i;

    sv.attributes[0].format = MTLVertexFormatFloat3; sv.attributes[0].offset = 0; sv.attributes[0].bufferIndex = 0;
    sv.attributes[1].format = MTLVertexFormatFloat2; sv.attributes[1].offset = 12; sv.attributes[1].bufferIndex = 0;
    sv.attributes[2].format = MTLVertexFormatFloat4; sv.attributes[2].offset = 20; sv.attributes[2].bufferIndex = 0;
    sv.layouts[0].stride = sizeof(SkVert);
    sv.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    cv.attributes[0].format = MTLVertexFormatFloat3; cv.attributes[0].offset = 0; cv.attributes[0].bufferIndex = 0;
    cv.attributes[1].format = MTLVertexFormatUChar4Normalized; cv.attributes[1].offset = 12; cv.attributes[1].bufferIndex = 0;
    cv.layouts[0].stride = sizeof(SkCloudVert);
    cv.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    psSkyC = [self pipelineWithLibrary:lib vertex:@"vs_skyg" fragment:@"fs_skyc" pass:-1 blend:1 vertexDesc:sv depth:YES];
    psSkyCAdd = [self pipelineWithLibrary:lib vertex:@"vs_skyg" fragment:@"fs_skyc" pass:-1 blend:4 vertexDesc:sv depth:YES];
    psSkyT = [self pipelineWithLibrary:lib vertex:@"vs_skyg" fragment:@"fs_skyt" pass:-1 blend:1 vertexDesc:sv depth:YES];
    psSkyTAdd = [self pipelineWithLibrary:lib vertex:@"vs_skyg" fragment:@"fs_skyt" pass:-1 blend:4 vertexDesc:sv depth:YES];
    psCloud = [self pipelineWithLibrary:lib vertex:@"vs_cloud" fragment:@"fs_cloud" pass:-1 blend:1 vertexDesc:cv depth:YES];
    psCloudDepth = [self pipelineWithLibrary:lib vertex:@"vs_cloud" fragment:@"fs_cloud" pass:-1 blend:5 vertexDesc:cv depth:YES];
    if (psSkyC == nil || psSkyCAdd == nil || psSkyT == nil || psSkyTAdd == nil || psCloud == nil || psCloudDepth == nil) {
        return NO;
    }
    dd.depthCompareFunction = MTLCompareFunctionGreaterEqual;
    dd.depthWriteEnabled = NO;
    dsGreaterEqual = [device newDepthStencilStateWithDescriptor:dd];
    sd.minFilter = MTLSamplerMinMagFilterNearest;
    sd.magFilter = MTLSamplerMinMagFilterNearest;
    sd.sAddressMode = MTLSamplerAddressModeRepeat;
    sd.tAddressMode = MTLSamplerAddressModeRepeat;
    samplerRepeat = [device newSamplerStateWithDescriptor:sd];
    ld.usage = MTLTextureUsageShaderRead;
    for (i = 0; i < FRAMES_IN_FLIGHT; i++) {
        skLightTex[i] = [device newTextureWithDescriptor:ld];
        skRing[i] = [device newBufferWithLength:64U * sizeof(SkVert) options:MTLResourceStorageModeShared];
    }
    skSunTex = [self skTexture:@"environment/celestial/sun.png"];
    skEndTex = [self skTexture:@"environment/end_sky.png"];
    for (i = 0; i < 8; i++) {
        skMoonTex[i] = [self skTexture:[NSString stringWithFormat:@"environment/celestial/moon/%s.png", moonNames[i]]];
    }
    /* the static meshes: the sun and moon quad, the sunrise fan, the stars */
    tmp = malloc(sizeof(SkVert) * (SK_STAR_VERTS + 64));
    if (tmp == NULL) return NO;
    sk_build_quad(tmp, 0);
    skSunBuf = [device newBufferWithBytes:tmp length:6U * sizeof(SkVert) options:MTLResourceStorageModeShared];
    sk_build_quad(tmp, 1);
    skMoonBuf = [device newBufferWithBytes:tmp length:6U * sizeof(SkVert) options:MTLResourceStorageModeShared];
    i = sk_build_sunrise(tmp);
    skSunriseBuf = [device newBufferWithBytes:tmp length:(NSUInteger)i * sizeof(SkVert) options:MTLResourceStorageModeShared];
    skSunriseVerts = i;
    skStarVerts = sk_build_stars(tmp);
    skStarBuf = [device newBufferWithBytes:tmp length:(NSUInteger)skStarVerts * sizeof(SkVert) options:MTLResourceStorageModeShared];
    {
        /* the end sky: six faces of a cube, uv 0..16 (SkyRenderer.buildEndSky) */
        static const int rotAxis[6] = {-1, 0, 0, 0, 2, 2};
        static const float rotDeg[6] = {0, 90, -90, 180, 90, -90};
        static const float cx[4] = {-100, -100, 100, 100}, cz[4] = {-100, 100, 100, -100};
        static const float cu[4] = {0, 0, 16, 16}, cvv[4] = {0, 16, 16, 0};
        static const int tri[6] = {0, 1, 2, 0, 2, 3};
        float col[4];
        int face, k, n = 0;

        sk_argb32(-14145496, col);
        col[3] = 1.0f;
        for (face = 0; face < 6; face++) {
            HMat m;

            hm_ident(&m);
            if (rotAxis[face] >= 0) hm_rot(&m, rotAxis[face], rotDeg[face]);
            for (k = 0; k < 6; k++) {
                float pin[3], pout[3];
                int q = tri[k];

                pin[0] = cx[q]; pin[1] = -100.0f; pin[2] = cz[q];
                hm_apply(&m, pin, pout);
                memset(&tmp[n], 0, sizeof(SkVert));
                memcpy(tmp[n].p, pout, sizeof(pout));
                tmp[n].uv[0] = cu[q]; tmp[n].uv[1] = cvv[q];
                memcpy(tmp[n].c, col, sizeof(col));
                n++;
            }
        }
        skEndBuf = [device newBufferWithBytes:tmp length:(NSUInteger)n * sizeof(SkVert) options:MTLResourceStorageModeShared];
    }
    free(tmp);
    {
        char path[1300];
        size_t n = 0;
        char *data;
        HImage img;

        snprintf(path, sizeof(path), "%s/minecraft/textures/environment/clouds.png", assetsDir);
        data = read_file(path, &n);
        memset(&img, 0, sizeof(img));
        if (data != NULL && hpng_decode((const uint8_t *)data, n, &img) == 0) {
            int px;

            skCloudTex.width = img.width; skCloudTex.height = img.height;
            skCloudTex.solid = malloc((size_t)img.width * (size_t)img.height);
            if (skCloudTex.solid != NULL) {
                for (px = 0; px < img.width * img.height; px++) skCloudTex.solid[px] = img.rgba[px * 4 + 3] >= 10U;
            }
            himage_free(&img);
        }
        free(data);
    }
    sk_world_init(&skw);
    skw.clock[0].total = 6000;                      /* noon until the server sends the time */
    skInit = 0;
    skCloudRel = -1;
    return YES;
}

/* ClientLevel.tickTime and the per tick state of the sky: the environment of this tick (the probe
 * lerps from the last tick), the block light flicker, the water vision and the rain fog */
- (void)skTick
{
    int clk = skw.dim == 2 ? 1 : 0;
    unsigned flags = (unsigned)curState.flags;
    int eyeWater = (flags & MC_PLAYER_FLAG_UNDER_WATER) != 0U;

    if (joined) sk_world_tick(&skw);
    skPrev = skCur;
    sk_env_compute(skw.dim, skw.clock[clk].total, sk_rain_level(&skw), sk_thunder_level(&skw), sk_can_have_weather(&skw), &skCur);
    if (!skInit) { skPrev = skCur; skInit = 1; }
    sk_flicker_tick(&skFlick);
    if (eyeWater) {
        skWaterTime += 1;
        if (skWaterTime > 600) skWaterTime = 600;
    } else if (skWaterTime > 0) {
        skWaterTime -= 10;
        if (skWaterTime < 0) skWaterTime = 0;
    }
    {
        /* AtmosphericFogEnvironment.updateRainFogState (plains: it rains) */
        McWorld *world = mc_session_world(session);
        int32_t sky = 15, blk = 0;
        float lvl, target;

        if (world != NULL && gotPosition) {
            (void)mc_world_light(world, (int32_t)floor(curState.x), (int32_t)floor(curState.y + 1.62),
                (int32_t)floor(curState.z), &sky, &blk);
        }
        lvl = sk_clampf(((float)sky - 8.0f) / 7.0f, 0.0f, 1.0f);
        target = sk_rain_level(&skw) * lvl;
        skRainFog += (target - skRainFog) * 1.0f * 0.2f;
    }
}

/* once per frame, before the HUD is built: the interpolated environment and the lightmap */
- (void)skFrame
{
    double partial = accumulator / 0.05;
    SkLightIn li;
    uint8_t *px = skLightBytes;

    if (partial > 1.0) partial = 1.0;
    if (partial < 0.0) partial = 0.0;
    if (opt.has_tick) partial = (double)opt.partial;
    if (!skInit) { sk_env_compute(skw.dim, skw.clock[0].total, 0.0f, 0.0f, 0, &skCur); skPrev = skCur; skInit = 1; }
    sk_env_lerp((float)partial, &skPrev, &skCur, &skNow);
    sk_light_in(&skNow, skFlick.flicker, &li);
    sk_lightmap_build(&li, px);
    [skLightTex[frameSlot] replaceRegion:MTLRegionMake2D(0, 0, 16, 16) mipmapLevel:0 withBytes:px bytesPerRow:64];
}

/* the lightmap colour of a (sky, block) level pair: what the vertex shader multiplies in */
- (void)skLightRgb:(int)sky block:(int)blk out:(float *)rgb
{
    const uint8_t *p;

    if (sky < 0) sky = 0;
    if (sky > 15) sky = 15;
    if (blk < 0) blk = 0;
    if (blk > 15) blk = 15;
    p = skLightBytes + ((size_t)sky * 16U + (size_t)blk) * 4U;
    rgb[0] = (float)p[0] / 255.0f; rgb[1] = (float)p[1] / 255.0f; rgb[2] = (float)p[2] / 255.0f;
}

/* apply_fog of the sky shader: the colour mixed to the fog colour by the sky end distances */
static void sk_fog_vertex(SkVert *v, const float rgb[3], float skyEnd, const float fogRgb[3], float dy)
{
    float x = v->p[0], y = v->p[1] + dy, z = v->p[2];
    float sph = sqrtf(x * x + y * y + z * z), cyl = fmaxf(sqrtf(x * x + z * z), fabsf(y));
    float fv = fmaxf(sk_linear_fog(sph, 0.0f, skyEnd), sk_linear_fog(cyl, skyEnd, skyEnd));
    int i;

    for (i = 0; i < 3; i++) v->c[i] = rgb[i] + (fogRgb[i] - rgb[i]) * fv;
    v->c[3] = 1.0f;
}

- (void)skDrawSky:(id<MTLRenderCommandEncoder>)enc vp:(const float *)vp fog:(const SkFog *)fog
    fogRgb:(const float *)fogRgb slot:(NSUInteger)slot camY:(double)camY inWater:(int)inWater
{
    const SkEnv *e = &skNow;
    float mod1[4] = {1, 1, 1, 1};
    SkVert *dv = (SkVert *)skRing[slot].contents;
    float m[16];
    HMat hm;
    int n, i;

    [enc setDepthStencilState:dsNone];
    [enc setCullMode:MTLCullModeNone];
    if (skw.dim == 1) return;
    if (skw.dim == 2) {
        /* SkyRenderer.renderEndSky */
        [enc setRenderPipelineState:psSkyT];
        [enc setVertexBuffer:skEndBuf offset:0 atIndex:0];
        [enc setVertexBytes:vp length:64 atIndex:1];
        [enc setVertexBytes:mod1 length:sizeof(mod1) atIndex:2];
        [enc setFragmentTexture:skEndTex atIndex:0];
        [enc setFragmentSamplerState:samplerRepeat atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:36];
        return;
    }
    /* the sky disc */
    n = sk_build_disc(dv, 16.0f);
    for (i = 0; i < n; i++) sk_fog_vertex(&dv[i], e->skyColor, fog->skyEnd, fogRgb, 0.0f);
    [enc setRenderPipelineState:psSkyC];
    [enc setVertexBuffer:skRing[slot] offset:0 atIndex:0];
    [enc setVertexBytes:vp length:64 atIndex:1];
    [enc setVertexBytes:mod1 length:sizeof(mod1) atIndex:2];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)n];
    /* the sunrise and sunset fan */
    if (e->sunrise[3] > 0.001f) {
        hm_ident(&hm);
        hm_rot(&hm, 0, 90.0f);
        hm_rot(&hm, 2, (sk_sin(e->sunAngle * SK_DEG2RAD) < 0.0f ? 180.0f : 0.0f) + 90.0f);
        hm_scale(&hm, 1.0f, 1.0f, e->sunrise[3]);
        mat_mul(vp, hm.m, m);
        [enc setVertexBuffer:skSunriseBuf offset:0 atIndex:0];
        [enc setVertexBytes:m length:64 atIndex:1];
        [enc setVertexBytes:e->sunrise length:16 atIndex:2];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)skSunriseVerts];
    }
    /* the sun, the moon and the stars */
    {
        float rainB[4] = {1, 1, 1, 1.0f - sk_rain_level(&skw)};
        HMat base;

        hm_ident(&base);
        hm_rot(&base, 1, -90.0f);
        hm = base;
        hm_rot(&hm, 0, e->sunAngle);
        hm_translate(&hm, 0.0f, 100.0f, 0.0f);
        hm_scale(&hm, 30.0f, 1.0f, 30.0f);
        mat_mul(vp, hm.m, m);
        [enc setRenderPipelineState:psSkyTAdd];
        [enc setVertexBuffer:skSunBuf offset:0 atIndex:0];
        [enc setVertexBytes:m length:64 atIndex:1];
        [enc setVertexBytes:rainB length:16 atIndex:2];
        [enc setFragmentTexture:skSunTex atIndex:0];
        [enc setFragmentSamplerState:samplerUI atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        hm = base;
        hm_rot(&hm, 0, e->moonAngle);
        hm_translate(&hm, 0.0f, 100.0f, 0.0f);
        hm_scale(&hm, 20.0f, 1.0f, 20.0f);
        mat_mul(vp, hm.m, m);
        [enc setVertexBuffer:skMoonBuf offset:0 atIndex:0];
        [enc setVertexBytes:m length:64 atIndex:1];
        [enc setFragmentTexture:skMoonTex[e->moonPhase & 7] atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        if (e->starBrightness > 0.0f) {
            float sb[4] = {e->starBrightness, e->starBrightness, e->starBrightness, e->starBrightness};

            hm = base;
            hm_rot(&hm, 0, e->starAngle);
            mat_mul(vp, hm.m, m);
            [enc setRenderPipelineState:psSkyCAdd];
            [enc setVertexBuffer:skStarBuf offset:0 atIndex:0];
            [enc setVertexBytes:m length:64 atIndex:1];
            [enc setVertexBytes:sb length:16 atIndex:2];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)skStarVerts];
        }
    }
    /* the dark disc below the horizon: the eye is lower than the horizon height (63, minY when flat) */
    if (camY < (skw.flat ? -64.0 : 63.0) && !inWater) {
        float black[3] = {0, 0, 0};

        n = sk_build_disc(dv + 24, -16.0f);
        for (i = 0; i < n; i++) sk_fog_vertex(&dv[24 + i], black, fog->skyEnd, fogRgb, 12.0f);
        for (i = 0; i < n; i++) dv[24 + i].p[1] += 12.0f;
        [enc setRenderPipelineState:psSkyC];
        [enc setVertexBuffer:skRing[slot] offset:24U * sizeof(SkVert) atIndex:0];
        [enc setVertexBytes:vp length:64 atIndex:1];
        [enc setVertexBytes:mod1 length:sizeof(mod1) atIndex:2];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)n];
    }
}

/* CloudRenderer.prepare/render: the mesh follows the cell the camera is in, the offset the rest */
- (void)skDrawClouds:(id<MTLRenderCommandEncoder>)enc vp:(const float *)vp fog:(const SkFog *)fog
    ex:(double)ex ey:(double)ey ez:(double)ez
{
    const SkEnv *e = &skNow;
    float relBottom, relTop;
    int rel, cellX, cellZ;
    double cloudX, cloudZ, tw, th, off;
    float xin, zin;
    struct { float vp[16]; float color[4]; float offset[4]; float fog[4]; } cu;
    size_t q, total;

    if (skw.dim != 0 || skCloudTex.solid == NULL || e->cloudColor[3] <= 0.0f) return;
    relBottom = (float)((double)e->cloudHeight - ey);
    relTop = relBottom + 4.0f;
    rel = relTop < 0.0f ? SK_CLOUD_ABOVE : (relBottom > 0.0f ? SK_CLOUD_BELOW : SK_CLOUD_INSIDE);
    off = (double)(float)((double)(skw.gameTime % ((int64_t)skCloudTex.width * 400)) + (opt.has_tick ? (double)opt.partial : fmin(1.0, fmax(0.0, accumulator / 0.05))));
    cloudX = ex + off * 0.030000001f;
    cloudZ = ez + 3.96f;
    tw = (double)skCloudTex.width * 12.0;
    th = (double)skCloudTex.height * 12.0;
    cloudX -= floor(cloudX / tw) * tw;
    cloudZ -= floor(cloudZ / th) * th;
    cellX = (int)floor(cloudX / 12.0);
    cellZ = (int)floor(cloudZ / 12.0);
    xin = (float)(cloudX - (double)cellX * 12.0);
    zin = (float)(cloudZ - (double)cellZ * 12.0);
    if (skCloudBuf == nil || cellX != skCloudCx || cellZ != skCloudCz || rel != skCloudRel) {
        int radius = (int)ceilf(2048.0f / 12.0f);   /* CloudRenderer: range 128 chunks */
        size_t cap = 400000U;
        SkCloudVert *verts = malloc(cap * 4U * sizeof(SkCloudVert));

        if (verts == NULL) return;
        skCloudCx = cellX; skCloudCz = cellZ; skCloudRel = rel;
        skCloudQuads = sk_cloud_mesh(&skCloudTex, rel, cellX, cellZ, 1, radius, verts, cap);
        skCloudBuf = skCloudQuads > 0U ? [device newBufferWithBytes:verts length:skCloudQuads * 4U * sizeof(SkCloudVert)
            options:MTLResourceStorageModeShared] : nil;
        free(verts);
    }
    if (skCloudBuf == nil || skCloudQuads == 0U) return;
    memcpy(cu.vp, vp, 64);
    memcpy(cu.color, e->cloudColor, 16);
    cu.offset[0] = -xin; cu.offset[1] = relBottom; cu.offset[2] = -zin; cu.offset[3] = 0.0f;
    cu.fog[0] = fog->cloudEnd; cu.fog[1] = cu.fog[2] = cu.fog[3] = 0.0f;
    total = skCloudQuads;
    [enc setFrontFacingWinding:MTLWindingCounterClockwise];
    [enc setCullMode:MTLCullModeBack];
    [enc setVertexBytes:&cu length:sizeof(cu) atIndex:1];
    [enc setFragmentBytes:&cu length:sizeof(cu) atIndex:1];
    for (int pass_i = 0; pass_i < 2; pass_i++) {
        [enc setRenderPipelineState:pass_i == 0 ? psCloudDepth : psCloud];
        [enc setDepthStencilState:pass_i == 0 ? dsWrite : dsGreaterEqual];
        for (q = 0; q < total; q += MAX_QUADS_PER_DRAW) {
            size_t cnt = total - q < MAX_QUADS_PER_DRAW ? total - q : MAX_QUADS_PER_DRAW;

            [enc setVertexBuffer:skCloudBuf offset:q * 4U * sizeof(SkCloudVert) atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:cnt * 6U indexType:MTLIndexTypeUInt32
                indexBuffer:indexBuffer indexBufferOffset:0];
        }
    }
    [enc setCullMode:MTLCullModeNone];
}


- (void)runTicks
{
    McPlayerInput in;
    char error[256];

    memset(&in, 0, sizeof(in));
    in.forward = keys[13];
    in.backward = keys[1];
    in.left = keys[0];
    in.right = keys[2];
    in.jump = keys[49];
    in.shift = keys[56] || keys[60];
    in.sprint = keys[59] || keys[62];
    in.yaw = yaw;
    in.pitch = pitch;
    in.use = captured && mouseRight && !guiOpen && hcScreen == HC_SCREEN_NONE;
    in.attack = captured && mouseLeft && !guiOpen && hcScreen == HC_SCREEN_NONE;
    if (guiOpen || hcScreen != HC_SCREEN_NONE) {
        in.forward = in.backward = in.left = in.right = in.jump = in.shift = in.sprint = false;
    }
    prevState = curState;
    {
        McInventory *hinv = mc_session_inventory(session);
        McPlayerVitals hv;
        HHandsTick ht;
        const McItemStack *ms = mc_inventory_item(hinv, mc_inventory_selected_slot(hinv));
        const McItemStack *os = mc_inventory_item(hinv, MC_INVENTORY_SLOT_OFFHAND);
        int dur = 0, shield = 0, xbow = 0;

        memset(&ht, 0, sizeof(ht));
        ht.item[0] = ms != NULL && !mc_item_stack_is_empty(ms) ? ms->item_id : 0;
        ht.item[1] = os != NULL && !mc_item_stack_is_empty(os) ? os->item_id : 0;
        mc_local_player_vitals(mc_session_player(session), &hv);
        if (hands.swing_seen == 0 && ticks == 0) hands.swing_seen = -1;
        if (ht.item[0] != lastMainItem) { handsSince = 0; lastMainItem = ht.item[0]; } else if (handsSince < 100) handsSince++;
        ht.swap_scale = mc_local_player_item_swap_scale(mc_session_player(session), 1.0f);   /* Player.getItemSwapScale(1) */
        ht.swing_count = mc_local_player_swing_count(mc_session_player(session));
        ht.use_key = in.use && gotPosition;
        ht.use_anim = ht.item[0] > 0 ? hh_classify_item(mc_item_key(ht.item[0]), hv.food, &dur, &shield, &xbow) : HUA_NONE;
        ht.use_dur = dur;
        if (gotPosition) hh_tick(&hands, &ht);
        /* LocalPlayer.aiStep: the camera lags behind the view by half the difference per tick */
        xBobO = xBob; yBobO = yBob;
        xBob += (pitch - xBob) * 0.5f;
        yBob += (yaw - yBob) * 0.5f;
    }
    error[0] = '\0';
    if (mc_session_tick(session, &in, error, sizeof(error)) != 0 && tickWarned < 3) {
        /* a refused use or attack (an item MEDIUM does not model) is not a disconnect */
        fprintf(stderr, "render: tick %ld: %s (selected slot %d)\n", ticks, error,
            mc_inventory_selected_slot(mc_session_inventory(session)));
        tickWarned++;
    }
    mc_local_player_state(mc_session_player(session), &curState);
    {
        McInventory *pinv = mc_session_inventory(session);
        int32_t localEquip[8];
        int slotMap[8] = {-1, MC_INVENTORY_SLOT_OFFHAND, 36, 37, 38, 39, -1, -1}, q;

        slotMap[0] = pinv != NULL ? mc_inventory_selected_slot(pinv) : 0;
        for (q = 0; q < 8; q++) {   /* Inventory: 36 boots, 37 leggings, 38 chestplate, 39 helmet, 40 off hand */
            const McItemStack *st = pinv != NULL && slotMap[q] >= 0 ? mc_inventory_item(pinv, slotMap[q]) : NULL;

            localEquip[q] = st != NULL && st->count > 0 ? st->item_id : 0;
        }
        pm_tick(&pm, mesher, mc_session_world(session), mc_session_player(session), &curState, gotPosition,
            opt.name, localEquip);
        {
            PjWorld fw;

            fw.world = mc_session_world(session); fw.mesher = mesher;
            em_tick(&em_ctx, fw.world, pj_water, &fw);
        }
    }
    /* A dead player gets no more chunks from the server until it requests a respawn; there is
     * no death screen yet, so ask after 1.5 s like the vanilla Respawn button would. */
    if (lastHealth <= 0.0f && joined) {
        if (++deadTicks == 30) {
            char rerror[256];

            rerror[0] = '\0';
            fprintf(stderr, "render: you died; requesting respawn\n");
            if (mc_client_request_respawn(mc_session_client(session), rerror, sizeof(rerror)) != 0) {
                fprintf(stderr, "render: respawn failed: %s\n", rerror);
            }
        }
    } else {
        deadTicks = 0;
    }
    [self skTick];
    if (animPendingTicks < 400) animPendingTicks++;
    ticks++;
}

- (void)pumpGame
{
    double t = now_seconds();
    char error[256];
    int polls = 0, r;

    accumulator += t - lastTime;
    lastTime = t;
    if (accumulator > 0.5) accumulator = 0.5;
    while (polls++ < 2000 && (r = mc_session_poll(session, 0, error, sizeof(error))) == 1) {}
    if (r < 0 && !disconnected) {
        disconnected = 1;
        snprintf(disconnectReason, sizeof(disconnectReason), "connection lost: %s", error);
    }
    while (accumulator >= 0.05 && !disconnected) {
        [self runTicks];
        accumulator -= 0.05;
        if (!gotPosition) continue;
        if (ticks > 0 && prevState.x == 0.0 && prevState.y == 0.0 && prevState.z == 0.0) {
            prevState = curState;
        }
    }
    if (gotPosition && !opt.has_yaw && !joinedView) {
        yaw = curState.yaw;
        if (!opt.has_pitch) pitch = curState.pitch;
        joinedView = YES;
    }
}

/* ---- sections ---- */

- (void)scanSections
{
    McWorld *world = mc_session_world(session);
    int ccx = (int)floor(curState.x / 16.0), ccz = (int)floor(curState.z / 16.0);
    int R = opt.distance, sx, sz, sy;
    NSMutableArray<NSNumber *> *drop = nil;

    ncands = 0;
    candCursor = 0;
    if (world == NULL) return;
    for (sx = ccx - R; sx <= ccx + R; sx++) {
        for (sz = ccz - R; sz <= ccz + R; sz++) {
            float dx = (float)(sx - ccx), dz = (float)(sz - ccz);

            if (dx * dx + dz * dz > (float)(R * R) + 1.0f) continue;
            for (sy = MIN_SECTION; sy < MAX_SECTION; sy++) {
                SectionGPU *s = sections[@(section_key(sx, sy, sz))];
                float dy = (float)sy - (float)floor(curState.y / 16.0);

                if (s != nil && (!s->dirty || s->queued)) continue;
                if (ncands == candCap) {
                    int cap = candCap == 0 ? 1024 : candCap * 2;
                    Candidate *g = realloc(cands, (size_t)cap * sizeof(Candidate));

                    if (g == NULL) return;
                    cands = g;
                    candCap = cap;
                }
                cands[ncands].sx = sx;
                cands[ncands].sy = sy;
                cands[ncands].sz = sz;
                cands[ncands].d2 = dx * dx + dz * dz + dy * dy * 0.25f;
                ncands++;
            }
        }
    }
    qsort(cands, (size_t)ncands, sizeof(Candidate), cmp_candidate);
    /* forget sections that left the view range or whose chunk was dropped */
    for (NSNumber *key in sections) {
        SectionGPU *s = sections[key];
        float dx = (float)(s->sx - ccx), dz = (float)(s->sz - ccz);

        if (s->queued) continue;
        if (dx * dx + dz * dz > (float)((R + 2) * (R + 2)) ||
                mc_world_get_block(world, s->sx * 16, s->sy * 16, s->sz * 16) < 0) {
            if (drop == nil) drop = [NSMutableArray array];
            [drop addObject:key];
        }
    }
    if (drop != nil) {
        NSMutableArray<SectionGPU *> *kept = [NSMutableArray arrayWithCapacity:drawList.count];

        for (NSNumber *key in drop) sections[key]->removed = YES;
        [sections removeObjectsForKeys:drop];
        for (SectionGPU *s in drawList) if (!s->removed) [kept addObject:s];
        drawList = kept;
    }
    needScan = NO;
}

- (void)dispatchSnapshots
{
    McWorld *world = mc_session_world(session);
    int budget = 4, emptyBudget = 96;

    while (candCursor < ncands && budget > 0 && emptyBudget > 0 && atomic_load(&inflight) < 24) {
        Candidate c = cands[candCursor++];
        long long key = section_key(c.sx, c.sy, c.sz);
        SectionGPU *s = sections[@(key)];
        int empty = 0;
        double t0 = now_seconds();
        Cache *cache;

        if (s != nil && (s->queued || !s->dirty)) continue;
        cache = hm_snapshot(world, c.sx, c.sy, c.sz, &empty);
        if (cache == NULL && !empty) continue;
        [statsLock lock];
        samples_add(&snapSamples, (now_seconds() - t0) * 1000.0);
        samples_add(&snapAll, (now_seconds() - t0) * 1000.0);
        [statsLock unlock];
        if (s == nil) {
            s = [[SectionGPU alloc] init];
            s->sx = c.sx; s->sy = c.sy; s->sz = c.sz;
            sections[@(key)] = s;
        }
        s->dirty = NO;
        if (empty) emptyBudget--; else budget--;
        if (empty) {
            s->buffer = nil;
            memset(s->quads, 0, sizeof(s->quads));
            continue;
        }
        s->queued = YES;
        atomic_fetch_add(&inflight, 1);
        {
            int sx = c.sx, sy = c.sy, sz = c.sz;
            uint32_t lightHash = cache->light_hash;
            HMesher *m = mesher;
            id<MTLDevice> dev = device;

            dispatch_async(workQueue, ^{
                double w0 = now_seconds();
                MeshResult *res = [[MeshResult alloc] init];
                size_t total = 0, off = 0;
                int l;

                hm_mesh_cache(m, cache, sx, sy, sz, &self->workMesh);
                free(cache);
                for (l = 0; l < HM_LAYERS; l++) total += self->workMesh.layer[l].count * sizeof(HVertex);
                res->key = key;
                res->sx = sx; res->sy = sy; res->sz = sz;
                res->lightHash = lightHash;
                if (total > 0U) {
                    res->buffer = [dev newBufferWithLength:total options:MTLResourceStorageModeShared];
                    for (l = 0; l < HM_LAYERS; l++) {
                        const HVertexBuf *b = &self->workMesh.layer[l];
                        size_t quads = b->count / 4U;

                        if (quads > MAX_QUADS_PER_DRAW) quads = MAX_QUADS_PER_DRAW;
                        res->offset[l] = off;
                        res->quads[l] = (uint32_t)quads;
                        if (b->count > 0U) {
                            memcpy((uint8_t *)res->buffer.contents + off, b->v,
                                b->count * sizeof(HVertex));
                        }
                        off += b->count * sizeof(HVertex);
                    }
                }
                res->atlasVersion = m->version;
                [self->resultLock lock];
                [self->results addObject:res];
                [self->resultLock unlock];
                [self->statsLock lock];
                samples_add(&self->meshSamples, (now_seconds() - w0) * 1000.0);
                samples_add(&self->meshAll, (now_seconds() - w0) * 1000.0);
                [self->statsLock unlock];
                atomic_fetch_sub(&self->inflight, 1);
            });
        }
    }
}

- (void)installResults
{
    NSArray<MeshResult *> *fresh;
    NSMutableArray<MeshResult *> *keep = [NSMutableArray array];

    [resultLock lock];
    fresh = [results copy];
    [results removeAllObjects];
    [resultLock unlock];
    [held addObjectsFromArray:fresh];
    for (MeshResult *r in held) {
        SectionGPU *s;

        if (r->atlasVersion > atlasUploaded) { [keep addObject:r]; continue; }
        s = sections[@(r->key)];
        if (s == nil) continue;
        s->buffer = r->buffer;
        memcpy(s->offset, r->offset, sizeof(s->offset));
        memcpy(s->quads, r->quads, sizeof(s->quads));
        s->queued = NO;
        s->lightHash = r->lightHash;
        if (s->lightChecks < LIGHT_CHECKS / 2) s->lightChecks = LIGHT_CHECKS / 2;
        s->nextCheck = 0.0;
        if (!s->inDraw && s->buffer != nil) { s->inDraw = YES; [drawList addObject:s]; }
    }
    [held removeAllObjects];
    [held addObjectsFromArray:keep];
}

/* ---- rendering ---- */

/* The atlas mip chain (levels 1..4), built on the CPU tile by tile with hatlas_tile_mips (the
 * vanilla cutout mipmaps, see there). */
static void atlas_build_mips(const uint8_t *base, int rows, uint8_t *lv[5])
{
    int tilesX = ATLAS_SIZE / 16, tilesY = rows / 16, L, tx, ty, y;

    lv[0] = (uint8_t *)base;
    for (L = 1; L <= 4; L++) lv[L] = (uint8_t *)malloc((size_t)(ATLAS_SIZE >> L) * (size_t)(rows >> L) * 4U);
    for (L = 1; L <= 4; L++) if (lv[L] == NULL) return;
    for (ty = 0; ty < tilesY; ty++) {
        for (tx = 0; tx < tilesX; tx++) {
            uint8_t tile[16 * 16 * 4], m1[8 * 8 * 4], m2[4 * 4 * 4], m3[2 * 2 * 4], m4[4];
            uint8_t *o[5];

            o[0] = NULL; o[1] = m1; o[2] = m2; o[3] = m3; o[4] = m4;
            for (y = 0; y < 16; y++) {
                memcpy(tile + (size_t)y * 64U,
                    base + ((size_t)(ty * 16 + y) * ATLAS_SIZE + (size_t)tx * 16U) * 4U, 64U);
            }
            hatlas_tile_mips(tile, o);
            for (L = 1; L <= 4; L++) {
                int bs = 16 >> L, lw = ATLAS_SIZE >> L;

                for (y = 0; y < bs; y++) {
                    memcpy(lv[L] + ((size_t)(ty * bs + y) * (size_t)lw + (size_t)(tx * bs)) * 4U,
                        o[L] + (size_t)y * (size_t)bs * 4U, (size_t)bs * 4U);
                }
            }
        }
    }
}

/* The animated sprites of the atlas (blocks, items, GUI sprites): the pending client ticks advance
 * their state like TextureAtlas.cycleAnimationFrames, and every sprite whose frame (or interpolated
 * mix) changed has its cells rewritten on all five mip levels, from the mip chains of its frames.
 * Runs on the render thread before anything is encoded, after the full atlas upload, which it
 * follows with every animated sprite when that upload happened (it brings back the first frame). */
- (void)uploadAnimations:(id<MTLCommandBuffer>)cb
{
    typedef struct { int x, y, w, h, level; size_t off; } Region;
    Region *reg = NULL;
    uint8_t *pack = NULL;
    size_t total = 0;
    int nreg = 0, i, L;

    if (mesher->nanims == 0) { animPendingTicks = 0; return; }
    if (pthread_mutex_trylock(&mesher->lock) != 0) return;
    if (animAtlasSeen != atlasUploaded) {
        for (i = 0; i < mesher->nanims; i++) mesher->anims[i].pending = 1;
        animAtlasSeen = atlasUploaded;
    }
    while (animPendingTicks > 0) { hm_anim_tick(mesher); animPendingTicks--; }
    for (i = 0; i < mesher->nanims; i++) {
        const struct HAnim *a = &mesher->anims[i];

        if (a->pending) total += (size_t)a->tw * (size_t)a->th * 4U * 4U / 3U + 5U * 64U;
    }
    if (total > 0) {
        reg = (Region *)malloc((size_t)mesher->nanims * 5U * sizeof(Region));
        pack = (uint8_t *)malloc(total);
    }
    if (reg != NULL && pack != NULL) {
        size_t off = 0;

        for (i = 0; i < mesher->nanims; i++) {
            struct HAnim *a = &mesher->anims[i];
            const Sprite *s = &mesher->sprites[a->sprite];

            if (!a->pending) continue;
            a->pending = 0;
            for (L = 0; L < 5; L++) {
                Region *r = &reg[nreg++];

                r->x = s->x >> L;
                r->y = s->y >> L;
                r->w = a->tw >> L;
                r->h = a->th >> L;
                r->level = L;
                r->off = off;
                hanim_level_pixels(a, L, pack + off);
                off += (size_t)r->w * (size_t)r->h * 4U;
            }
        }
        total = off;
    }
    pthread_mutex_unlock(&mesher->lock);
    if (nreg > 0) {
        id<MTLBuffer> staging = [device newBufferWithBytes:pack length:total
                                                    options:MTLResourceStorageModeShared];
        id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];

        for (i = 0; i < nreg; i++) {
            [blit copyFromBuffer:staging sourceOffset:reg[i].off
                sourceBytesPerRow:(NSUInteger)reg[i].w * 4U
                sourceBytesPerImage:(NSUInteger)reg[i].w * (NSUInteger)reg[i].h * 4U
                sourceSize:MTLSizeMake((NSUInteger)reg[i].w, (NSUInteger)reg[i].h, 1)
                toTexture:atlasTexture destinationSlice:0 destinationLevel:(NSUInteger)reg[i].level
                destinationOrigin:MTLOriginMake((NSUInteger)reg[i].x, (NSUInteger)reg[i].y, 0)];
        }
        [blit endEncoding];
    }
    free(reg);
    free(pack);
}

- (void)uploadAtlas:(id<MTLCommandBuffer>)cb
{
    unsigned version;
    int rows;
    id<MTLBuffer> staging;
    id<MTLBlitCommandEncoder> blit;
    size_t bytes;

    if (mesher->version == atlasUploaded) return;
    if (pthread_mutex_trylock(&mesher->lock) != 0) return;
    version = mesher->version;
    rows = (mesher->used_height + 15) & ~15;
    if (rows > ATLAS_SIZE) rows = ATLAS_SIZE;
    bytes = (size_t)rows * ATLAS_SIZE * 4U;
    staging = [device newBufferWithBytes:mesher->atlas length:bytes
                                 options:MTLResourceStorageModeShared];
    {
        uint8_t *levels[5];
        int L;

        /* the mips come from the private copy, so the lock is not held while they are built */
        pthread_mutex_unlock(&mesher->lock);
        atlas_build_mips((const uint8_t *)staging.contents, rows, levels);
        blit = [cb blitCommandEncoder];
        [blit copyFromBuffer:staging sourceOffset:0 sourceBytesPerRow:ATLAS_SIZE * 4U
            sourceBytesPerImage:bytes sourceSize:MTLSizeMake(ATLAS_SIZE, (NSUInteger)rows, 1)
            toTexture:atlasTexture destinationSlice:0 destinationLevel:0
            destinationOrigin:MTLOriginMake(0, 0, 0)];
        for (L = 1; L <= 4; L++) {
            NSUInteger lw = (NSUInteger)(ATLAS_SIZE >> L), lh = (NSUInteger)(rows >> L);
            id<MTLBuffer> mb;

            if (levels[L] == NULL || lh == 0) continue;
            mb = [device newBufferWithBytes:levels[L] length:lw * lh * 4U
                                    options:MTLResourceStorageModeShared];
            [blit copyFromBuffer:mb sourceOffset:0 sourceBytesPerRow:lw * 4U
                sourceBytesPerImage:lw * lh * 4U sourceSize:MTLSizeMake(lw, lh, 1)
                toTexture:atlasTexture destinationSlice:0 destinationLevel:(NSUInteger)L
                destinationOrigin:MTLOriginMake(0, 0, 0)];
            free(levels[L]);
        }
    }
    [blit endEncoding];
    atlasUploaded = version;
}

static void frustum_planes(const float *m, float planes[6][4])
{
    /* rows of the column-major view-projection; Metal clip z is 0..1 */
    float row[4][4];
    int r, c, i;

    for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) row[r][c] = m[c * 4 + r];
    for (c = 0; c < 4; c++) {
        planes[0][c] = row[3][c] + row[0][c];
        planes[1][c] = row[3][c] - row[0][c];
        planes[2][c] = row[3][c] + row[1][c];
        planes[3][c] = row[3][c] - row[1][c];
        planes[4][c] = row[2][c];
        planes[5][c] = row[3][c] - row[2][c];
    }
    for (i = 0; i < 6; i++) {
        float n = sqrtf(planes[i][0] * planes[i][0] + planes[i][1] * planes[i][1] +
            planes[i][2] * planes[i][2]);

        if (n > 0.0f) for (c = 0; c < 4; c++) planes[i][c] /= n;
    }
}

typedef struct {
    __unsafe_unretained SectionGPU *s;
    float d2;
} VisibleSection;

static int cmp_far_first(const void *a, const void *b)
{
    float x = ((const VisibleSection *)a)->d2, y = ((const VisibleSection *)b)->d2;

    return x > y ? -1 : (x < y ? 1 : 0);
}

- (void)renderToPass:(MTLRenderPassDescriptor *)pass width:(NSUInteger)w height:(NSUInteger)h
    drawable:(id<MTLDrawable>)drawable commandBuffer:(id<MTLCommandBuffer>)cb
{
    McPlayerState a = prevState, b = curState;
    double partial = accumulator / 0.05, ex, ey, ez;
    double eye = 1.62;
    float fyaw = yaw * 3.14159265f / 180.0f, fpitch = pitch * 3.14159265f / 180.0f;
    float fwd[3], right[3], up[3], proj[16], viewm[16], vp[16];
    float aspect = (float)w / (float)h, fov = (opt.fov > 0.0f ? opt.fov : 70.0f) * 3.14159265f / 180.0f;
    float f = 1.0f / tanf(fov * 0.5f), nearz = 0.05f, farz = 4096.0f;
    float planes[6][4];
    FrameUniforms *u;
    NSUInteger slot = (NSUInteger)frameSlot;
    int underwater = (b.flags & MC_PLAYER_FLAG_UNDER_WATER) != 0U;
    id<MTLRenderCommandEncoder> enc;
    VisibleSection *vis;
    size_t nvis = 0, vertices = 0;
    int draws = 0, i, entsDrawn = 0;
    HVertexBuf dyn;
    int camOrigin[3];
    size_t crumbleStart = 0, crumbleQuads = 0, itemStart = 0, itemQuads = 0, transStart = 0, transQuads = 0, addStart = 0, addQuads = 0,
        shadowStart = 0, shadowQuads = 0;
    double playerPos[3];
    size_t playerStart = 0;

    if (partial > 1.0) partial = 1.0;
    if (partial < 0.0) partial = 0.0;
    if (!gotPosition) { a = b; }
    ex = a.x + (b.x - a.x) * partial;
    ey = a.y + (b.y - a.y) * partial;
    ez = a.z + (b.z - a.z) * partial;
    if ((b.flags & MC_PLAYER_FLAG_CROUCHING) != 0U) eye = 1.27;
    if ((b.flags & MC_PLAYER_FLAG_SWIMMING) != 0U) eye = 0.4;
    ex += recordOffset[0];
    ez += recordOffset[1];
    playerPos[0] = ex; playerPos[1] = ey; playerPos[2] = ez;
    ey += (double)pm_camera_eye(&pm, (float)partial, (float)eye);
    if (pm.perspective != 0 && gotPosition) {
        /* CameraType.THIRD_PERSON_BACK/FRONT: Camera.alignWithEntity's detached branch */
        double from[3] = {ex, ey, ez}, cam[3];
        float cf[3], camYaw, camPitch, dist;

        pm_camera_third(mc_session_player(session), from, yaw, pitch, pm.perspective == 2, 4.0f, cam, &camYaw, &camPitch, cf,
            &dist);
        ex = cam[0]; ey = cam[1]; ez = cam[2];
        fyaw = camYaw * 3.14159265f / 180.0f;
        fpitch = camPitch * 3.14159265f / 180.0f;
    }
    fwd[0] = -sinf(fyaw) * cosf(fpitch);
    fwd[1] = -sinf(fpitch);
    fwd[2] = cosf(fyaw) * cosf(fpitch);
    right[0] = -fwd[2]; right[1] = 0.0f; right[2] = fwd[0];
    {
        float n = sqrtf(right[0] * right[0] + right[2] * right[2]);

        if (n < 1e-6f) { right[0] = -1.0f; right[2] = 0.0f; n = 1.0f; }
        right[0] /= n; right[2] /= n;
    }
    up[0] = right[1] * fwd[2] - right[2] * fwd[1];
    up[1] = right[2] * fwd[0] - right[0] * fwd[2];
    up[2] = right[0] * fwd[1] - right[1] * fwd[0];

    memset(proj, 0, sizeof(proj));
    proj[0] = f / aspect;
    proj[5] = f;
    proj[10] = nearz / (farz - nearz);     /* reversed Z: near maps to 1, far to 0 */
    proj[11] = -1.0f;
    proj[14] = nearz * farz / (farz - nearz);
    memset(viewm, 0, sizeof(viewm));
    viewm[0] = right[0]; viewm[1] = up[0]; viewm[2] = -fwd[0];
    viewm[4] = right[1]; viewm[5] = up[1]; viewm[6] = -fwd[1];
    viewm[8] = right[2]; viewm[9] = up[2]; viewm[10] = -fwd[2];
    viewm[15] = 1.0f;
    mat_mul(proj, viewm, vp);
    frustum_planes(vp, planes);

    u = (FrameUniforms *)((uint8_t *)uniformRing.contents + slot * 256U);
    memset(u, 0, sizeof(*u));
    memcpy(u->vp, vp, sizeof(vp));
    /* FogRenderer.setupFog: the colour (atmosphere, water or lava, void darkness, water brightening),
     * the environmental and the render distance fog */
    {
        float wv = sk_water_vision(underwater, skWaterTime), darkness, range = skw.flat ? 1.0f : 32.0f;
        int lava = (b.flags & MC_PLAYER_FLAG_IN_LAVA) != 0U && !underwater;

        if (lava) {
            sk_rgb24(-6743808, skFogRgb);
            sk_fog_setup(&skNow, 0, 0.0f, 0.0f, opt.distance, &skFog);
            skFog.envStart = 0.25f; skFog.envEnd = 1.0f; skFog.skyEnd = 1.0f; skFog.cloudEnd = 1.0f;
        } else if (underwater) {
            memcpy(skFogRgb, skNow.waterFogColor, sizeof(skFogRgb));
            sk_fog_setup(&skNow, 1, wv, 0.0f, opt.distance, &skFog);
        } else {
            sk_fog_base_color(&skNow, fwd, opt.distance, sk_rain_level(&skw), sk_thunder_level(&skw), skFogRgb);
            sk_fog_setup(&skNow, 0, 0.0f, skRainFog, opt.distance, &skFog);
        }
        darkness = sk_clampf((range + (-64.0f) - (float)ey) / range, 0.0f, 1.0f);
        float bossDarkAmount = 0.0f;
        {
            /* GameRenderer.tick: bossOverlayWorldDarkening rises 0.05 per tick while a bar darkens the screen, falls 0.0125 */
            static long bossTick = -1;
            static float bossDark, bossDarkO;
            McClientState *bst = session != NULL ? mc_session_state(session) : NULL;

            if (bossTick < 0) bossTick = ticks;
            while (bossTick < ticks) {
                size_t bn = bst != NULL ? mc_client_state_boss_bar_count(bst) : 0U, bi;
                int darken = 0;

                for (bi = 0; bi < bn; bi++) {
                    McBossBar bb;

                    if (mc_client_state_boss_bar_at(bst, bi, &bb) && bb.darken_screen) darken = 1;
                }
                bossDarkO = bossDark;
                if (darken) { bossDark += 0.05f; if (bossDark > 1.0f) bossDark = 1.0f; }
                else if (bossDark > 0.0f) bossDark -= 0.0125f;
                bossTick++;
            }
            bossDarkAmount = bossDarkO + (float)partial * (bossDark - bossDarkO);
        }
        sk_fog_finish(skFogRgb, lava, darkness, bossDarkAmount, underwater ? wv : 0.0f);
        /* the render distance fog is the same for every environment */
        {
            float rdb = (float)(opt.distance * 16), span = sk_clampf(rdb / 10.0f, 4.0f, 64.0f);

            skFog.rdStart = rdb - span; skFog.rdEnd = rdb;
        }
        u->fogColor[0] = skFogRgb[0]; u->fogColor[1] = skFogRgb[1]; u->fogColor[2] = skFogRgb[2];
        u->params[0] = skFog.envStart; u->params[1] = skFog.envEnd;
        u->fog2[0] = skFog.rdStart; u->fog2[1] = skFog.rdEnd;
        pass.colorAttachments[0].clearColor = MTLClearColorMake((double)skFogRgb[0], (double)skFogRgb[1],
            (double)skFogRgb[2], 1.0);
        skLavaNow = lava;
    }
    u->fogColor[3] = 1.0f;
    memcpy(u->camRight, right, sizeof(right));
    memcpy(u->camUp, up, sizeof(up));
    memcpy(u->camFwd, fwd, sizeof(fwd));
    u->view[0] = tanf(fov * 0.5f) * aspect;
    u->view[1] = tanf(fov * 0.5f);

    /* entities (boxes) and the targeted block outline, in the frame's dynamic buffer */
    memset(&dyn, 0, sizeof(dyn));
    camOrigin[0] = (int)floor(ex); camOrigin[1] = (int)floor(ey); camOrigin[2] = (int)floor(ez);
    {
        HVertex *store = (HVertex *)dynRing[slot].contents;
        size_t capVerts = DYN_BUFFER_SIZE / sizeof(HVertex);
        McWorld *world = mc_session_world(session);
        HVertexBuf tmp, itm, shd, etr, eadd;
        McBlockTarget target;
        int itemsLocked = 0;
        McError err;

        memset(&tmp, 0, sizeof(tmp));
        tmp.origin[0] = camOrigin[0]; tmp.origin[1] = camOrigin[1]; tmp.origin[2] = camOrigin[2];
        itm = tmp;
        shd = tmp;
        etr = tmp;
        eadd = tmp;
        em_buf_trans = &etr; em_buf_add = &eadd;
        em_cam[0] = ex; em_cam[1] = ey; em_cam[2] = ez;
        struct { const PjDesc *d; PjMeta meta; double pos[3]; float yRot, xRot, age; int sky, blk; } pjDraw[128];
        int npj = 0;
        /* the item models come from the mesher cache (atlas, lock): skipped for a frame when it is busy */
        itemsLocked = pthread_mutex_trylock(&mesher->lock) == 0;
        if (itemsLocked) hud_mesher = mesher;
        for (i = 0; i < entityCount; i++) {
            McEntityState es;
            uint8_t r, g, bl;
            double bb[6], box[6], d[3];
            int32_t sky = 15, blk = 0;
            int k;

            if (!mc_world_entity_state(world, entityIds[i], &es)) {
                entityIds[i] = entityIds[--entityCount];
                entTrack[i] = entTrack[entityCount];
                entityItem[i] = entityItem[entityCount];
                entityStack[i] = entityStack[entityCount];
                entityBob[i] = entityBob[entityCount];
                entityBorn[i] = entityBorn[entityCount];
                entityPj[i] = entityPj[entityCount];
                pjTrack[i] = pjTrack[entityCount];
                i--;
                continue;
            }
            /* the state is the one of the last tick: move the box from the position of the
             * tick before to this one by the partial tick, as the entity renderer does */
            if (entTrack[i].tick < 0) {
                entTrack[i].cur[0] = es.x; entTrack[i].cur[1] = es.y; entTrack[i].cur[2] = es.z;
                entTrack[i].prev[0] = es.x; entTrack[i].prev[1] = es.y; entTrack[i].prev[2] = es.z;
                entTrack[i].tick = ticks;
            } else if (entTrack[i].tick != ticks) {
                for (k = 0; k < 3; k++) entTrack[i].prev[k] = entTrack[i].cur[k];
                entTrack[i].cur[0] = es.x; entTrack[i].cur[1] = es.y; entTrack[i].cur[2] = es.z;
                entTrack[i].tick = ticks;
            }
            if (es.predicted) {   /* the client ticks this entity: Entity.xo/yo/zo is the position before the last tick */
                entTrack[i].prev[0] = es.xo; entTrack[i].prev[1] = es.yo; entTrack[i].prev[2] = es.zo;
            }
            for (k = 0; k < 3; k++) {
                d[k] = entTrack[i].prev[k] + (entTrack[i].cur[k] - entTrack[i].prev[k]) * partial -
                    entTrack[i].cur[k];
            }
            if (!es.alive || !hm_entity_boxed(es.type_id) || fabs(es.x - ex) > 60.0 ||
                    fabs(es.z - ez) > 60.0 || fabs(es.y - ey) > 60.0) {
                continue;
            }
            if (em_has_model(es.type_id)) {
                EmEnt *me = em_find(&em_ctx, entityIds[i]);

                if (me != NULL && me->a.init) continue;   /* drawn as a model below */
            }
            if (es.type_id == PM_PLAYER_TYPE) {
                PmEnt *pe = pm_find(&pm, entityIds[i]);

                if (pe != NULL && pe->hasSprite && pe->a.init) continue;   /* drawn as a model below */
            }
            {
                const PjDesc *pd = pj_describe(es.type_id);

                if (pd != NULL) {
                    /* a projectile: the client tick state, then the model (drawn below, outside the mesher lock)
                     * or the camera facing item */
                    PjTrack *pt = &pjTrack[i];
                    double ppos[3], eyeD[3];
                    float pyaw, ppitch;
                    int psky, pblk;
                    double ad[3] = {es.delta_x, es.delta_y, es.delta_z}, ap[3] = {es.x, es.y, es.z};

                    if (!pt->init) pt->tick = ticks - 1;
                    if (pt->tick < ticks - 4) pt->tick = ticks - 4;
                    while (pt->tick < ticks) {
                        PjWorld pw;

                        pw.world = world; pw.mesher = mesher;
                        pj_tick(pt, pd, ap, ad, es.y_rot, es.x_rot, &entityPj[i], itemsLocked ? pj_solid : NULL, &pw);
                        pt->tick++;
                    }
                    pj_interp(pt, (float)partial, ppos, &pyaw, &ppitch);
                    (void)eyeD;
                    if (fabs(ppos[0] - ex) > 60.0 || fabs(ppos[1] - ey) > 60.0 || fabs(ppos[2] - ez) > 60.0) continue;
                    hud_entity_light(world, ppos[0], ppos[1] + 0.1, ppos[2], &psky, &pblk);
                    if (pd->kind == PJK_ITEM) {
                        int item = entityItem[i] > 0 ? entityItem[i] : pj_item_id(pd->item);
                        const HItemMesh *pmesh = pj_mesh(mesher, item, itemsLocked);

                        if (pmesh != NULL) {
                            float back[3] = {-fwd[0], -fwd[1], -fwd[2]};

                            pj_emit_billboard(&itm, pmesh, ppos, right, up, back, pd->scale, pd->fullBright, psky, pblk);
                            entsDrawn++;
                        }
                    } else if (npj < 128) {
                        pjDraw[npj].d = pd; pjDraw[npj].meta = entityPj[i];
                        memcpy(pjDraw[npj].pos, ppos, sizeof(ppos));
                        pjDraw[npj].yRot = pyaw; pjDraw[npj].xRot = ppitch;
                        pjDraw[npj].age = (float)(ticks - entityBorn[i]) + (float)partial;
                        pjDraw[npj].sky = psky; pjDraw[npj].blk = pblk;
                        npj++;
                        entsDrawn++;
                    }
                    continue;
                }
            }
            if (es.type_id == ENTITY_TYPE_ITEM && itemsLocked) {
                /* a dropped item: its model, or a generic sprite while the stack is unknown;
                 * ItemEntityRenderer at the interpolated position, with the stack's copies */
                int known = entityItem[i] > 0;
                int item = known ? entityItem[i] : hud_item_by_key("minecraft:paper");
                const HItemMesh *mesh;

                if (known && entityStack[i] <= 0) continue;   /* taken: the entity is gone */
                mesh = hud_item_cached(mesher, item, HC_GROUND);
                if (mesh != NULL) {
                    double px = es.x + d[0], py = es.y + d[1], pz = es.z + d[2];
                    float age = (float)(ticks - entityBorn[i]) + (float)partial;
                    int isky, iblk;

                    hud_entity_light(world, px, py + ITEM_EYE_HEIGHT, pz, &isky, &iblk);
                    hud_emit_item_entity(&itm, mesh, px, py, pz, age, entityBob[i], known ? entityStack[i] : 1,
                        item, isky, iblk);
                    if (shadowReady) {
                        HShadowPiece sp[16];
                        int ns = hud_shadow_pieces(mesher, world, px, py, pz,
                            (px - ex) * (px - ex) + (py - ey) * (py - ey) + (pz - ez) * (pz - ez), 0.15f, 0.75f, sp, 16), si;

                        for (si = 0; si < ns; si++) {
                            hud_emit_shadow_piece(&shd, px, py, pz, sp[si].x0, sp[si].x1, sp[si].y, sp[si].z0,
                                sp[si].z1, 0.15f, sp[si].alpha, shadowUV);
                        }
                    }
                    entsDrawn++;
                    continue;
                }
            }
            if (es.type_id == ENTITY_TYPE_ITEM) continue;   /* the mesher is busy or the model is not ready for a frame: never the box */
            hm_entity_color(es.type_id, &r, &g, &bl);
            bb[0] = es.min_x; bb[1] = es.min_y; bb[2] = es.min_z;
            bb[3] = es.max_x; bb[4] = es.max_y; bb[5] = es.max_z;
            hm_entity_box(es.type_id, bb, box);
            /* lit like the block the box centre is in */
            if (!mc_world_light(world, (int32_t)floor((box[0] + box[3]) * 0.5),
                    (int32_t)floor((box[1] + box[4]) * 0.5),
                    (int32_t)floor((box[2] + box[5]) * 0.5), &sky, &blk)) {
                sky = 15; blk = 0;
            }
            hm_emit_box(mesher, &tmp, box[0] + d[0], box[1] + d[1], box[2] + d[2],
                box[3] + d[0], box[4] + d[1], box[5] + d[2], r, g, bl, 255, sky, blk);
            entsDrawn++;
        }
        if (itemsLocked) {
            /* ItemPickupParticleGroup: lerp(time^2) from the item to (y + eyeY) / 2 of the collector;
             * the render state of the item (age, bob, stack, light, shadow) is the frozen one */
            for (i = 0; i < pickupCount; i++) {
                long age = ticks - pickups[i].start;
                float t;
                double tx, ty, tz, px, py, pz;
                const HItemMesh *mesh;

                if (age >= 3) { pickups[i] = pickups[--pickupCount]; i--; continue; }
                t = ((float)age + (float)partial) / 3.0f;
                t *= t;
                if (pickups[i].who == localEntityId) {
                    tx = prevState.x + (curState.x - prevState.x) * partial;
                    ty = prevState.y + (curState.y - prevState.y) * partial;
                    tz = prevState.z + (curState.z - prevState.z) * partial;
                    ty += hud_player_eye(curState.pose) * 0.5;
                } else {
                    McEntityState cs;

                    if (!mc_world_entity_state(world, pickups[i].who, &cs)) { pickups[i].start = ticks - 3; continue; }
                    tx = cs.x; ty = cs.y + hud_entity_eye(&cs) * 0.5; tz = cs.z;
                }
                px = pickups[i].x + (tx - pickups[i].x) * (double)t;
                py = pickups[i].y + (ty - pickups[i].y) * (double)t;
                pz = pickups[i].z + (tz - pickups[i].z) * (double)t;
                if (pickups[i].nshadow < 0) {
                    pickups[i].nshadow = hud_shadow_pieces(mesher, world, pickups[i].x, pickups[i].y, pickups[i].z,
                        (pickups[i].x - ex) * (pickups[i].x - ex) + (pickups[i].y - ey) * (pickups[i].y - ey) +
                        (pickups[i].z - ez) * (pickups[i].z - ez), 0.15f, 0.75f, pickups[i].shadow, 8);
                }
                mesh = hud_item_cached(mesher, pickups[i].item, HC_GROUND);
                if (mesh != NULL) {
                    int si;

                    hud_emit_item_entity(&itm, mesh, px, py, pz, pickups[i].age, pickups[i].bob, pickups[i].count,
                        pickups[i].item, pickups[i].sky, pickups[i].blk);
                    for (si = 0; shadowReady && si < pickups[i].nshadow; si++) {
                        const HShadowPiece *sp = &pickups[i].shadow[si];

                        hud_emit_shadow_piece(&shd, px, py, pz, sp->x0, sp->x1, sp->y, sp->z0, sp->z1, 0.15f,
                            sp->alpha, shadowUV);
                    }
                }
            }
        }
        mc_error_clear(&err);
        if (itemsLocked) pthread_mutex_unlock(&mesher->lock);
        /* LevelRenderer: the outline is drawn only while the HUD is not hidden (F1) */
        if (gotPosition && !opt.no_hud && mc_local_player_pick(mc_session_player(session), &target, &err) &&
                target.hit) {
            hm_emit_outline(mesher, &tmp, target.x, target.y, target.z, target.x + 1,
                target.y + 1, target.z + 1, 0.0035);
        }
        playerStart = tmp.count;
        {
            int k;
            int32_t psky = 15, pblk = 0;

            for (k = 0; k < pm.n; k++) {
                PmEnt *pe = &pm.ent[k];
                double pos[3];

                if (!pe->used || !pe->a.init || !pe->hasSprite || tmp.count + 400U > capVerts) continue;
                pos[0] = pm_lerpd(partial, pe->a.xo, pe->a.x);
                pos[1] = pm_lerpd(partial, pe->a.yo, pe->a.y);
                pos[2] = pm_lerpd(partial, pe->a.zo, pe->a.z);
                if (fabs(pos[0] - ex) > 60.0 || fabs(pos[1] - ey) > 60.0 || fabs(pos[2] - ez) > 60.0) continue;
                psky = 15; pblk = 0;
                mc_world_light(world, (int32_t)floor(pos[0]), (int32_t)floor(pos[1] + 1.0), (int32_t)floor(pos[2]),
                    &psky, &pblk);
                pm_emit_player(&tmp, &itm, mesher, &pm, pe, (float)partial, pos, 0, 0.0f, 0.0f, pe->pose == MC_POSE_SWIMMING, (int)psky,
                    (int)pblk, NULL);
                entsDrawn++;
            }
            for (k = 0; k < em_ctx.n; k++) {
                const EmEnt *me = &em_ctx.ent[k];
                double pos[3];

                if (!me->used || !me->a.init || tmp.count + 3000U > capVerts) continue;
                pos[0] = pm_lerpd(partial, me->a.xo, me->a.x);
                pos[1] = pm_lerpd(partial, me->a.yo, me->a.y);
                pos[2] = pm_lerpd(partial, me->a.zo, me->a.z);
                if (fabs(pos[0] - ex) > 60.0 || fabs(pos[1] - ey) > 60.0 || fabs(pos[2] - ez) > 60.0) continue;
                psky = 15; pblk = 0;
                mc_world_light(world, (int32_t)floor(pos[0]), (int32_t)floor(pos[1] + me->eye), (int32_t)floor(pos[2]),
                    &psky, &pblk);
                em_emit_entity(&tmp, &itm, &em_ctx, &em_sprites, mesher, me, (float)partial, pos, (int)psky, (int)pblk);
                entsDrawn++;
            }
            for (k = 0; k < npj; k++) {
                if (tmp.count + 400U > capVerts) break;
                pj_emit_model(&tmp, &em_sprites, mesher, pjDraw[k].d, &pjDraw[k].meta, pjDraw[k].pos, pjDraw[k].yRot,
                    pjDraw[k].xRot, pjDraw[k].age, pjDraw[k].sky, pjDraw[k].blk);
            }
            if (pm.hasLocal && pm.perspective != 0 && gotPosition && pm.local.a.init && pm.local.hasSprite &&
                    tmp.count + 400U <= capVerts) {
                psky = 15; pblk = 0;
                mc_world_light(world, (int32_t)floor(playerPos[0]), (int32_t)floor(playerPos[1] + 1.0),
                    (int32_t)floor(playerPos[2]), &psky, &pblk);
                pm_emit_player(&tmp, &itm, mesher, &pm, &pm.local, (float)partial, playerPos, 1, yaw, pitch,
                    (b.flags & MC_PLAYER_FLAG_IN_WATER) != 0U, (int)psky, (int)pblk, NULL);
                entsDrawn++;
            }
        }
        if (tmp.count > capVerts) tmp.count = capVerts;
        if (playerStart > tmp.count) playerStart = tmp.count;
        {
            McBreakState bs;
            McInventory *binv = mc_session_inventory(session);
            size_t base = tmp.count;

            if (binv != NULL && crumbleReady && base + 24U <= capVerts &&
                    mc_inventory_break_state(binv, &bs) && bs.destroying) {
                int stage = (int)(bs.progress * 10.0f);

                if (stage < 0) stage = 0;
                if (stage > 9) stage = 9;
                hud_emit_crumble(&tmp, bs.x, bs.y, bs.z, crumbleUV[stage]);
                crumbleStart = base / 4U;
                crumbleQuads = (tmp.count - base) / 4U;
            }
            if (itm.count > 0U) {
                size_t q, room = capVerts > tmp.count + 4096U ? capVerts - tmp.count - 4096U : 0U;

                /* what does not fit is dropped (the shadows keep a reserve) */
                itemStart = tmp.count / 4U;
                for (q = 0; q < itm.count && q + 4U <= room; q += 4U) vbuf_push(&tmp, itm.v + q);
                itemQuads = q / 4U;
            }
            free(itm.v);
            em_buf_trans = NULL; em_buf_add = NULL;
            if (etr.count > 0U && tmp.count + etr.count + 4096U <= capVerts) {
                size_t q;

                transStart = tmp.count / 4U;
                for (q = 0; q < etr.count; q += 4U) vbuf_push(&tmp, etr.v + q);
                transQuads = etr.count / 4U;
            }
            free(etr.v);
            if (eadd.count > 0U && tmp.count + eadd.count + 4096U <= capVerts) {
                size_t q;

                addStart = tmp.count / 4U;
                for (q = 0; q < eadd.count; q += 4U) vbuf_push(&tmp, eadd.v + q);
                addQuads = eadd.count / 4U;
            }
            free(eadd.v);
            if (shd.count > 0U && tmp.count + shd.count <= capVerts) {
                size_t q;

                shadowStart = tmp.count / 4U;
                for (q = 0; q < shd.count; q += 4U) vbuf_push(&tmp, shd.v + q);
                shadowQuads = shd.count / 4U;
            }
            free(shd.v);
            if (tmp.count > capVerts) tmp.count = capVerts;
            if (tmp.count > 0U) memcpy(store, tmp.v, tmp.count * sizeof(HVertex));
            dyn = tmp;
            dyn.count = base;
            dyn.v = NULL;
            free(tmp.v);
        }
    }

    enc = [cb renderCommandEncoderWithDescriptor:pass];
    [enc setCullMode:MTLCullModeNone];
    [enc setViewport:(MTLViewport){0, 0, (double)w, (double)h, 0.0, 1.0}];
    /* sky: PowderSnow and lava fog hide it (LevelRenderer) */
    if (!skLavaNow) {
        [self skDrawSky:enc vp:vp fog:&skFog fogRgb:skFogRgb slot:slot camY:ey inWater:underwater];
    }

    [enc setVertexTexture:skLightTex[slot] atIndex:1];
    [enc setVertexBuffer:uniformRing offset:slot * 256U atIndex:1];
    [enc setFragmentBuffer:uniformRing offset:slot * 256U atIndex:1];
    [enc setFragmentTexture:atlasTexture atIndex:0];
    [enc setFragmentSamplerState:sampler atIndex:0];

    vis = malloc((drawList.count + 1U) * sizeof(VisibleSection));
    if (vis != NULL) {
        for (SectionGPU *s in drawList) {
            float cx = (float)(s->sx * 16 + 8) - (float)ex;
            float cy = (float)(s->sy * 16 + 8) - (float)ey;
            float cz = (float)(s->sz * 16 + 8) - (float)ez;
            int k, inside = 1;

            if (s->buffer == nil || s->removed) continue;
            for (k = 0; k < 6 && inside; k++) {
                if (planes[k][0] * cx + planes[k][1] * cy + planes[k][2] * cz + planes[k][3] < -14.0f) {
                    inside = 0;
                }
            }
            if (!inside) continue;
            vis[nvis].s = s;
            vis[nvis].d2 = cx * cx + cy * cy + cz * cz;
            nvis++;
        }
        qsort(vis, nvis, sizeof(VisibleSection), cmp_far_first);
    }
    /* solid and cut-out, near to far is fine for the depth test; reuse the far-first order backwards */
    for (int pass_i = 0; pass_i < 2; pass_i++) {
        size_t k;

        [enc setRenderPipelineState:pass_i == 0 ? psSolid : psCutout];
        [enc setDepthStencilState:dsWrite];
        /* the terrain pipelines cull back faces as the vanilla ones do (RenderPipelines default):
         * a zero-thickness model such as leaf_litter has an up and a down face on one plane */
        [enc setCullMode:MTLCullModeNone];
        for (k = nvis; k-- > 0;) {
            SectionGPU *s = vis[k].s;
            float org[4];

            if (s->quads[pass_i] == 0U) continue;
            org[0] = (float)((double)(s->sx * 16) - ex);
            org[1] = (float)((double)(s->sy * 16) - ey);
            org[2] = (float)((double)(s->sz * 16) - ez);
            org[3] = 0.0f;
            [enc setVertexBytes:org length:sizeof(org) atIndex:2];
            [enc setVertexBuffer:s->buffer offset:s->offset[pass_i] atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:s->quads[pass_i] * 6U
                indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
            vertices += (size_t)s->quads[pass_i] * 4U;
            draws++;
        }
        if (pass_i == 1 && itemQuads > 0U) {
            float org[4];

            [enc setCullMode:MTLCullModeNone];

            org[0] = (float)((double)camOrigin[0] - ex);
            org[1] = (float)((double)camOrigin[1] - ey);
            org[2] = (float)((double)camOrigin[2] - ez);
            org[3] = 0.0f;
            [enc setVertexBytes:org length:sizeof(org) atIndex:2];
            [enc setVertexBuffer:dynRing[slot] offset:itemStart * 4U * sizeof(HVertex) atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:itemQuads * 6U
                indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
            draws++;
        }
        {
            /* boxes and the outline are opaque; the player models have cut-out skin layers */
            size_t from = pass_i == 0 ? 0U : playerStart;
            size_t to = pass_i == 0 ? playerStart : dyn.count;

            if (to > from) {
                float org[4];

                [enc setCullMode:MTLCullModeNone];

                org[0] = (float)((double)camOrigin[0] - ex);
                org[1] = (float)((double)camOrigin[1] - ey);
                org[2] = (float)((double)camOrigin[2] - ez);
                org[3] = 0.0f;
                [enc setVertexBytes:org length:sizeof(org) atIndex:2];
                [enc setVertexBuffer:dynRing[slot] offset:from * sizeof(HVertex) atIndex:0];
                [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                    indexCount:(NSUInteger)((to - from) / 4U) * 6U indexType:MTLIndexTypeUInt32
                    indexBuffer:indexBuffer indexBufferOffset:0];
                draws++;
            }
        }
    }
    /* translucent: far to near, no depth writes */
    [enc setRenderPipelineState:psTranslucent];
    [enc setDepthStencilState:dsNoWrite];
    {
        size_t k;

        for (k = 0; k < nvis; k++) {
            SectionGPU *s = vis[k].s;
            float org[4];

            if (s->quads[HM_TRANSLUCENT] == 0U) continue;
            org[0] = (float)((double)(s->sx * 16) - ex);
            org[1] = (float)((double)(s->sy * 16) - ey);
            org[2] = (float)((double)(s->sz * 16) - ez);
            org[3] = 0.0f;
            [enc setVertexBytes:org length:sizeof(org) atIndex:2];
            [enc setVertexBuffer:s->buffer offset:s->offset[HM_TRANSLUCENT] atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                indexCount:s->quads[HM_TRANSLUCENT] * 6U indexType:MTLIndexTypeUInt32
                indexBuffer:indexBuffer indexBufferOffset:0];
            vertices += (size_t)s->quads[HM_TRANSLUCENT] * 4U;
            draws++;
        }
    }
    free(vis);
    if (shadowQuads > 0U) {
        /* EntityRenderer shadows: translucent, no depth write, over the terrain */
        float org[4];

        org[0] = (float)((double)camOrigin[0] - ex);
        org[1] = (float)((double)camOrigin[1] - ey);
        org[2] = (float)((double)camOrigin[2] - ez);
        org[3] = 0.0f;
        [enc setRenderPipelineState:psTranslucent];
        [enc setDepthStencilState:dsNoWrite];
        [enc setVertexBytes:org length:sizeof(org) atIndex:2];
        [enc setVertexBuffer:dynRing[slot] offset:shadowStart * 4U * sizeof(HVertex) atIndex:0];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:shadowQuads * 6U
            indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
        draws++;
    }
    if (transQuads > 0U || addQuads > 0U) {
        /* the translucent and additive layers of the entities (the swirl of the wither, the glow layers of the warden, beams) */
        float org[4];
        int pass2;

        org[0] = (float)((double)camOrigin[0] - ex);
        org[1] = (float)((double)camOrigin[1] - ey);
        org[2] = (float)((double)camOrigin[2] - ez);
        org[3] = 0.0f;
        [enc setDepthStencilState:dsNoWrite];
        [enc setVertexBytes:org length:sizeof(org) atIndex:2];
        for (pass2 = 0; pass2 < 2; pass2++) {
            size_t quads = pass2 == 0 ? transQuads : addQuads, start = pass2 == 0 ? transStart : addStart;

            if (quads == 0U) continue;
            [enc setRenderPipelineState:pass2 == 0 ? psTranslucent : psAdd];
            [enc setVertexBuffer:dynRing[slot] offset:start * 4U * sizeof(HVertex) atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:quads * 6U
                indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
            draws++;
        }
    }
    if (crumbleQuads > 0U) {
        float org[4];

        org[0] = (float)((double)camOrigin[0] - ex);
        org[1] = (float)((double)camOrigin[1] - ey);
        org[2] = (float)((double)camOrigin[2] - ez);
        org[3] = 0.0f;
        [enc setRenderPipelineState:psCrumble];
        [enc setDepthStencilState:dsNoWrite];
        [enc setVertexBytes:org length:sizeof(org) atIndex:2];
        [enc setVertexBuffer:dynRing[slot] offset:crumbleStart * 4U * sizeof(HVertex) atIndex:0];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:crumbleQuads * 6U
            indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
    }
    if (!skLavaNow) {
        [self skDrawClouds:enc vp:vp fog:&skFog ex:ex ey:ey ez:ez];
    }
    /* HUD: the 2D draw list over everything, then the crosshair with its inverting blend */
    {
        float m2d[16] = {2.0f / (float)w, 0, 0, 0, 0, -2.0f / (float)h, 0, 0, 0, 0, 0, 0, -1.0f, 1.0f, 0.5f, 1.0f};
        size_t nm = hudMain.n, nc = hudCross.n;
        const size_t mainBytes = HUD_BUFFER_SIZE * 2U / 3U;
        const size_t halfv = mainBytes / sizeof(HudVert);
        const size_t crossv = (HUD_BUFFER_SIZE / 3U) / sizeof(HudVert);
        uint8_t *dst = (uint8_t *)hudRing[slot].contents;

        if (nm > halfv) nm = halfv & ~(size_t)3U;
        if (nc > crossv) nc = crossv & ~(size_t)3U;
        if (nm > 0U) memcpy(dst, hudMain.v, nm * sizeof(HudVert));
        if (nc > 0U) memcpy(dst + mainBytes, hudCross.v, nc * sizeof(HudVert));
        [enc setDepthStencilState:dsNone];
        [enc setFragmentSamplerState:samplerUI atIndex:0];
        [enc setVertexBytes:m2d length:sizeof(m2d) atIndex:1];
        if (nm > 0U) {
            [enc setRenderPipelineState:psHud];
            [enc setVertexBuffer:hudRing[slot] offset:0 atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:(nm / 4U) * 6U
                indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
        }
        if (nc > 0U) {
            [enc setRenderPipelineState:psHudInvert];
            [enc setVertexBuffer:hudRing[slot] offset:mainBytes atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:(nc / 4U) * 6U
                indexType:MTLIndexTypeUInt32 indexBuffer:indexBuffer indexBufferOffset:0];
        }
    }
    [statsLock lock];
    statVertices = vertices;
    statSections = (int)sections.count;
    statDrawn = (int)nvis;
    statDraws = draws;
    statEntitiesDrawn = entsDrawn;
    [statsLock unlock];
    [enc endEncoding];
    if (drawable != nil) [cb presentDrawable:drawable];
}

/* The F3 screen: fills the lines of hf3_left/hf3_right; hud_build draws them in the HUD pass
 * (GUI pixels, orthographic, alpha blended, over the hotbar and the other screens). */
- (void)fillDebugLines:(HF3Lines *)left right:(HF3Lines *)right width:(NSUInteger)w
    height:(NSUInteger)h x:(double)fx y:(double)fy z:(double)fz
{
    HF3Info in;
    McWorld *world = mc_session_world(session);
    McBlockTarget bt;
    McEntityTarget et;
    McError err;
    int gui = hud_gui_scale((int)w, (int)h);
    int bx = (int)floor(fx), by = (int)floor(fy), bz = (int)floor(fz);
    int32_t sky = 0, blk = 0;
    double now = now_seconds();

    if (now - residentTime > 1.0 || residentMB == 0.0) {
        mach_task_basic_info_data_t info;
        mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;

        residentTime = now;
        if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &n) == KERN_SUCCESS) {
            residentMB = (double)info.resident_size / 1048576.0;
        }
    }
    memset(&in, 0, sizeof(in));
    in.fps = fpsShown;
    [statsLock lock];
    in.sectionsDrawn = statDrawn;
    in.sectionsMeshed = statSections;
    in.entitiesDrawn = statEntitiesDrawn;
    in.vertices = statVertices;
    in.draws = statDraws;
    in.haveFrameTimes = emaCpu > 0.0 && emaGpu > 0.0;
    in.cpuMs = emaCpu;
    in.gpuMs = emaGpu;
    [statsLock unlock];
    in.entitiesTotal = entityCount;
    in.x = fx; in.y = fy; in.z = fz;
    in.yaw = yaw; in.pitch = pitch;
    if (gotPosition && mc_world_light(world, bx, by, bz, &sky, &blk)) {
        in.haveLight = true;
        in.sky = (int)sky;
        in.block = (int)blk;
    }
    in.blocks = blocks;
    mc_error_clear(&err);
    if (gotPosition && mc_local_player_pick(mc_session_player(session), &bt, &err) && bt.hit) {
        int state = mc_world_get_block(world, bt.x, bt.y, bt.z);

        if (state >= 0) {
            in.haveBlock = true;
            in.blockX = bt.x; in.blockY = bt.y; in.blockZ = bt.z;
            in.blockState = state;
        }
    }
    mc_error_clear(&err);
    if (gotPosition && mc_local_player_pick_entity(mc_session_player(session), &et, &err) && et.hit) {
        in.haveEntity = true;
        in.entityId = et.entity_id;
        in.entityType = et.type_id;
    }
    in.gpu = device.name.UTF8String;
    in.cpu = cpuBrand;
    in.displayW = (int)w;
    in.displayH = (int)h;
    in.guiScale = gui;
    in.residentMB = residentMB;
    in.physicalMB = physicalMB;
    in.queued = atomic_load(&inflight) + (ncands - candCursor);
    hf3_left(left, &in);
    hf3_right(right, &in);
}

/* ---- HUD glue ---- */

/* Dev: injects an open_screen and a container_set_content as a server would, to
 * look at the container screens MEDIUM cannot open by itself (no block use). */
static int item_id_by_name(const char *name)
{
    int i;

    for (i = 1; i < 1658; i++) {
        const char *k = mc_item_key(i);

        if (k != NULL && strcmp(k, name) == 0) return i;
    }
    return 0;
}

- (void)injectFakeMenu
{
    static const struct { const char *name; int type, size; } menus[] = {
        {"chest", MC_MENU_GENERIC_9X3, 27}, {"bigchest", MC_MENU_GENERIC_9X6, 54},
        {"furnace", MC_MENU_FURNACE, 3}, {"crafting", MC_MENU_CRAFTING, 10},
        {"dispenser", MC_MENU_GENERIC_3X3, 9}, {"hopper", MC_MENU_HOPPER, 5}
    };
    McInventory *inv = mc_session_inventory(session);
    unsigned char buf[8192];
    size_t n = 0, k;
    int type = -1, size = 0, i;
    McError err;
    const char *title = "Chest";
    static const char *const fill[] = {"minecraft:diamond", "minecraft:iron_ingot", "minecraft:golden_apple",
        "minecraft:oak_log", "minecraft:redstone", "minecraft:bread"};

    for (k = 0; k < sizeof(menus) / sizeof(menus[0]); k++) {
        if (strcmp(menus[k].name, opt.fake_menu) == 0) { type = menus[k].type; size = menus[k].size; }
    }
    if (type < 0) return;
    mc_error_clear(&err);
    buf[n++] = 5;                    /* container id */
    buf[n++] = (unsigned char)type;
    buf[n++] = 8;                    /* nameless NBT string: the title */
    buf[n++] = 0;
    buf[n++] = (unsigned char)strlen(title);
    memcpy(buf + n, title, strlen(title));
    n += strlen(title);
    mc_inventory_apply_packet(inv, 60, buf, n, &err);
    n = 0;
    buf[n++] = 5;
    buf[n++] = 1;                    /* state id */
    buf[n++] = (unsigned char)(size + 36);
    for (i = 0; i < size + 36; i++) {
        const McItemStack *st = NULL;
        int id = 0, count = 0;

        if (i < size) {
            id = item_id_by_name(fill[i % 6]);
            count = (i % 3 == 0) ? 1 : 2 + i * 3;
            if (i % 4 == 3) id = 0;
        } else {
            int p = i - size;

            st = mc_inventory_item(inv, p < 27 ? 9 + p : p - 27);
            if (st != NULL && !mc_item_stack_is_empty(st)) { id = st->item_id; count = st->count; }
        }
        if (id == 0) { buf[n++] = 0; continue; }
        buf[n++] = (unsigned char)count;
        buf[n++] = (unsigned char)(id & 0x7F) | (id > 127 ? 0x80 : 0);
        if (id > 127) buf[n++] = (unsigned char)(id >> 7);
        buf[n++] = 0;
        buf[n++] = 0;
    }
    buf[n++] = 0;                    /* carried */
    mc_inventory_apply_packet(inv, 18, buf, n, &err);
}

- (void)closeScreen
{
    McError err;
    dragOn = NO; dragN = 0; pressActive = NO;
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;

    mc_error_clear(&err);
    if (inv != NULL) (void)mc_inventory_close(inv, NULL, NULL, &err);
    screenRequested = NO;
}

/* Opens and closes the cursor mode with the screens (the player keeps ticking). */
- (void)updateGui
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    McMenuInfo info;
    BOOL gui;

    if (inv == NULL) return;
    mc_inventory_menu(inv, &info);
    gui = screenRequested || hcScreen != HC_SCREEN_NONE || info.menu_type != MC_MENU_INVENTORY;
    if (gui == guiOpen) return;
    guiOpen = gui;
    if (window == nil) return;
    if (gui) {
        BOOL was = captured;

        [self releaseMouse];
        recapture = was;
        CGAssociateMouseAndMouseCursorPosition(true);
    } else if (recapture) {
        recapture = NO;
        [self captureMouse];
    }
}

- (void)buildHudWidth:(NSUInteger)w height:(NSUInteger)h
{
    HudFrame f;
    McInventory *inv;
    HF3Lines *f3Left = NULL, *f3Right = NULL;
    int i;

    if (session == NULL || mesher == NULL) return;
    inv = mc_session_inventory(session);
    memset(&f, 0, sizeof(f));
    f.w = (int)w; f.h = (int)h;
    f.mx = mouseX; f.my = mouseY;
    f.screen = screenRequested;
    f.show_hud = !opt.no_hud && gotPosition;
    f.chat = &hcView;
    f.cstate = session != NULL ? mc_session_state(session) : NULL;
    f.drag_slots = dragSlots; f.drag_n = dragOn ? dragN : 0; f.drag_type = dragType;
    f.tick = ticks;
    f.inv = inv;
    f.flags = curState.flags;
    mc_local_player_vitals(mc_session_player(session), &f.vit);
    f.attack_scale = mc_local_player_attack_strength(mc_session_player(session), 0.0f);
    {
        McEntityTarget iet;
        McEntityState ies;
        McError ierr;

        memset(&iet, 0, sizeof(iet));
        mc_error_clear(&ierr);
        if (f.attack_scale >= 1.0f && mc_local_player_attack_delay(mc_session_player(session)) > 5.0f &&
                mc_local_player_pick_entity(mc_session_player(session), &iet, &ierr) && iet.hit &&
                mc_world_entity_state(mc_session_world(session), iet.entity_id, &ies) && ies.alive && ies.health > 0.0f) {
            f.attack_full = 1;
        }
        mc_error_clear(&ierr);
    }
    f.draw_hands = f.show_hud && f.vit.game_mode != MC_GAME_MODE_SPECTATOR && pm.perspective == 0;
    if (showDebug) {
        McPlayerState pa = gotPosition ? prevState : curState, pb = curState;
        double pp = accumulator / 0.05;

        if (pp > 1.0) pp = 1.0;
        if (pp < 0.0) pp = 0.0;
        f3Left = calloc(1, sizeof(*f3Left));
        f3Right = calloc(1, sizeof(*f3Right));
        if (f3Left != NULL && f3Right != NULL) {
            [self fillDebugLines:f3Left right:f3Right width:w height:h
                x:pa.x + (pb.x - pa.x) * pp y:pa.y + (pb.y - pa.y) * pp z:pa.z + (pb.z - pa.z) * pp];
            f.f3_left = f3Left;
            f.f3_right = f3Right;
        }
    }
    if (f.draw_hands) {
        HHandIn *hi = &f.hand_in;
        const McItemStack *ms = mc_inventory_item(inv, mc_inventory_selected_slot(inv));
        const McItemStack *os = mc_inventory_item(inv, MC_INVENTORY_SLOT_OFFHAND);
        double part = accumulator / 0.05;
        float pt;
        int hand, dur, shield, xbow;

        if (part > 1.0) part = 1.0;
        if (part < 0.0) part = 0.0;
        pt = opt.has_tick ? opt.partial : (float)part;
        memset(hi, 0, sizeof(*hi));
        hi->right_main = !opt.left_handed;
        hi->partial = pt;
        hi->attack = hh_swing_value(&hands, pt);
        hi->attack_hand = hands.sw_hand;
        for (hand = 0; hand < 2; hand++) {
            const McItemStack *st = hand == 0 ? ms : os;

            f.hand_item[hand] = hands.vis[hand];
            hi->h[hand] = hands.h[hand];
            hi->oh[hand] = hands.oh[hand];
            hi->swap_scale[hand] = 1.0f;
            hi->sel[hand] = 1;
            (void)st;
            dur = 0; shield = 0; xbow = 0;
            (void)hh_classify_item(f.hand_item[hand] > 0 ? mc_item_key(f.hand_item[hand]) : NULL, 0, &dur, &shield, &xbow);
            hi->kind[hand] = f.hand_item[hand] <= 0 ? HK_EMPTY : (xbow ? HK_CROSSBOW : HK_ITEM);
            hi->shield[hand] = shield;
            hi->charge_dur[hand] = 25;
        }
        hi->view_x = pitch;
        hi->view_y = yaw;
        hi->x_bob = xBobO + (xBob - xBobO) * pt;
        hi->y_bob = yBobO + (yBob - yBobO) * pt;
        if (hands.use_on) {
            hi->using_item = 1;
            hi->use_hand = 0;
            hi->use_remaining = hands.use_remaining;
            hi->use_dur[0] = hands.use_dur;
            hi->anim[0] = hands.use_anim;
        }
        if (opt.has_tick) {
            /* a pinned frame: the swing, or the use animation of --use, at tick N + partial */
            hi->view_x = hi->x_bob = pitch;
            hi->view_y = hi->y_bob = yaw;
            hi->h[0] = hi->oh[0] = 1.0f;
            hi->attack = 0.0f;
            hi->using_item = 0;
            if (opt.use_pose != NULL) {
                static const struct { const char *n; int a, d; } poses[] = {
                    {"eat", HUA_EAT, 32}, {"drink", HUA_DRINK, 32}, {"bow", HUA_BOW, 72000},
                    {"block", HUA_BLOCK, 72000}, {"brush", HUA_BRUSH, 200}, {"trident", HUA_TRIDENT, 72000},
                    {"crossbow", HUA_CROSSBOW, 72000}
                };
                size_t k;

                for (k = 0; k < sizeof(poses) / sizeof(poses[0]); k++) {
                    if (strcmp(poses[k].n, opt.use_pose) == 0) {
                        hi->using_item = 1;
                        hi->use_hand = 0;
                        hi->use_dur[0] = poses[k].d;
                        hi->use_remaining = poses[k].d - (int)opt.tick;
                        hi->anim[0] = poses[k].a;
                    }
                }
            } else {
                float a0 = (float)opt.tick / 6.0f, a1 = (float)(opt.tick + 1) / 6.0f;

                if (a0 > 1.0f) a0 = 1.0f;
                if (a1 > 1.0f) a1 = 1.0f;
                hi->attack = a0 + opt.partial * (a1 - a0);
                hi->attack_hand = 0;
            }
        }
        {
            McWorld *hw = mc_session_world(session);
            int32_t sky = 15, blk = 0;
            float l, v, g;

            if (hw != NULL) {
                (void)mc_world_light(hw, (int32_t)floor(curState.x), (int32_t)floor(curState.y + 1.62),
                    (int32_t)floor(curState.z), &sky, &blk);
            }
            l = (float)(sky > blk ? sky : blk) / 15.0f;
            v = l / (4.0f - 3.0f * l);
            g = 1.0f - powf(1.0f - v, 4.0f);
            f.hand_view.light = v + 0.5f * (g - v);
            /* the lightmap colour of the sky region replaces the curve and the warm tint */
            [self skLightRgb:(int)sky block:(int)blk out:f.hand_view.rgb];
            f.hand_view.has_rgb = 1;
            f.hand_view.light = 1.0f;
            f.hand_view.warm = (float)(blk - sky) / 15.0f * 2.0f;
            if (f.hand_view.warm < 0.0f) f.hand_view.warm = 0.0f;
            if (f.hand_view.warm > 1.0f) f.hand_view.warm = 1.0f;
        }
        hh_light_dirs(yaw, pitch, f.hand_view.dir);
        f.hand_view.skin = "steve";
        f.hand_view.slim = 0;
        if (opt.skin != NULL) {
            static char skinName[64];
            char *colon;

            snprintf(skinName, sizeof(skinName), "%s", opt.skin);
            colon = strchr(skinName, ':');
            if (colon != NULL) { *colon = '\0'; f.hand_view.slim = 1; }
            f.hand_view.skin = skinName;
        }
    }
    {
        static PmPreview pvCtx;

        pvCtx.pm = &pm; pvCtx.mesher = mesher;
        f.preview = pm_preview; f.preview_ctx = &pvCtx;
    }
    if (pthread_mutex_trylock(&mesher->lock) != 0) { free(f3Left); free(f3Right); return; }
    [self hcPrepareWidth:w height:h];
    if (!crumbleReady) {
        for (i = 0; i < 10; i++) {
            char name[64];
            int layer;

            snprintf(name, sizeof(name), "block/destroy_stage_%d", i);
            hm_sprite(mesher, name, &crumbleUV[i][0], &crumbleUV[i][1], &crumbleUV[i][2],
                &crumbleUV[i][3], &layer);
        }
        crumbleReady = YES;
    }
    if (!shadowReady) {
        int layer;

        shadowReady = hm_sprite(mesher, "misc/shadow", &shadowUV[0], &shadowUV[1], &shadowUV[2], &shadowUV[3], &layer) != 0;
    }
    hudMain.n = 0;
    hudCross.n = 0;
    hud_build(mesher, &hudMain, &hudCross, &f, &hudRes);
    pthread_mutex_unlock(&mesher->lock);
    hc_tab_free(&hcTab);
    free(f3Left);
    free(f3Right);
}

/* ---- chat, pause menu and player list (the HUD CHAT region) ---- */

/* The clientbound packets that carry text components, taken here to keep their styles
 * (MEDIUM only keeps the plain text): system_chat (a chat line, or the action bar with
 * overlay set), action_bar and the player list header and footer. */
- (void)hcPacket:(int32_t)pid payload:(const unsigned char *)p size:(size_t)n
{
    HcText t;
    size_t used = 0;

    if (pid != HC_PKT_SYSTEM_CHAT && pid != HC_PKT_ACTION_BAR && pid != HC_PKT_PLAYERLIST_HEADER) return;
    if (mesher == NULL) return;
    hud_mesher = mesher;
    if (pid == HC_PKT_PLAYERLIST_HEADER) {
        hc_text_free(&hcHeader);
        hc_text_free(&hcFooter);
        if (hc_component_decode(p, n, &hcHeader, &used) && used < n) {
            (void)hc_component_decode(p + used, n - used, &hcFooter, NULL);
        }
        return;
    }
    if (!hc_component_decode(p, n, &t, &used)) return;
    if (pid == HC_PKT_ACTION_BAR || (used < n && p[used] != 0)) {
        hc_text_free(&hcOverlay);
        hcOverlay = t;
        hcOverlayTick = ticks;
        return;
    }
    if (hcSysN == 64) {
        hc_text_free(&hcSysQ[0]);
        memmove(&hcSysQ[0], &hcSysQ[1], 63U * sizeof(HcText));
        hcSysN--;
    }
    hcSysQ[hcSysN++] = t;
}

/* Takes the chat lines MEDIUM has stored since the last frame, oldest first. A system line
 * uses the styled text of its packet when there is one. */
- (void)hcPoll
{
    McClientState *st = session != NULL ? mc_session_state(session) : NULL;
    size_t count, i;

    if (st == NULL) return;
    count = mc_client_state_chat_count(st);
    for (;;) {
        McChatLine best, l;
        int have = 0;
        HcText text;

        memset(&best, 0, sizeof(best));
        for (i = 0; i < count; i++) {
            if (!mc_client_state_chat_line(st, i, &l) || l.serial < hcChat.serial) continue;
            if (!have || l.serial < best.serial) { best = l; have = 1; }
        }
        if (!have) break;
        if (best.kind == MC_CHAT_LINE_SYSTEM && hcSysN > 0) {
            text = hcSysQ[0];
            memmove(&hcSysQ[0], &hcSysQ[1], (size_t)(hcSysN - 1) * sizeof(HcText));
            hcSysN--;
        } else {
            hc_text_plain_set(&text, best.text, hc_style_none());
        }
        hc_chat_add(&hcChat, &text, (int)ticks, hcScreen == HC_SCREEN_CHAT);
        hc_text_free(&text);
        hcChat.serial = best.serial + 1U;
    }
}

- (void)hcOpenChat:(const char *)initial
{
    hcScreen = HC_SCREEN_CHAT;
    hc_ui_open(&hcUi, &hcChat, initial);
    hcFocusTime = now_seconds();
}

/* Closes the chat or pause screen: the mouse is grabbed again as MouseHandler.grabMouse does. */
- (void)hcClose
{
    hcScreen = HC_SCREEN_NONE;
    hcChat.scroll = 0;
    hcChat.new_since_scroll = 0;
    recapture = YES;
}

- (void)hcSend:(const char *)text
{
    char err[256];

    err[0] = '\0';
    if (session == NULL || !mc_session_send_chat(session, text, err, sizeof(err))) {
        fprintf(stderr, "render: chat not sent: %s\n", err);
    }
}

/* A chat screen key (already decoded): edits the box, or sends and closes on Enter. */
- (void)hcApplyKey:(int)key shift:(BOOL)shift word:(BOOL)word
{
    char sendbuf[4 * HC_EDIT_MAX + 4], clip[4 * HC_EDIT_MAX + 4];
    int act = hc_chat_key(&hcUi, &hcChat, key, shift, word, sendbuf, sizeof(sendbuf), clip, sizeof(clip));

    if (clip[0] != '\0') {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];

        [pb clearContents];
        [pb setString:[NSString stringWithUTF8String:clip] forType:NSPasteboardTypeString];
    }
    if (act == HC_ACT_CLOSE) {
        if (sendbuf[0] != '\0') [self hcSend:sendbuf];
        [self hcClose];
    }
}

/* Keys while the chat or pause screen is open (ChatScreen.keyPressed, EditBox typing). */
- (void)hcKey:(NSEvent *)e
{
    NSEventModifierFlags m = e.modifierFlags;
    BOOL cmd = (m & NSEventModifierFlagCommand) != 0, shift = (m & NSEventModifierFlagShift) != 0;
    BOOL word = (m & (NSEventModifierFlagOption | NSEventModifierFlagControl | NSEventModifierFlagCommand)) != 0;
    int key = HC_K_NONE;
    NSString *chars;

    if (hcScreen == HC_SCREEN_PAUSE) {
        if (e.keyCode == 53 && !e.isARepeat) [self hcClose];
        return;
    }
    switch (e.keyCode) {
    case 123: key = HC_K_LEFT; break;
    case 124: key = HC_K_RIGHT; break;
    case 125: key = HC_K_DOWN; break;
    case 126: key = HC_K_UP; break;
    case 115: key = HC_K_HOME; break;
    case 119: key = HC_K_END; break;
    case 51: key = HC_K_BACKSPACE; break;
    case 117: key = HC_K_DELETE; break;
    case 36: case 76: key = HC_K_ENTER; break;
    case 116: key = HC_K_PGUP; break;
    case 121: key = HC_K_PGDN; break;
    case 53: key = HC_K_ESC; break;
    default: break;
    }
    chars = e.charactersIgnoringModifiers.lowercaseString;
    if (key == HC_K_NONE && cmd && chars.length == 1) {
        unichar c = [chars characterAtIndex:0];

        if (c == 'a') key = HC_K_SELECT_ALL;
        else if (c == 'c') key = HC_K_COPY;
        else if (c == 'x') key = HC_K_CUT;
        else if (c == 'v') {
            NSString *s = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];

            if (s != nil) hc_edit_insert(&hcUi.edit, s.UTF8String);
            return;
        }
    }
    if (key != HC_K_NONE) {
        [self hcApplyKey:key shift:shift word:word];
        return;
    }
    if (cmd || (m & NSEventModifierFlagControl) != 0) return;
    chars = e.characters;
    if (chars.length > 0) {
        unichar c0 = [chars characterAtIndex:0];

        if (c0 >= 0xF700 && c0 <= 0xF8FF) return;    /* function keys */
        hc_edit_insert(&hcUi.edit, chars.UTF8String);
    }
}

/* A click on the pause menu (the buttons that are active). */
- (void)hcClick
{
    HcButton b[HC_PAUSE_BUTTONS];
    int n, hit, i;

    if (hcScreen != HC_SCREEN_PAUSE || hudRes.scale <= 0) return;
    n = hc_pause_layout(hudRes.gw, hudRes.gh, b);
    hit = hc_pause_hit(b, n, mouseX / (float)hudRes.scale, mouseY / (float)hudRes.scale);
    for (i = 0; i < n; i++) {
        if (b[i].id != hit || !b[i].active) continue;
        if (hit == HC_BTN_BACK) [self hcClose];
        else if (hit == HC_BTN_DISCONNECT) {
            disconnected = 1;
            snprintf(disconnectReason, sizeof(disconnectReason), "disconnected from the pause menu");
        }
    }
}

/* The mouse wheel in the chat screen: 7 lines per notch (ChatScreen.mouseScrolled). */
- (void)hcScroll:(float)dy
{
    int steps;

    if (dy > 1.0f) dy = 1.0f;
    if (dy < -1.0f) dy = -1.0f;
    hcScrollAcc += dy * 7.0f;
    steps = (int)hcScrollAcc;
    if (steps == 0) return;
    hcScrollAcc -= (float)steps;
    hc_chat_scroll(&hcChat, steps, hc_lines_per_page(1));
}

/* Fills the view the HUD draws (under the mesher lock: language and font come from the atlas). */
- (void)hcPrepareWidth:(NSUInteger)w height:(NSUInteger)h
{
    int scale = hud_gui_scale((int)w, (int)h);
    float part = (float)(accumulator / 0.05);

    hud_mesher = mesher;
    [self hcPoll];
    if (part > 1.0f) part = 1.0f;
    if (part < 0.0f) part = 0.0f;
    memset(&hcView, 0, sizeof(hcView));
    hcView.screen = hcScreen;
    hcView.chat = &hcChat;
    hcView.edit = &hcUi.edit;
    hcView.tick = (int)ticks;
    hcView.blink = window == nil || ((long)((now_seconds() - hcFocusTime) * 1000.0) / 300) % 2 == 0;
    if (hcOverlay.len > 0) {
        float left = 60.0f - (float)(ticks - hcOverlayTick) - part;

        if (left > 0.0f) { hcView.overlay = &hcOverlay; hcView.overlay_left = left; }
    }
    hcView.mx = mouseX / (float)scale;
    hcView.my = mouseY / (float)scale;
    if (keys[48] && !guiOpen && hcScreen == HC_SCREEN_NONE) {
        hc_tab_collect(mc_session_state(session), &hcTab);
        hcView.tab = &hcTab;
        hcView.tab_header = &hcHeader;
        hcView.tab_footer = &hcFooter;
    }
}

- (void)selectHotbar:(int)slot
{
    McError err;
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;

    if (inv == NULL || slot < 0 || slot > 8) return;
    mc_error_clear(&err);
    (void)mc_inventory_select_hotbar(inv, slot, &err);
}

- (void)scroll:(float)dy
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    int steps, cur;

    if (hcScreen == HC_SCREEN_CHAT) { [self hcScroll:dy]; return; }
    if (inv == NULL || guiOpen || hcScreen != HC_SCREEN_NONE) return;
    scrollAcc += dy;
    steps = (int)scrollAcc;
    if (steps == 0) return;
    scrollAcc -= (float)steps;
    cur = mc_inventory_selected_slot(inv);
    /* Inventory.swapPaint: scrolling up selects the previous slot */
    cur = ((cur - steps) % 9 + 9) % 9;
    [self selectHotbar:cur];
}

/* AbstractContainerScreen.mouseClicked. With nothing carried the click is sent at once; with a stack carried
 * a quick craft starts (the slots join in mouseDragged) and the click is decided on release. */
- (void)guiClick:(int)button shift:(BOOL)shift
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    const McItemStack *carried;
    double now = now_seconds();
    int hit;

    if (inv == NULL || !hudRes.screen_active || !hudRes.layout.valid) return;
    hit = hud_screen_hit(&hudRes.layout, mouseX / (float)hudRes.scale, mouseY / (float)hudRes.scale);
    if (hit == -1) return;
    carried = mc_inventory_carried(inv);
    dragDouble = lastClickSlot == hit && lastClickButton == button && now - lastClickTime < 0.25;   /* DOUBLE_CLICK_THRESHOLD_MS */
    dragSkip = NO;
    pressActive = YES;
    lastClickTime = now;
    lastClickButton = button;
    lastClickSlot = hit;
    if (button > 1 || dragOn) return;
    if (carried == NULL || mc_item_stack_is_empty(carried)) {
        [self guiSend:hit button:button shift:shift];
        dragSkip = YES;
    } else {
        dragOn = YES; dragButton = button; dragN = 0;
        dragType = button == 0 ? 0 : 1;      /* left spreads evenly, right places one in each */
    }
}

- (void)guiSend:(int)hit button:(int)button shift:(BOOL)shift
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    McError err;
    int input = MC_CONTAINER_INPUT_PICKUP;

    if (inv == NULL) return;
    mc_error_clear(&err);
    if (hit >= 0 && shift) input = MC_CONTAINER_INPUT_QUICK_MOVE;
    if (!mc_inventory_click(inv, hudRes.container_id, hit, button, input, NULL, NULL, &err)) {
        fprintf(stderr, "render: click refused (error %d)\n", (int)err.code);
    }
}

/* AbstractContainerScreen.mouseDragged + shouldAddSlotToQuickCraft: the slot under the cursor joins the quick
 * craft when the carried stack can still be split and the slot is empty or holds the same item. */
- (void)guiDrag
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    const McItemStack *carried, *st;
    int hit, i;

    if (!dragOn || inv == NULL || !hudRes.layout.valid) return;
    carried = mc_inventory_carried(inv);
    if (carried == NULL || mc_item_stack_is_empty(carried)) return;
    hit = hud_screen_hit(&hudRes.layout, mouseX / (float)hudRes.scale, mouseY / (float)hudRes.scale);
    if (hit < 0 || dragN >= 96 || carried->count <= dragN) return;
    for (i = 0; i < dragN; i++) if (dragSlots[i] == hit) return;
    /* the slots that take no dragged items: result slots and the armor slots */
    if (hudRes.layout.menu_type == MC_MENU_INVENTORY && (hit == 0 || (hit >= 5 && hit <= 8))) return;
    st = mc_inventory_slot(inv, hudRes.container_id, hit);
    if (st != NULL && !mc_item_stack_is_empty(st) && !mc_item_stack_same_item_same_components(carried, st)) return;
    dragSlots[dragN++] = hit;
}

/* AbstractContainerScreen.mouseReleased: the double click gathers (PICKUP_ALL); a quick craft sends START, one
 * CONTINUE per slot and END; otherwise the carried stack is clicked into the slot. */
- (void)guiRelease:(int)button shift:(BOOL)shift
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    McError err;
    const McItemStack *carried;
    int type, i, hit;

    if (!pressActive) return;
    pressActive = NO;
    if (inv == NULL || !hudRes.layout.valid) { dragOn = NO; return; }
    hit = hud_screen_hit(&hudRes.layout, mouseX / (float)hudRes.scale, mouseY / (float)hudRes.scale);
    carried = mc_inventory_carried(inv);
    mc_error_clear(&err);
    if (dragDouble && hit >= 0 && button == 0 && !shift) {
        (void)mc_inventory_click(inv, hudRes.container_id, hit, 0, MC_CONTAINER_INPUT_PICKUP_ALL, NULL, NULL, &err);
        dragDouble = NO; dragOn = NO; dragN = 0;
        return;
    }
    if (dragOn && dragButton != button) { dragOn = NO; dragN = 0; dragSkip = YES; return; }
    if (dragSkip) { dragSkip = NO; dragOn = NO; return; }
    if (dragOn && dragN > 0) {
        type = dragType;
        (void)mc_inventory_click(inv, hudRes.container_id, MC_SLOT_CLICKED_OUTSIDE, 0 | (type << 2),
            MC_CONTAINER_INPUT_QUICK_CRAFT, NULL, NULL, &err);
        for (i = 0; i < dragN; i++) {
            (void)mc_inventory_click(inv, hudRes.container_id, dragSlots[i], 1 | (type << 2),
                MC_CONTAINER_INPUT_QUICK_CRAFT, NULL, NULL, &err);
        }
        (void)mc_inventory_click(inv, hudRes.container_id, MC_SLOT_CLICKED_OUTSIDE, 2 | (type << 2),
            MC_CONTAINER_INPUT_QUICK_CRAFT, NULL, NULL, &err);
    } else if (carried != NULL && !mc_item_stack_is_empty(carried) && hit != -1) {
        [self guiSend:hit button:button shift:shift];
    }
    dragOn = NO; dragN = 0;
}

- (void)guiKey:(NSEvent *)e
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    McError err;
    int hit = -1, k;
    static const int digit[9] = {18, 19, 20, 21, 23, 22, 26, 28, 25};

    if (inv == NULL || e.isARepeat) return;
    if (e.keyCode == 53 || e.keyCode == 14) { [self closeScreen]; return; }
    if (hudRes.layout.valid) {
        hit = hud_screen_hit(&hudRes.layout, mouseX / (float)hudRes.scale, mouseY / (float)hudRes.scale);
    }
    if (hit < 0) return;
    mc_error_clear(&err);
    for (k = 0; k < 9; k++) {
        if (e.keyCode == digit[k]) {
            (void)mc_inventory_click(inv, hudRes.container_id, hit, k, MC_CONTAINER_INPUT_SWAP, NULL, NULL, &err);
            return;
        }
    }
    if (e.keyCode == 3) {
        (void)mc_inventory_click(inv, hudRes.container_id, hit, MC_SWAP_BUTTON_OFFHAND,
            MC_CONTAINER_INPUT_SWAP, NULL, NULL, &err);
    } else if (e.keyCode == 12) {
        BOOL ctrl = (e.modifierFlags & NSEventModifierFlagControl) != 0;

        (void)mc_inventory_click(inv, hudRes.container_id, hit, ctrl ? 1 : 0, MC_CONTAINER_INPUT_THROW,
            NULL, NULL, &err);
    }
}

/* The hand keys with no screen open (Minecraft.handleKeybinds). */
- (void)playKey:(NSEvent *)e
{
    McInventory *inv = session != NULL ? mc_session_inventory(session) : NULL;
    McError err;
    int k;
    static const int digit[9] = {18, 19, 20, 21, 23, 22, 26, 28, 25};

    if (inv == NULL || e.isARepeat) return;
    mc_error_clear(&err);
    for (k = 0; k < 9; k++) if (e.keyCode == digit[k]) { [self selectHotbar:k]; return; }
    if (e.keyCode == 14) { screenRequested = YES; return; }
    if (!captured) return;
    if (e.keyCode == 12) {
        (void)mc_inventory_drop(inv, (e.modifierFlags & NSEventModifierFlagControl) != 0, NULL, NULL, &err);
    } else if (e.keyCode == 3) {
        (void)mc_inventory_swap_offhand(inv, NULL, NULL, &err);
    }
}

/* One frame: game step, section scheduling, GPU work. Returns the encoded
 * command buffer (not yet committed). */
- (id<MTLCommandBuffer>)frameWithPass:(MTLRenderPassDescriptor *)pass width:(NSUInteger)w
    height:(NSUInteger)h drawable:(id<MTLDrawable>)drawable
{
    id<MTLCommandBuffer> cb;
    double cpu0;
    int ccx, ccz;

    dispatch_semaphore_wait(inflightSemaphore, DISPATCH_TIME_FOREVER);
    cpu0 = now_seconds();
    lastFrameTime = cpu0;
    fpsFrames++;
    if (cpu0 - fpsWindowStart >= 0.5) {
        if (fpsWindowStart > 0.0) fpsShown = (int)((double)fpsFrames / (cpu0 - fpsWindowStart) + 0.5);
        fpsWindowStart = cpu0;
        fpsFrames = 0;
    }
    frameSlot = (frameSlot + 1) % FRAMES_IN_FLIGHT;
    [self pumpGame];
    [self skFrame];
    [self watchLight];
    ccx = (int)floor(curState.x / 16.0);
    ccz = (int)floor(curState.z / 16.0);
    if (ccx != lastChunkX || ccz != lastChunkZ) { needScan = YES; lastChunkX = ccx; lastChunkZ = ccz; }
    if (gotPosition) {
        if (--scanCountdown <= 0 && (needScan || scanCountdown < -30)) {
            [self scanSections];
            scanCountdown = needScan ? 3 : 3;
        }
        [self dispatchSnapshots];
    }
    if (opt.fake_menu != NULL && gotPosition && ticks > 60 && !fakeDone) {
        fakeDone = YES;
        [self injectFakeMenu];
    }
    if (opt.chat_enter && hcScreen == HC_SCREEN_CHAT && gotPosition && ticks > 40) [self hcApplyKey:HC_K_ENTER shift:NO word:NO];
    if (hcSendDone < opt.nsend && gotPosition && ticks > 30 + 10 * hcSendDone) {
        [self hcSend:opt.send[hcSendDone]];
        hcSendDone++;
    }
    if (opt.hotbar >= 1 && opt.hotbar <= 9 && gotPosition && !hotbarApplied) {
        [self selectHotbar:opt.hotbar - 1];
        hotbarApplied = YES;
    }
    [self updateGui];
    [self buildHudWidth:w height:h];
    cb = [queue commandBuffer];
    [self uploadAtlas:cb];
    [self uploadAnimations:cb];
    [self installResults];
    [self renderToPass:pass width:w height:h drawable:drawable commandBuffer:cb];
    {
        dispatch_semaphore_t sem = inflightSemaphore;

        [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
            double gpu = (done.GPUEndTime - done.GPUStartTime) * 1000.0;

            [self->statsLock lock];
            samples_add(&self->gpuSamples, gpu);
            self->emaGpu = self->emaGpu > 0.0 ? self->emaGpu * 0.9 + gpu * 0.1 : gpu;
            [self->statsLock unlock];
            dispatch_semaphore_signal(sem);
        }];
    }
    [statsLock lock];
    {
        double cpu = (now_seconds() - cpu0) * 1000.0;

        samples_add(&cpuSamples, cpu);
        emaCpu = emaCpu > 0.0 ? emaCpu * 0.9 + cpu * 0.1 : cpu;
    }
    statFrames++;
    [statsLock unlock];
    if (opt.stats && opt.screenshot != NULL && now_seconds() - statsStart >= 1.0) [self printStats];
    return cb;
}

- (void)printSummary:(long)frames elapsed:(double)elapsed
{
    double ca, cp, ga, gp, ma, mp, sa, sp;

    [statsLock lock];
    samples_report(&cpuSamples, &ca, &cp);
    samples_report(&gpuSamples, &ga, &gp);
    samples_report(&meshAll, &ma, &mp);
    samples_report(&snapAll, &sa, &sp);
    fprintf(stderr,
        "summary: distance %d | %ld frames in %.3f s = %.1f fps | cpu %.3f avg %.3f p95 ms | "
        "gpu %.3f avg %.3f p95 ms | mesh %.2f avg %.2f p95 ms/section over %d sections (worker thread) | "
        "snapshot %.3f avg %.3f p95 ms (render thread) | sections %d (%d visible, %d draws) | "
        "%zu vertices drawn (%.2f MB of 16 byte vertices)\n",
        opt.distance, frames, elapsed, (double)frames / elapsed, ca, cp, ga, gp, ma, mp, meshAll.n,
        sa, sp, statSections, statDrawn, statDraws, statVertices,
        (double)statVertices * (double)sizeof(HVertex) / 1048576.0);
    [statsLock unlock];
    fflush(stderr);
}

- (void)printStats
{
    double ca, cp, ga, gp, ma, mp, sa, sp;
    long frames;
    size_t vertices;
    int secs, drawn, draws;

    [statsLock lock];
    samples_report(&cpuSamples, &ca, &cp);
    samples_report(&gpuSamples, &ga, &gp);
    samples_report(&meshSamples, &ma, &mp);
    samples_report(&snapSamples, &sa, &sp);
    frames = statFrames;
    vertices = statVertices;
    secs = statSections;
    drawn = statDrawn;
    draws = statDraws;
    cpuSamples.n = gpuSamples.n = meshSamples.n = snapSamples.n = 0;
    statFrames = 0;
    [statsLock unlock];
    fprintf(stderr,
        "stats: %ld frames/s | cpu %.2f avg %.2f p95 ms | gpu %.2f avg %.2f p95 ms | "
        "mesh %.2f avg %.2f p95 ms/section (worker) | snapshot %.2f avg %.2f p95 ms (main) | "
        "sections %d (%d drawn, %d draws) | %zu vertices (%.1f MB) | queue %d\n",
        frames, ca, cp, ga, gp, ma, mp, sa, sp, secs, drawn, draws, vertices,
        (double)vertices * (double)sizeof(HVertex) / 1048576.0,
        atomic_load(&inflight) + (ncands - candCursor));
    fflush(stderr);
    statsStart = now_seconds();
}

/* ---- offscreen screenshot ---- */

- (int)runScreenshot
{
    NSUInteger w = (NSUInteger)opt.width, h = (NSUInteger)opt.height;
    MTLTextureDescriptor *cd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:colorFormat
        width:w height:h mipmapped:NO];
    MTLTextureDescriptor *dd = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:w height:h
        mipmapped:NO];
    id<MTLTexture> color, depth;
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    double runStart = now_seconds();
    double deadline = now_seconds() + 90.0 + (double)opt.wait, settled = 0.0;
    int rendered = 0;
    uint8_t *pixels;
    size_t i;
    int rc;

    cd.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    cd.storageMode = MTLStorageModeShared;
    dd.usage = MTLTextureUsageRenderTarget;
    dd.storageMode = MTLStorageModePrivate;
    color = [device newTextureWithDescriptor:cd];
    depth = [device newTextureWithDescriptor:dd];
    pass.colorAttachments[0].texture = color;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.753, 0.847, 1.0, 1.0);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.depthAttachment.texture = depth;
    pass.depthAttachment.loadAction = MTLLoadActionClear;
    pass.depthAttachment.clearDepth = 0.0;
    pass.depthAttachment.storeAction = MTLStoreActionDontCare;
    double measureStart = 0.0;
    BOOL measuring = NO;
    id<MTLCommandBuffer> lastCb = nil;

    for (;;) {
        id<MTLCommandBuffer> cb;
        int pending;

        @autoreleasepool {
            if (disconnected) {
                fprintf(stderr, "render: %s\n", disconnectReason);
                return 1;
            }
            if (now_seconds() > deadline) {
                fprintf(stderr, "render: no scene after 90 s (joined %d, position %d, sections %lu)\n",
                    joined, gotPosition, (unsigned long)sections.count);
                return 1;
            }
            cb = [self frameWithPass:pass width:w height:h drawable:nil];
            [cb commit];
            lastCb = cb;
            if (measuring && opt.record != NULL) {
                /* dev: every frame is read back and written, the yaw turning by --record-step */
                uint8_t *fp = malloc(w * h * 4U);
                char rpath[1200];
                size_t pi;

                [cb waitUntilCompleted];
                if (fp == NULL) return 1;
                [color getBytes:fp bytesPerRow:w * 4U fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
                for (pi = 0; pi < w * h; pi++) {
                    uint8_t t = fp[pi * 4U];

                    fp[pi * 4U] = fp[pi * 4U + 2U];
                    fp[pi * 4U + 2U] = t;
                    fp[pi * 4U + 3U] = 255;
                }
                snprintf(rpath, sizeof(rpath), "%s%03d.png", opt.record, rendered);
                (void)hpng_write(rpath, fp, (int)w, (int)h);
                free(fp);
                rendered++;
                yaw += opt.record_step;
                recordOffset[0] += (double)opt.record_dx;
                recordOffset[1] += (double)opt.record_dz;
                if (rendered >= (opt.record_count > 0 ? opt.record_count : opt.frames)) break;
                continue;
            }
            if (measuring) {
                /* pipelined, as the window runs: the semaphore bounds the frames in flight */
                rendered++;
                if (rendered >= opt.frames) break;
                continue;
            }
            [cb waitUntilCompleted];
            pending = atomic_load(&inflight) + (ncands - candCursor) + (int)held.count;
            [resultLock lock];
            pending += (int)results.count;
            [resultLock unlock];
            if (gotPosition && pending == 0 && ticks > 40 && now_seconds() - runStart >= (double)opt.wait) {
                if (settled == 0.0) settled = now_seconds();
            } else {
                settled = 0.0;
            }
            if (settled != 0.0 && now_seconds() - settled > 0.5) {
                /* the scene is meshed: measure the next N frames */
                [statsLock lock];
                cpuSamples.n = gpuSamples.n = 0;
                [statsLock unlock];
                measuring = YES;
                measureStart = now_seconds();
                rendered = 0;
            }
            usleep(settled != 0.0 ? 20000 : 5000);
        }
    }
    [lastCb waitUntilCompleted];
    {
        double elapsed = now_seconds() - measureStart;

        usleep(100000);   /* completion handlers record the last GPU times */
        if (opt.stats) [self printSummary:rendered elapsed:elapsed];
    }
    pixels = malloc(w * h * 4U);
    if (pixels == NULL) return 1;
    [color getBytes:pixels bytesPerRow:w * 4U fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
    for (i = 0; i < w * h; i++) {
        uint8_t t = pixels[i * 4U];

        pixels[i * 4U] = pixels[i * 4U + 2U];   /* BGRA -> RGBA */
        pixels[i * 4U + 2U] = t;
        pixels[i * 4U + 3U] = 255;
    }
    rc = hpng_write(opt.screenshot, pixels, (int)w, (int)h);
    free(pixels);
    if (rc != 0) {
        fprintf(stderr, "render: cannot write %s\n", opt.screenshot);
        return 1;
    }
    {
        McPlayerVitals vv;

        mc_local_player_vitals(mc_session_player(session), &vv);
        McBreakState bsd;
        McBlockTarget tg;
        McError er;

        memset(&bsd, 0, sizeof(bsd));
        memset(&tg, 0, sizeof(tg));
        mc_error_clear(&er);
        (void)mc_inventory_break_state(mc_session_inventory(session), &bsd);
        (void)mc_local_player_pick(mc_session_player(session), &tg, &er);
        fprintf(stderr, "render: break destroying %d at %d %d %d progress %.3f; target hit %d at %d %d %d face %d\n",
            bsd.destroying, bsd.x, bsd.y, bsd.z, (double)bsd.progress, tg.hit, tg.x, tg.y, tg.z, tg.face);
        fprintf(stderr, "render: vitals health %.1f/%.1f absorption %.1f food %d sat %.1f air %d xp %d lvl %d %.2f game mode %d effects %#x\n",
            (double)vv.health, (double)vv.max_health, (double)vv.absorption, vv.food, (double)vv.saturation,
            vv.air_supply, vv.xp_total, vv.xp_level, (double)vv.xp_progress, vv.game_mode, vv.effects);
    }
    fprintf(stderr, "render: wrote %s (%lux%lu, %d frames, %lu sections, player %.2f %.2f %.2f yaw %.1f pitch %.1f)\n",
        opt.screenshot, (unsigned long)w, (unsigned long)h, rendered, (unsigned long)sections.count,
        curState.x, curState.y, curState.z, (double)yaw, (double)pitch);
    return 0;
}

/* ---- block audit of the loaded world ---- */

/* Waits for the chunks around the player to arrive (the count of loaded columns
 * stops changing), then audits every distinct block state they hold and writes the
 * report to opt.audit. The exit code is 0 when no state has a problem. */
- (int)runAudit
{
    McWorld *world;
    double deadline = now_seconds() + 90.0, stable = 0.0;
    int last = -1, R = opt.distance, n, rc, i;
    int *list = NULL;
    long *counts = NULL;
    HAuditRow *rows;
    FILE *f;

    for (;;) {
        int ccx, ccz, loaded = 0, x, z;

        [self pumpGame];
        if (disconnected) {
            fprintf(stderr, "audit: %s\n", disconnectReason);
            return 1;
        }
        if (now_seconds() > deadline) {
            fprintf(stderr, "audit: no world after 90 s\n");
            return 1;
        }
        world = mc_session_world(session);
        if (world != NULL && gotPosition && ticks > 20) {
            ccx = (int)floor(curState.x / 16.0);
            ccz = (int)floor(curState.z / 16.0);
            for (z = ccz - R; z <= ccz + R; z++) {
                for (x = ccx - R; x <= ccx + R; x++) {
                    if (mc_world_get_block(world, x * 16, 0, z * 16) >= 0) loaded++;
                }
            }
            if (loaded > 0 && loaded == last) {
                if (stable == 0.0) stable = now_seconds();
                if (now_seconds() - stable > 2.0) break;
            } else {
                stable = 0.0;
            }
            last = loaded;
        }
        usleep(20000);
    }
    n = hm_world_states(world, (int)floor(curState.x / 16.0), (int)floor(curState.z / 16.0), R,
        hb_state_count(blocks), &list, &counts);
    if (n < 0) return 1;
    rows = hm_audit(mesher, list, n);
    if (rows == NULL) return 1;
    for (i = 0; i < n; i++) rows[i].count = counts[i];
    f = fopen(opt.audit, "w");
    if (f == NULL) {
        fprintf(stderr, "audit: cannot write %s\n", opt.audit);
        return 1;
    }
    fprintf(f, "world around %.1f %.1f %.1f, %d chunks radius, %d chunk columns loaded\n", curState.x,
        curState.y, curState.z, R, last);
    rc = hm_audit_report(mesher, rows, n, f, 1);
    fclose(f);
    fprintf(stderr, "audit: %d distinct block states in the loaded world, %d with a problem, "
        "report in %s\n", n, rc, opt.audit);
    free(rows);
    free(list);
    free(counts);
    return rc == 0 ? 0 : 3;
}

/* ---- window ---- */

- (void)captureMouse
{
    if (captured) return;
    captured = YES;
    CGAssociateMouseAndMouseCursorPosition(false);
    [NSCursor hide];
}

- (void)releaseMouse
{
    if (!captured) return;
    captured = NO;
    CGAssociateMouseAndMouseCursorPosition(true);
    [NSCursor unhide];
    memset(keys, 0, sizeof(keys));
    mouseLeft = mouseRight = NO;
}

- (void)mtkView:(MTKView *)v drawableSizeWillChange:(CGSize)size
{
    (void)v;
    (void)size;
}

- (void)drawInMTKView:(MTKView *)v
{
    @autoreleasepool {
        MTLRenderPassDescriptor *pass = v.currentRenderPassDescriptor;
        id<MTLDrawable> drawable = v.currentDrawable;
        id<MTLCommandBuffer> cb;

        if (pass == nil || drawable == nil) return;
        cb = [self frameWithPass:pass width:(NSUInteger)v.drawableSize.width
            height:(NSUInteger)v.drawableSize.height drawable:drawable];
        [cb commit];
        if (disconnected) {
            fprintf(stderr, "render: %s\n", disconnectReason);
            [self shutdown];
            [NSApp terminate:nil];
        }
    }
}

- (void)windowWillClose:(NSNotification *)n
{
    (void)n;
    [self releaseMouse];
    [NSApp terminate:nil];
}

- (void)windowDidResignKey:(NSNotification *)n
{
    (void)n;
    [self releaseMouse];
}

- (void)applicationWillTerminate:(NSNotification *)n
{
    (void)n;
    [self releaseMouse];
    [self shutdown];
}

- (void)shutdown
{
    if (window == nil && session == NULL && mesher == NULL) return;
    if (workQueue != nil) dispatch_sync(workQueue, ^{});
    if (session != NULL) {
        mc_session_set_callbacks(session, NULL, NULL);
        mc_session_destroy(session);
        session = NULL;
    }
    [sections removeAllObjects];
    hm_mesh_free(&workMesh);
    free(cands);
    cands = NULL;
    if (mesher != NULL) { hm_destroy(mesher); mesher = NULL; }
    if (blocks != NULL) { hb_free(blocks); blocks = NULL; }
    view.delegate = nil;
    window = nil;
}

@end

static void engine_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    HighEngine *engine = (__bridge HighEngine *)userdata;

    [engine packet:id state:state payload:payload size:size];
}

@implementation HighView

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isOpaque { return YES; }

- (void)keyDown:(NSEvent *)e
{
    HighEngine *en = self.engine;

    if (en->hcScreen != HC_SCREEN_NONE) { [en hcKey:e]; return; }
    if (en->guiOpen) { [en guiKey:e]; return; }
    if (e.keyCode == 53) {                                /* Esc: the pause menu */
        if (!e.isARepeat) en->hcScreen = HC_SCREEN_PAUSE;
        return;
    }
    if (!e.isARepeat && (e.keyCode == 17 || [e.characters isEqualToString:@"/"])) {   /* T or / */
        [en hcOpenChat:e.keyCode == 17 ? "" : "/"];
        return;
    }
    if (e.keyCode == 96) {                                /* F5: Options.cameraType.cycle() */
        if (!e.isARepeat) en->pm.perspective = (en->pm.perspective + 1) % 3;
        return;
    }
    if (e.keyCode == 99) {                                /* F3: the debug screen, also with the mouse free */
        if (!e.isARepeat) en->showDebug = !en->showDebug;
        return;
    }
    if (e.keyCode < 256) en->keys[e.keyCode] = YES;
    [en playKey:e];
}

- (void)keyUp:(NSEvent *)e
{
    HighEngine *en = self.engine;

    if (e.keyCode < 256) en->keys[e.keyCode] = NO;
}

- (void)flagsChanged:(NSEvent *)e
{
    HighEngine *en = self.engine;
    NSEventModifierFlags f = e.modifierFlags;

    en->keys[56] = (f & NSEventModifierFlagShift) != 0;
    en->keys[60] = NO;
    en->keys[59] = (f & NSEventModifierFlagControl) != 0;
    en->keys[62] = NO;
}

- (void)track:(NSEvent *)e
{
    HighEngine *en = self.engine;
    NSPoint p = [self convertPointToBacking:[self convertPoint:e.locationInWindow fromView:nil]];

    en->mouseX = (float)p.x;
    en->mouseY = (float)(self.drawableSize.height - p.y);
}

- (void)scrollWheel:(NSEvent *)e
{
    CGFloat dy = e.scrollingDeltaY;

    if (e.hasPreciseScrollingDeltas) dy *= 0.1;
    [self.engine scroll:(float)dy];
}

- (void)look:(NSEvent *)e
{
    HighEngine *en = self.engine;

    [self track:e];
    if (!en->captured) return;
    en->yaw += (float)e.deltaX * 0.15f;
    en->pitch += (float)e.deltaY * 0.15f;
    if (en->pitch > 90.0f) en->pitch = 90.0f;
    if (en->pitch < -90.0f) en->pitch = -90.0f;
    if (en->yaw > 360.0f) en->yaw -= 360.0f;
    if (en->yaw < -360.0f) en->yaw += 360.0f;
}

- (void)mouseMoved:(NSEvent *)e { [self look:e]; }
- (void)mouseDragged:(NSEvent *)e { [self look:e]; if (self.engine->guiOpen) [self.engine guiDrag]; }
- (void)rightMouseDragged:(NSEvent *)e { [self look:e]; if (self.engine->guiOpen) [self.engine guiDrag]; }

- (void)mouseDown:(NSEvent *)e
{
    HighEngine *en = self.engine;

    [self track:e];
    if (en->hcScreen == HC_SCREEN_PAUSE) { [en hcClick]; return; }
    if (en->hcScreen != HC_SCREEN_NONE) return;
    if (en->guiOpen) { [en guiClick:0 shift:(e.modifierFlags & NSEventModifierFlagShift) != 0]; return; }
    if (!en->captured) { [en captureMouse]; return; }
    en->mouseLeft = YES;
}

- (void)mouseUp:(NSEvent *)e
{
    self.engine->mouseLeft = NO;
    [self track:e];
    if (self.engine->guiOpen) [self.engine guiRelease:0 shift:(e.modifierFlags & NSEventModifierFlagShift) != 0];
}
- (void)rightMouseDown:(NSEvent *)e
{
    [self track:e];
    if (self.engine->hcScreen != HC_SCREEN_NONE) return;
    /* macOS reports Ctrl+left click as a right click: with Ctrl as the sprint key a running player who
     * digs would place instead; while the mouse is captured it is the left button */
    if (!self.engine->guiOpen && self.engine->captured && (e.modifierFlags & NSEventModifierFlagControl) != 0) {
        self.engine->ctrlLeft = YES;
        self.engine->mouseLeft = YES;
        return;
    }
    if (self.engine->guiOpen) {
        [self.engine guiClick:1 shift:(e.modifierFlags & NSEventModifierFlagShift) != 0];
    } else if (self.engine->captured) {
        self.engine->mouseRight = YES;
    }
}
- (void)rightMouseUp:(NSEvent *)e
{
    if (self.engine->ctrlLeft) { self.engine->ctrlLeft = NO; self.engine->mouseLeft = NO; return; }
    self.engine->mouseRight = NO;
    if (self.engine->guiOpen) [self.engine guiRelease:1 shift:(e.modifierFlags & NSEventModifierFlagShift) != 0];
}

@end

/* ---- main ---- */

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s --connect HOST:PORT [--name NAME] [--assets DIR] [--distance CHUNKS] [--stats]\n"
        "       %s --connect HOST:PORT --audit REPORT.txt [--distance CHUNKS]  (block audit of the world)\n"
        "       %s --connect HOST:PORT --screenshot OUT.png [--frames N] [--size WxH]\n"
        "          [--yaw DEG] [--pitch DEG] [--hold wasdjkclr]  (dev: keys held for the run)\n"
        "          [--perspective 0|1|2]  (0 first person, 1 third person back, 2 third person front)\n"
        "          [--no-hud] [--wait S] [--inventory] [--hotbar 1-9] [--mouse X,Y] [--fov DEG]\n"
        "          [--tick N] [--partial F]  (HUD, inventory screen, cursor, hand animation frame)\n"
        "       --f3 (or --debug) starts with the F3 debug screen on; F3 toggles it in the window\n"
        "       --open chat|pause|tab [--chat-text TEXT] [--chat-enter] [--send TEXT]...  (dev: start with a screen, send chat)\n"
        "Connects to a 26.3 server in offline mode. Click the window to capture the mouse,\n"
        "Esc opens the pause menu, T or / the chat, Tab (held) the player list. WASD move, Space jump, Shift sneak, Ctrl sprint, left/right click\n"
        "attack/use. Assets: --assets DIR, ./assets or $MC_ASSETS.\n", prog, prog, prog);
}

int main(int argc, char **argv)
{
    Options opt;
    int i;
    HighEngine *engine;

    memset(&opt, 0, sizeof(opt));
    opt.name = "Bot";
    opt.frames = 1;
    opt.distance = 8;
    opt.width = 1280;
    opt.height = 720;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        int more = i + 1 < argc;

        if (strcmp(a, "--connect") == 0 && more) {
            char *spec = strdup(argv[++i]);
            char *colon = strrchr(spec, ':');

            opt.host = spec;
            opt.port = 25565;
            if (colon != NULL) { *colon = '\0'; opt.port = atoi(colon + 1); }
        } else if (strcmp(a, "--name") == 0 && more) opt.name = argv[++i];
        else if (strcmp(a, "--assets") == 0 && more) opt.assets = argv[++i];
        else if (strcmp(a, "--screenshot") == 0 && more) opt.screenshot = argv[++i];
        else if (strcmp(a, "--audit") == 0 && more) opt.audit = argv[++i];
        else if (strcmp(a, "--frames") == 0 && more) opt.frames = atoi(argv[++i]);
        else if (strcmp(a, "--perspective") == 0 && more) opt.perspective = atoi(argv[++i]) % 3;
        else if (strcmp(a, "--distance") == 0 && more) opt.distance = atoi(argv[++i]);
        else if (strcmp(a, "--yaw") == 0 && more) { opt.yaw = (float)atof(argv[++i]); opt.has_yaw = 1; }
        else if (strcmp(a, "--pitch") == 0 && more) { opt.pitch = (float)atof(argv[++i]); opt.has_pitch = 1; }
        else if (strcmp(a, "--size") == 0 && more) {
            if (sscanf(argv[++i], "%dx%d", &opt.width, &opt.height) != 2) { usage(argv[0]); return 2; }
        } else if (strcmp(a, "--hold") == 0 && more) opt.hold = argv[++i];
        else if (strcmp(a, "--stats") == 0) opt.stats = 1;
        else if (strcmp(a, "--f3") == 0 || strcmp(a, "--debug") == 0) opt.f3 = 1;
        else if (strcmp(a, "--no-hud") == 0) opt.no_hud = 1;
        else if (strcmp(a, "--vsync") == 0) opt.vsync = 1;
        else if (strcmp(a, "--fullscreen") == 0) opt.fullscreen = 1;
        else if (strcmp(a, "--record") == 0 && more) opt.record = argv[++i];
        else if (strcmp(a, "--record-step") == 0 && more) opt.record_step = (float)atof(argv[++i]);
        else if (strcmp(a, "--record-count") == 0 && more) opt.record_count = atoi(argv[++i]);
        else if (strcmp(a, "--record-walk") == 0 && more) {
            if (sscanf(argv[++i], "%f,%f", &opt.record_dx, &opt.record_dz) != 2) { fprintf(stderr, "--record-walk DX,DZ\n"); return 2; }
        }
        else if (strcmp(a, "--skin") == 0 && more) opt.skin = argv[++i];
        else if (strcmp(a, "--left-handed") == 0) opt.left_handed = 1;
        else if (strcmp(a, "--use") == 0 && more) opt.use_pose = argv[++i];
        else if (strcmp(a, "--fake-menu") == 0 && more) opt.fake_menu = argv[++i];
        else if (strcmp(a, "--open") == 0 && more) opt.open_screen = argv[++i];
        else if (strcmp(a, "--chat-enter") == 0) opt.chat_enter = 1;
        else if (strcmp(a, "--chat-text") == 0 && more) opt.chat_text = argv[++i];
        else if (strcmp(a, "--send") == 0 && more && opt.nsend < 8) opt.send[opt.nsend++] = argv[++i];
        else if (strcmp(a, "--wait") == 0 && more) opt.wait = (float)atof(argv[++i]);
        else if (strcmp(a, "--inventory") == 0) opt.inventory = 1;
        else if (strcmp(a, "--hotbar") == 0 && more) opt.hotbar = atoi(argv[++i]);
        else if (strcmp(a, "--fov") == 0 && more) opt.fov = (float)atof(argv[++i]);
        else if (strcmp(a, "--tick") == 0 && more) { opt.tick = atol(argv[++i]); opt.has_tick = 1; }
        else if (strcmp(a, "--partial") == 0 && more) { opt.partial = (float)atof(argv[++i]); opt.has_tick = 1; }
        else if (strcmp(a, "--mouse") == 0 && more) {
            if (sscanf(argv[++i], "%f,%f", &opt.mouse_x, &opt.mouse_y) != 2) { usage(argv[0]); return 2; }
            opt.has_mouse = 1;
        }
        else { usage(argv[0]); return 2; }
    }
    if (opt.host == NULL || opt.host[0] == '\0' || opt.port <= 0 || opt.port > 65535) {
        usage(argv[0]);
        return 2;
    }
    if (opt.distance < 2) opt.distance = 2;
    if (opt.distance > 32) opt.distance = 32;
    if (opt.frames < 1) opt.frames = 1;
    if (opt.width < 64 || opt.height < 64) { usage(argv[0]); return 2; }

    @autoreleasepool {
        engine = [[HighEngine alloc] initWithOptions:opt];
        if (![engine setup] || ![engine connectToServer]) {
            [engine shutdown];
            return 1;
        }
        if (opt.audit != NULL) {
            int rc = [engine runAudit];

            [engine shutdown];
            return rc;
        }
        if (opt.screenshot != NULL) {
            int rc = [engine runScreenshot];

            [engine shutdown];
            return rc;
        }
        {
            NSApplication *app = [NSApplication sharedApplication];
            NSRect frame = NSMakeRect(0, 0, opt.width, opt.height);
            NSMenu *menubar = [[NSMenu alloc] init];
            NSMenuItem *appItem = [[NSMenuItem alloc] init];
            NSMenu *appMenu = [[NSMenu alloc] init];
            HighView *view;

            [app setActivationPolicy:NSApplicationActivationPolicyRegular];
            [appMenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
            [appItem setSubmenu:appMenu];
            [menubar addItem:appItem];
            [app setMainMenu:menubar];
            view = [[HighView alloc] initWithFrame:frame device:engine->device];
            view.engine = engine;
            view.colorPixelFormat = engine->colorFormat;
            view.depthStencilPixelFormat = MTLPixelFormatDepth32Float;
            view.clearDepth = 0.0;
            view.clearColor = MTLClearColorMake(0.753, 0.847, 1.0, 1.0);
            view.delegate = engine;
            view.preferredFramesPerSecond = 120;
            if (!opt.vsync) {
                /* no frame cap: the display link stops at the refresh rate, so draw from a 0.5 ms
                 * timer with the layer's display sync off. Windowed the compositor still paces the
                 * layer at the refresh rate (120); native full screen (green button, Ctrl+Cmd+F or
                 * --fullscreen) runs free (400+ fps measured) */
                static dispatch_source_t drawTimer;

                ((CAMetalLayer *)view.layer).displaySyncEnabled = NO;
                view.paused = YES;
                view.enableSetNeedsDisplay = NO;
                drawTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
                    dispatch_get_main_queue());
                dispatch_source_set_timer(drawTimer, DISPATCH_TIME_NOW, 500 * NSEC_PER_USEC, 0);
                dispatch_source_set_event_handler(drawTimer, ^{ [view draw]; });
                dispatch_resume(drawTimer);
            }
            engine->view = view;
            engine->window = [[NSWindow alloc] initWithContentRect:frame
                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                    NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                backing:NSBackingStoreBuffered defer:NO];
            engine->window.title = [NSString stringWithFormat:@"mcprotocol.c HIGH - %s:%d",
                opt.host, opt.port];
            engine->window.delegate = engine;
            engine->window.acceptsMouseMovedEvents = YES;
            engine->window.contentView = view;
            [engine->window center];
            [engine->window makeKeyAndOrderFront:nil];
            if (opt.fullscreen) [engine->window toggleFullScreen:nil];
            [engine->window makeFirstResponder:view];
            [app setDelegate:engine];
            {
                /* SIGINT and SIGTERM quit through the same path as Cmd-Q */
                static dispatch_source_t sources[2];
                int sigs[2] = {SIGINT, SIGTERM}, k;

                for (k = 0; k < 2; k++) {
                    signal(sigs[k], SIG_IGN);
                    sources[k] = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL,
                        (uintptr_t)sigs[k], 0, dispatch_get_main_queue());
                    dispatch_source_set_event_handler(sources[k], ^{ [NSApp terminate:nil]; });
                    dispatch_resume(sources[k]);
                }
            }
            if (opt.stats) {
                /* the stats line must not depend on the window being drawn */
                [NSTimer scheduledTimerWithTimeInterval:1.0 repeats:YES block:^(NSTimer *t) {
                    (void)t;
                    [engine printStats];
                }];
            }
            /* keeps the connection alive when the display link is not running
             * (window hidden or occluded) */
            [NSTimer scheduledTimerWithTimeInterval:0.05 repeats:YES block:^(NSTimer *t) {
                (void)t;
                if (now_seconds() - engine->lastFrameTime > 0.2 && engine->session != NULL) {
                    [engine pumpGame];
                }
            }];
            [app activateIgnoringOtherApps:YES];
            [app run];
        }
    }
    return 0;
}

#endif /* RENDER_NO_METAL */

#endif /* MC_MEDIUM_AVAILABLE */
