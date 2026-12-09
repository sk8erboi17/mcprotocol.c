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

#include <math.h>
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

typedef struct {
    char *name;
    MTex *tex;
    int ntex;
    MElem *el;
    int nel;
} Model;

typedef struct {
    char *name;
    int x, y, w, h;      /* pixels in the atlas */
    int layer;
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
    int empty;           /* air */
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
    BakedState **states;
    HJson **bs_json;
    uint8_t *bs_loaded;
    uint32_t grass, foliage;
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
    s->u0 = (float)s->x / (float)ATLAS_SIZE;
    s->v0 = (float)s->y / (float)ATLAS_SIZE;
    s->u1 = (float)(s->x + w) / (float)ATLAS_SIZE;
    s->v1 = (float)(s->y + h) / (float)ATLAS_SIZE;
    m->version++;
    if (s->y + ch * 16 > m->used_height) m->used_height = s->y + ch * 16;
    return s;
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
        int x, y;

        free(data);
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                int on = ((x / 8) + (y / 8)) % 2;
                uint8_t *p = &px[((size_t)y * 16U + (size_t)x) * 4U];

                p[0] = on ? 248 : 0; p[1] = 0; p[2] = on ? 248 : 0; p[3] = 255;
            }
        }
        s = sprite_add(m, name, px, 16, 16);
        return s != NULL ? s : &m->sprites[0];
    }
    free(data);
    /* animated strips: keep the first square frame */
    if (img.height > img.width) img.height = img.width;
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
    float uvr[4][2];
    int i, c, dir, force_translucent = 0;

    if (!mf->present || texname == NULL) return 0;
    if (texname[0] == '!') { force_translucent = 1; texname++; }
    sp = get_sprite(m, texname);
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
    if (md == NULL) return 0;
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
        if (!bake_model(m, model, (int)hjson_num(hjson_get(v, "x"), 0.0),
                (int)hjson_num(hjson_get(v, "y"), 0.0),
                hjson_num(hjson_get(v, "uvlock"), 0.0) != 0.0, alt)) {
            continue;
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
            strcmp(name, "void_air") == 0 || strcmp(name, "barrier") == 0 ||
            strcmp(name, "light") == 0 || strcmp(name, "structure_void") == 0) {
        bs->empty = 1;
        return bs;
    }
    if (strcmp(name, "water") == 0) { bs->fluid = 1; bs->empty = 1; return bs; }
    if (strcmp(name, "lava") == 0) { bs->fluid = 2; bs->empty = 1; return bs; }
    {
        const char *wl = hb_prop(m->blocks, state, "waterlogged");

        if ((wl != NULL && strcmp(wl, "true") == 0) || is_water_plant(name)) bs->fluid = 1;
    }
    block = hb_block_of(m->blocks, state);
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

static void tint_rgb(const HMesher *m, const char *name, int tint, int state, float out[3])
{
    out[0] = out[1] = out[2] = 1.0f;
    if (tint < 0) return;
    if (strcmp(name, "grass_block") == 0 || strcmp(name, "short_grass") == 0 ||
            strcmp(name, "tall_grass") == 0 || strcmp(name, "fern") == 0 ||
            strcmp(name, "large_fern") == 0 || strcmp(name, "sugar_cane") == 0 ||
            strcmp(name, "bush") == 0 || strncmp(name, "potted_fern", 11) == 0) {
        unpack_rgb(m->grass, out);
    } else if (strcmp(name, "birch_leaves") == 0) {
        unpack_rgb(0x80a755U, out);
    } else if (strcmp(name, "spruce_leaves") == 0) {
        unpack_rgb(0x619961U, out);
    } else if (strstr(name, "leaves") != NULL || strcmp(name, "vine") == 0) {
        unpack_rgb(m->foliage, out);
    } else if (strcmp(name, "water") == 0 || strcmp(name, "water_cauldron") == 0 ||
            strcmp(name, "bubble_column") == 0) {
        unpack_rgb(0x3f76e4U, out);
    } else if (strcmp(name, "lily_pad") == 0) {
        unpack_rgb(0x208030U, out);
    } else if (strstr(name, "stem") != NULL) {
        unpack_rgb(0x58a830U, out);
    } else if (strcmp(name, "redstone_wire") == 0) {
        const char *pw = hb_prop(m->blocks, state, "power");
        float p = pw != NULL ? (float)atoi(pw) / 15.0f : 0.0f;

        out[0] = p * 0.6f + 0.4f;
        out[1] = fmaxf(0.0f, p * p * 0.7f - 0.5f);
        out[2] = fmaxf(0.0f, p * p * 0.6f - 0.7f);
    }
}

/* ---- section meshing ---- */

#define CN 18
#define CI(x, y, z) ((((y) * CN) + (z)) * CN + (x))

typedef struct {
    int16_t st[CN * CN * CN];
    uint8_t sky[CN * CN * CN];
    uint8_t blk[CN * CN * CN];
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

    if (st < 0) return 1;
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
    if (cell_opaque(m, c, base)) base = CI(cx, cy, cz);
    idx[0] = CI(fx, fy, fz);
    idx[1] = CI(fx + e1[0], fy + e1[1], fz + e1[2]);
    idx[2] = CI(fx + e2[0], fy + e2[1], fz + e2[2]);
    idx[3] = CI(fx + e1[0] + e2[0], fy + e1[1] + e2[1], fz + e1[2] + e2[2]);
    for (i = 0; i < 4; i++) op[i] = cell_opaque(m, c, idx[i]);
    if (op[1] && op[2]) { idx[3] = idx[1]; op[3] = op[1]; }
    for (i = 0; i < 4; i++) {
        int use = op[i] ? base : idx[i];

        ls += (float)c->sky[use];
        lb += (float)c->blk[use];
        la += op[i] ? 0.2f : 1.0f;
    }
    *sky = ls / 4.0f;
    *blk = lb / 4.0f;
    *ao = la / 4.0f;
}

static uint32_t pos_hash(int x, int y, int z)
{
    uint32_t h = (uint32_t)x * 3129871U ^ (uint32_t)z * 116129781U ^ (uint32_t)y;

    h = h * h * 42317861U + h * 11U;
    return h >> 16;
}

static void emit_state(HMesher *m, HMesh *out, const Cache *c, BakedState *bs, int st,
    int lx, int ly, int lz, int wx, int wy, int wz)
{
    const char *full = hb_name(m->blocks, st);
    const char *name = full != NULL ? strip_ns(full) : "";
    int cx = lx + 1, cy = ly + 1, cz = lz + 1, g;
    uint32_t h = pos_hash(wx, wy, wz);

    for (g = 0; g < bs->ng; g++) {
        const Group *grp = &bs->g[g];
        uint32_t pick = grp->total > 0 ? (h + (uint32_t)g * 7919U) % (uint32_t)grp->total : 0U;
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

            if (q->cull >= 0) {
                int ni = CI(cx + DV[q->cull][0], cy + DV[q->cull][1], cz + DV[q->cull][2]);
                int nst = c->st[ni];

                if (nst < 0) continue;
                {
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

static void fluid_quad(HMesher *m, HMesh *out, const char *sprite, int dir, const float from[3],
    const float to[3], float uvrect[4], const float rgb[3], int layer, float sky, float blk,
    int wx, int wy, int wz)
{
    Sprite *sp = get_sprite(m, sprite);
    HVertex vt[4];
    int i, c;

    for (i = 0; i < 4; i++) {
        float u = (i == 0 || i == 1) ? uvrect[0] : uvrect[2];
        float v = (i == 0 || i == 3) ? uvrect[1] : uvrect[3];
        float shade = DIR_SHADE[dir];

        double pc[3];

        for (c = 0; c < 3; c++) pc[c] = (double)(FACE_CORNER[dir][i][c] ? to[c] : from[c]);
        hv_set(&out->layer[layer], &vt[i], (double)wx + pc[0], (double)wy + pc[1],
            (double)wz + pc[2], sp->u0 + u / 16.0f * (sp->u1 - sp->u0),
            sp->v0 + v / 16.0f * (sp->v1 - sp->v0), rgb[0] * shade * 255.0f,
            rgb[1] * shade * 255.0f, rgb[2] * shade * 255.0f, 255, sky * 17.0f, blk * 17.0f);
    }
    vbuf_push(&out->layer[layer], vt);
}

static void emit_fluid(HMesher *m, HMesh *out, const Cache *c, int st, int fluid, int lx,
    int ly, int lz, int wx, int wy, int wz)
{
    int cx = lx + 1, cy = ly + 1, cz = lz + 1, d;
    const char *lvl = hb_prop(m->blocks, st, "level");
    int level = lvl != NULL ? atoi(lvl) : 0;
    int above = c->st[CI(cx, cy + 1, cz)];
    BakedState *ab = above >= 0 ? state_get(m, above) : NULL;
    float height = level >= 8 ? 1.0f : (float)(8 - level) / 9.0f;
    const char *still = fluid == 1 ? "block/water_still" : "block/lava_still";
    const char *flow = fluid == 1 ? "block/water_flow" : "block/lava_flow";
    float rgb[3] = {1.0f, 1.0f, 1.0f};
    int layer = fluid == 1 ? HM_TRANSLUCENT : HM_SOLID;
    float sky = (float)c->sky[CI(cx, cy, cz)], blk = (float)c->blk[CI(cx, cy, cz)];
    float from[3] = {0.0f, 0.0f, 0.0f}, to[3] = {1.0f, 1.0f, 1.0f};
    float uv_full[4] = {0.0f, 0.0f, 16.0f, 16.0f};

    if (ab != NULL && ab->fluid == fluid) height = 1.0f;
    if (fluid == 1) unpack_rgb(0x3f76e4U, rgb);
    else { sky = 15.0f; blk = 15.0f; }
    to[1] = height;
    for (d = 0; d < 6; d++) {
        int ni = CI(cx + DV[d][0], cy + DV[d][1], cz + DV[d][2]);
        int nst = c->st[ni];
        BakedState *nb;
        float uv[4];

        if (nst < 0) continue;
        nb = state_get(m, nst);
        if (nb == NULL) continue;
        if (nb->fluid == fluid) continue;
        if ((nb->occ & (1 << OPP[d])) != 0) continue;
        if (d == D_UP || d == D_DOWN) {
            fluid_quad(m, out, still, d, from, to, uv_full, rgb, layer, sky, blk, wx, wy, wz);
        } else {
            uv[0] = 0.0f; uv[1] = (1.0f - height) * 16.0f; uv[2] = 8.0f; uv[3] = 16.0f;
            fluid_quad(m, out, flow, d, from, to, uv, rgb, layer, sky, blk, wx, wy, wz);
        }
    }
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
                c->st[CI(x, y, z)] = (int16_t)st;
                if (st != 0 && x >= 1 && x <= 16 && y >= 1 && y <= 16 && z >= 1 && z <= 16) solid = 1;
            }
        }
    }
    if (!solid) { free(c); *empty = 1; return NULL; }
    for (y = 0; y < CN; y++) {
        for (z = 0; z < CN; z++) {
            for (x = 0; x < CN; x++) {
                int idx = CI(x, y, z);
                int wy = y0 + y - 1;
                int32_t sky = 0, blk = 0;

                if (c->st[idx] >= 0 &&
                        !mc_world_light(world, x0 + x - 1, wy, z0 + z - 1, &sky, &blk)) {
                    sky = wy >= WORLD_MAX_Y ? 15 : 0;
                    blk = 0;
                }
                c->sky[idx] = (uint8_t)sky;
                c->blk[idx] = (uint8_t)blk;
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
    for (i = 0; i < hb_state_count(m->blocks); i++) {
        BakedState *bs = m->states[i];

        if (bs == NULL) continue;
        for (g = 0; g < bs->ng; g++) {
            for (a = 0; a < bs->g[g].nalt; a++) free(bs->g[g].alt[a].q);
            free(bs->g[g].alt);
        }
        free(bs->g);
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

static uint32_t hm_grass_color(const HMesher *m) { return m->grass; }
static uint32_t hm_foliage_color(const HMesher *m) { return m->foliage; }

static void hm_emit_box(HMesher *m, HVertexBuf *buf, double x0, double y0, double z0,
    double x1, double y1, double z1, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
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
                (float)g * shade, (float)b * shade, a, 255.0f, 255.0f);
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
                hm_emit_box(m, buf, b[0], b[1], b[2], e[0], e[1], e[2], 0, 0, 0, 255);
            }
        }
    }
}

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

/* HumanoidModel.setupAnim (after Model.setupAnim's resetPose). */
static void pm_setup_anim(const PmState *st, PmPose *po)
{
    PmPart *head = &po->p[PM_HEAD], *body = &po->p[PM_BODY];
    PmPart *rarm = &po->p[PM_RARM], *larm = &po->p[PM_LARM], *rleg = &po->p[PM_RLEG], *lleg = &po->p[PM_LLEG];
    float swimAmount = st->swimAmount, pos = st->walkPos, spd = st->walkSpeed;
    int prioritizeArm;

    pm_pose_reset(po);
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
    const McPlayerState *cur, int havePosition, const char *localName, int32_t localMain)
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
        e->item[0] = localMain;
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

static float pm_normal_shade(const double n[3])
{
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

/* One player for this frame. live yaw/pitch (degrees) replace the ticked head rotation of the local
 * player so that the mouse turns the head without waiting for the next tick. */
static void pm_emit_player(HVertexBuf *buf, PmCtx *pm, PmEnt *e, float partial, const double pos[3],
    int isLocal, float liveYaw, float livePitch, int inWater, int sky, int blk)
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
}

/* ===== PLAYER MODEL END ===== */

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
        float fog;
    };
    constant int kPass [[function_constant(0)]];

    float lightCurve(float l, float gamma) {
        float v = l / (4.0 - 3.0 * l);
        float g = 1.0 - pow(1.0 - v, 4.0);
        return mix(v, g, gamma);
    }

    vertex VOut vs_main(VIn in [[stage_in]], constant Frame &f [[buffer(1)]],
                        constant float4 &origin [[buffer(2)]]) {
        float3 p = in.pos / 512.0 + origin.xyz;
        VOut o;
        o.position = f.vp * float4(p, 1.0);
        float sky = in.light.x * f.params.z;
        float blk = in.light.y;
        float b = lightCurve(max(sky, blk), f.params.w);
        float warm = saturate((blk - sky) * 2.0);
        float3 tint = mix(float3(1.0), float3(1.0, 0.85, 0.65), warm);
        o.color = float4(in.color.rgb * b * tint, in.color.a);
        o.uv = in.uv;
        o.fog = saturate((length(p) - f.params.x) / (f.params.y - f.params.x));
        return o;
    }

    fragment float4 fs_main(VOut in [[stage_in]], constant Frame &f [[buffer(1)]],
                            texture2d<float> atlas [[texture(0)]],
                            sampler smp [[sampler(0)]]) {
        float4 c = atlas.sample(smp, in.uv);
        if (kPass == 1 && c.a < 0.5) discard_fragment();
        float3 rgb = mix(c.rgb * in.color.rgb, f.fogColor.rgb, in.fog);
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

    vertex float4 vs_overlay(uint vid [[vertex_id]], constant float2 *p [[buffer(0)]]) {
        return float4(p[vid], 0.0, 1.0);
    }
    fragment float4 fs_overlay() {
        return float4(1.0, 1.0, 1.0, 0.8);
    }
    );

typedef struct {
    float vp[16];
    float fogColor[4];
    float skyTop[4];
    float camRight[4];
    float camUp[4];
    float camFwd[4];
    float params[4];   /* fog start, fog end, sky light factor, gamma */
    float view[4];     /* tan(fov x / 2), tan(fov y / 2) */
} FrameUniforms;

#define FRAMES_IN_FLIGHT 3
#define MAX_QUADS_PER_DRAW 65536U
#define DYN_BUFFER_SIZE (512U * 1024U)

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
#define PKT_REMOVE_ENTITIES 78
#define PKT_SECTION_BLOCKS_UPDATE 86

#define MIN_SECTION (-4)
#define MAX_SECTION 20

/* ---- command line ---- */

typedef struct {
    const char *host;
    int port;
    const char *name;
    const char *assets;
    const char *screenshot;
    int frames;
    int stats;
    int distance;
    int width, height;
    int has_yaw, has_pitch;
    float yaw, pitch;
    const char *hold;    /* dev: keys held for the whole run, e.g. "w", "wc" (c = ctrl) */
    int perspective;     /* 0 first person, 1 third person back, 2 third person front (F5 cycles) */
} Options;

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
    id<MTLDepthStencilState> dsWrite, dsNoWrite, dsNone;
    id<MTLSamplerState> sampler;
    id<MTLBuffer> indexBuffer;
    id<MTLBuffer> uniformRing;
    id<MTLBuffer> dynRing[FRAMES_IN_FLIGHT];
    id<MTLTexture> atlasTexture;
    dispatch_semaphore_t inflightSemaphore;
    int frameSlot;
    unsigned atlasUploaded;
    MTLPixelFormat colorFormat;

    McSession *session;
    int joined, gotPosition, disconnected;
    char disconnectReason[256];
    McPlayerState prevState, curState;
    double accumulator;
    double lastTime;
    float yaw, pitch;
    BOOL keys[256];
    BOOL mouseLeft, mouseRight, captured;
    long ticks;
    BOOL tickWarned;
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
    int entityCount;

    Samples cpuSamples, gpuSamples, meshSamples, snapSamples, meshAll, snapAll;
    double lastFrameTime;
    struct { double t; int cx, cz; } refresh[256];
    int nrefresh;
    NSLock *statsLock;
    double statsStart;
    size_t statVertices;
    int statSections, statDrawn, statDraws;
    long statFrames;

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
        yaw = options.has_yaw ? options.yaw : 0.0f;
        pitch = options.has_pitch ? options.pitch : 0.0f;
        lastChunkX = lastChunkZ = 1 << 30;
        needScan = YES;
        for (const char *h = options.hold; h != NULL && *h != '\0'; h++) {
            switch (*h) {
            case 'w': keys[13] = YES; break;
            case 's': keys[1] = YES; break;
            case 'a': keys[0] = YES; break;
            case 'd': keys[2] = YES; break;
            case 'j': keys[49] = YES; break;
            case 'k': keys[56] = YES; break;
            case 'c': keys[59] = YES; break;
            default: break;
            }
        }
    }
    return self;
}

/* ---- setup ---- */

- (id<MTLRenderPipelineState>)pipelineWithLibrary:(id<MTLLibrary>)lib vertex:(NSString *)vs
    fragment:(NSString *)fs pass:(int)pass blend:(BOOL)blend vertexDesc:(MTLVertexDescriptor *)vd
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
    if (psSolid == nil || psCutout == nil || psTranslucent == nil || psSky == nil ||
            psOverlay == nil) {
        return NO;
    }
    dd = [[MTLDepthStencilDescriptor alloc] init];
    dd.depthCompareFunction = MTLCompareFunctionLess;
    dd.depthWriteEnabled = YES;
    dsWrite = [device newDepthStencilStateWithDescriptor:dd];
    dd.depthWriteEnabled = NO;
    dsNoWrite = [device newDepthStencilStateWithDescriptor:dd];
    dd.depthCompareFunction = MTLCompareFunctionAlways;
    dsNone = [device newDepthStencilStateWithDescriptor:dd];

    sd = [[MTLSamplerDescriptor alloc] init];
    sd.minFilter = MTLSamplerMinMagFilterNearest;
    sd.magFilter = MTLSamplerMinMagFilterNearest;
    sd.mipFilter = MTLSamplerMipFilterNearest;
    sd.lodMaxClamp = 4.0f;
    sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
    sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
    sampler = [device newSamplerStateWithDescriptor:sd];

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

    if (s != nil) s->dirty = YES;
    needScan = YES;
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

    if (state != MC_STATE_PLAY) return;
    pm_on_packet(&pm, id, payload, size);
    switch (id) {
    case PKT_LOGIN: joined = 1; break;
    case PKT_PLAYER_POSITION: gotPosition = 1; break;
    case PKT_DISCONNECT:
        disconnected = 1;
        snprintf(disconnectReason, sizeof(disconnectReason), "the server closed the connection");
        break;
    case PKT_LEVEL_CHUNK: {
        int32_t cx = pr_int(&r), cz = pr_int(&r);
        int dx, dz;

        if (r.bad) break;
        /* light data is applied by the client light engine after the chunk: remesh the
         * column again shortly, the light engine sends no change notice */
        if (nrefresh + 2 <= 256) {
            refresh[nrefresh].t = now_seconds() + 0.6; refresh[nrefresh].cx = cx; refresh[nrefresh].cz = cz; nrefresh++;
            refresh[nrefresh].t = now_seconds() + 2.5; refresh[nrefresh].cx = cx; refresh[nrefresh].cz = cz; nrefresh++;
        }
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
        break;
    }
    case PKT_SECTION_BLOCKS_UPDATE: {
        int64_t pos = pr_long(&r);

        if (r.bad) break;
        [self markAround:(int)(pos >> 42) y:(int)(pos << 44 >> 44) z:(int)(pos << 22 >> 42)];
        break;
    }
    case PKT_LIGHT_UPDATE: {
        int32_t cx = pr_varint(&r), cz = pr_varint(&r);
        int mask, k;

        for (mask = 0; mask < 2 && !r.bad; mask++) {
            int32_t longs = pr_varint(&r);

            for (k = 0; k < longs && !r.bad; k++) {
                int64_t bits = pr_long(&r);
                int b;

                for (b = 0; b < 64 && k < 1; b++) {
                    if (((uint64_t)bits >> b) & 1U) {
                        [self markAround:cx y:b - 1 + MIN_SECTION z:cz];
                    }
                }
            }
        }
        if (r.bad) {
            for (sy = MIN_SECTION; sy < MAX_SECTION; sy++) [self markAround:cx y:sy z:cz];
        }
        break;
    }
    case PKT_ADD_ENTITY: {
        int32_t eid = pr_varint(&r);

        if (!r.bad && entityCount < 4096) entityIds[entityCount++] = eid;
        break;
    }
    case PKT_REMOVE_ENTITIES: {
        int32_t n = pr_varint(&r), i;

        for (i = 0; i < n && !r.bad; i++) {
            int32_t eid = pr_varint(&r);
            int k;

            for (k = 0; k < entityCount; k++) {
                if (entityIds[k] == eid) { entityIds[k] = entityIds[--entityCount]; break; }
            }
        }
        break;
    }
    default: break;
    }
}

/* ---- game ---- */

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
    in.use = captured && mouseRight;
    in.attack = captured && mouseLeft;
    prevState = curState;
    error[0] = '\0';
    if (mc_session_tick(session, &in, error, sizeof(error)) != 0 && !tickWarned) {
        /* a refused use or attack (an item MEDIUM does not model) is not a disconnect */
        fprintf(stderr, "render: tick: %s\n", error);
        tickWarned = YES;
    }
    mc_local_player_state(mc_session_player(session), &curState);
    {
        McInventory *inv = mc_session_inventory(session);
        const McItemStack *heldItem = inv != NULL ? mc_inventory_item(inv, mc_inventory_selected_slot(inv)) : NULL;

        pm_tick(&pm, mesher, mc_session_world(session), mc_session_player(session), &curState, gotPosition,
            opt.name, heldItem != NULL && heldItem->count > 0 ? heldItem->item_id : 0);
    }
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
        if (!s->inDraw && s->buffer != nil) { s->inDraw = YES; [drawList addObject:s]; }
    }
    [held removeAllObjects];
    [held addObjectsFromArray:keep];
}

/* ---- rendering ---- */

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
    rows = mesher->used_height;
    bytes = (size_t)rows * ATLAS_SIZE * 4U;
    staging = [device newBufferWithBytes:mesher->atlas length:bytes
                                 options:MTLResourceStorageModeShared];
    pthread_mutex_unlock(&mesher->lock);
    blit = [cb blitCommandEncoder];
    [blit copyFromBuffer:staging sourceOffset:0 sourceBytesPerRow:ATLAS_SIZE * 4U
        sourceBytesPerImage:bytes sourceSize:MTLSizeMake(ATLAS_SIZE, (NSUInteger)rows, 1)
        toTexture:atlasTexture destinationSlice:0 destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit generateMipmapsForTexture:atlasTexture];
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

static void entity_color(int type, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint32_t h = (uint32_t)type * 2654435761U;

    *r = (uint8_t)(90U + ((h >> 16) & 127U));
    *g = (uint8_t)(90U + ((h >> 8) & 127U));
    *b = (uint8_t)(90U + (h & 127U));
}

- (void)renderToPass:(MTLRenderPassDescriptor *)pass width:(NSUInteger)w height:(NSUInteger)h
    drawable:(id<MTLDrawable>)drawable commandBuffer:(id<MTLCommandBuffer>)cb
{
    McPlayerState a = prevState, b = curState;
    double partial = accumulator / 0.05, ex, ey, ez;
    double eye = 1.62;
    float fyaw = yaw * 3.14159265f / 180.0f, fpitch = pitch * 3.14159265f / 180.0f;
    float fwd[3], right[3], up[3], proj[16], viewm[16], vp[16];
    float aspect = (float)w / (float)h, fov = 70.0f * 3.14159265f / 180.0f;
    float f = 1.0f / tanf(fov * 0.5f), nearz = 0.05f, farz = 1024.0f;
    float planes[6][4];
    FrameUniforms *u;
    NSUInteger slot = (NSUInteger)frameSlot;
    int underwater = (b.flags & MC_PLAYER_FLAG_UNDER_WATER) != 0U;
    float fogEnd = (float)(opt.distance - 1) * 16.0f;
    id<MTLRenderCommandEncoder> enc;
    VisibleSection *vis;
    size_t nvis = 0, vertices = 0;
    int draws = 0, i;
    HVertexBuf dyn;
    int camOrigin[3];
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
    proj[10] = farz / (nearz - farz);
    proj[11] = -1.0f;
    proj[14] = nearz * farz / (nearz - farz);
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
    if (underwater) {
        u->fogColor[0] = 0.08f; u->fogColor[1] = 0.18f; u->fogColor[2] = 0.42f;
        u->params[0] = 0.0f; u->params[1] = 24.0f;
    } else {
        u->fogColor[0] = 0.753f; u->fogColor[1] = 0.847f; u->fogColor[2] = 1.0f;
        u->params[0] = fogEnd * 0.55f; u->params[1] = fogEnd;
    }
    u->fogColor[3] = 1.0f;
    u->skyTop[0] = underwater ? 0.08f : 0.47f;
    u->skyTop[1] = underwater ? 0.18f : 0.65f;
    u->skyTop[2] = underwater ? 0.42f : 1.0f;
    memcpy(u->camRight, right, sizeof(right));
    memcpy(u->camUp, up, sizeof(up));
    memcpy(u->camFwd, fwd, sizeof(fwd));
    u->params[2] = 1.0f;
    u->params[3] = 0.5f;
    u->view[0] = tanf(fov * 0.5f) * aspect;
    u->view[1] = tanf(fov * 0.5f);

    /* entities (boxes) and the targeted block outline, in the frame's dynamic buffer */
    memset(&dyn, 0, sizeof(dyn));
    camOrigin[0] = (int)floor(ex); camOrigin[1] = (int)floor(ey); camOrigin[2] = (int)floor(ez);
    {
        HVertex *store = (HVertex *)dynRing[slot].contents;
        size_t capVerts = DYN_BUFFER_SIZE / sizeof(HVertex);
        McWorld *world = mc_session_world(session);
        HVertexBuf tmp;
        McBlockTarget target;
        McError err;

        memset(&tmp, 0, sizeof(tmp));
        tmp.origin[0] = camOrigin[0]; tmp.origin[1] = camOrigin[1]; tmp.origin[2] = camOrigin[2];
        for (i = 0; i < entityCount; i++) {
            McEntityState es;
            uint8_t r, g, bl;

            if (!mc_world_entity_state(world, entityIds[i], &es)) {
                entityIds[i--] = entityIds[--entityCount];
                continue;
            }
            if (!es.alive || fabs(es.x - ex) > 60.0 || fabs(es.z - ez) > 60.0 ||
                    fabs(es.y - ey) > 60.0) {
                continue;
            }
            if (es.type_id == PM_PLAYER_TYPE) {
                PmEnt *pe = pm_find(&pm, entityIds[i]);

                if (pe != NULL && pe->hasSprite && pe->a.init) continue;   /* drawn as a model below */
            }
            entity_color(es.type_id, &r, &g, &bl);
            hm_emit_box(mesher, &tmp, es.min_x, es.min_y, es.min_z, es.max_x, es.max_y,
                es.max_z, r, g, bl, 255);
        }
        mc_error_clear(&err);
        if (gotPosition && mc_local_player_pick(mc_session_player(session), &target, &err) &&
                target.hit) {
            hm_emit_outline(mesher, &tmp, target.x, target.y, target.z, target.x + 1,
                target.y + 1, target.z + 1, 0.0035);
        }
        playerStart = tmp.count;
        {
            int k;
            int32_t sky = 15, blk = 0;

            for (k = 0; k < pm.n; k++) {
                PmEnt *pe = &pm.ent[k];
                double pos[3];

                if (!pe->used || !pe->a.init || !pe->hasSprite || tmp.count + 400U > capVerts) continue;
                pos[0] = pm_lerpd(partial, pe->a.xo, pe->a.x);
                pos[1] = pm_lerpd(partial, pe->a.yo, pe->a.y);
                pos[2] = pm_lerpd(partial, pe->a.zo, pe->a.z);
                if (fabs(pos[0] - ex) > 60.0 || fabs(pos[1] - ey) > 60.0 || fabs(pos[2] - ez) > 60.0) continue;
                sky = 15; blk = 0;
                mc_world_light(world, (int32_t)floor(pos[0]), (int32_t)floor(pos[1] + 1.0), (int32_t)floor(pos[2]),
                    &sky, &blk);
                pm_emit_player(&tmp, &pm, pe, (float)partial, pos, 0, 0.0f, 0.0f, pe->pose == MC_POSE_SWIMMING, (int)sky,
                    (int)blk);
            }
            if (pm.hasLocal && pm.perspective != 0 && gotPosition && pm.local.a.init && pm.local.hasSprite &&
                    tmp.count + 400U <= capVerts) {
                sky = 15; blk = 0;
                mc_world_light(world, (int32_t)floor(playerPos[0]), (int32_t)floor(playerPos[1] + 1.0),
                    (int32_t)floor(playerPos[2]), &sky, &blk);
                pm_emit_player(&tmp, &pm, &pm.local, (float)partial, playerPos, 1, yaw, pitch,
                    (b.flags & MC_PLAYER_FLAG_IN_WATER) != 0U, (int)sky, (int)blk);
            }
        }
        if (tmp.count > capVerts) tmp.count = capVerts;
        if (playerStart > tmp.count) playerStart = tmp.count;
        if (tmp.count > 0U) memcpy(store, tmp.v, tmp.count * sizeof(HVertex));
        dyn = tmp;
        dyn.v = NULL;
        free(tmp.v);
    }

    enc = [cb renderCommandEncoderWithDescriptor:pass];
    [enc setCullMode:MTLCullModeNone];
    [enc setViewport:(MTLViewport){0, 0, (double)w, (double)h, 0.0, 1.0}];
    /* sky */
    [enc setRenderPipelineState:psSky];
    [enc setDepthStencilState:dsNone];
    [enc setFragmentBuffer:uniformRing offset:slot * 256U atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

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
        {
            /* boxes and the outline are opaque; the player models have cut-out skin layers */
            size_t from = pass_i == 0 ? 0U : playerStart;
            size_t to = pass_i == 0 ? playerStart : dyn.count;

            if (to > from) {
                float org[4];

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
    /* crosshair */
    {
        float px = 2.0f / (float)w, py = 2.0f / (float)h;
        float len = 9.0f, th = 1.0f;
        float p[12][2] = {
            {-len * px, -th * py}, {len * px, -th * py}, {len * px, th * py},
            {-len * px, -th * py}, {len * px, th * py}, {-len * px, th * py},
            {-th * px, -len * py}, {th * px, -len * py}, {th * px, len * py},
            {-th * px, -len * py}, {th * px, len * py}, {-th * px, len * py}
        };

        [enc setRenderPipelineState:psOverlay];
        [enc setDepthStencilState:dsNone];
        [enc setVertexBytes:p length:sizeof(p) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:12];
    }
    [enc endEncoding];
    if (drawable != nil) [cb presentDrawable:drawable];
    [statsLock lock];
    statVertices = vertices;
    statSections = (int)sections.count;
    statDrawn = (int)nvis;
    statDraws = draws;
    [statsLock unlock];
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
    frameSlot = (frameSlot + 1) % FRAMES_IN_FLIGHT;
    [self pumpGame];
    for (int k = 0; k < nrefresh; k++) {
        if (refresh[k].t <= cpu0) {
            int dx, dz, sy;

            for (dx = -1; dx <= 1; dx++) {
                for (dz = -1; dz <= 1; dz++) {
                    for (sy = MIN_SECTION; sy < MAX_SECTION; sy++) {
                        [self markSection:refresh[k].cx + dx y:sy z:refresh[k].cz + dz];
                    }
                }
            }
            refresh[k] = refresh[--nrefresh];
            k--;
        }
    }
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
    cb = [queue commandBuffer];
    [self uploadAtlas:cb];
    [self installResults];
    [self renderToPass:pass width:w height:h drawable:drawable commandBuffer:cb];
    {
        dispatch_semaphore_t sem = inflightSemaphore;

        [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
            double gpu = (done.GPUEndTime - done.GPUStartTime) * 1000.0;

            [self->statsLock lock];
            samples_add(&self->gpuSamples, gpu);
            [self->statsLock unlock];
            dispatch_semaphore_signal(sem);
        }];
    }
    [statsLock lock];
    samples_add(&cpuSamples, (now_seconds() - cpu0) * 1000.0);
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
    double deadline = now_seconds() + 90.0, settled = 0.0;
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
    pass.depthAttachment.clearDepth = 1.0;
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
            if (gotPosition && pending == 0 && ticks > 40) {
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
    fprintf(stderr, "render: wrote %s (%lux%lu, %d frames, %lu sections, player %.2f %.2f %.2f yaw %.1f pitch %.1f)\n",
        opt.screenshot, (unsigned long)w, (unsigned long)h, rendered, (unsigned long)sections.count,
        curState.x, curState.y, curState.z, (double)yaw, (double)pitch);
    return 0;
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

    if (e.keyCode == 53) { [en releaseMouse]; return; }   /* Esc */
    if (e.keyCode == 96) {                                /* F5: Options.cameraType.cycle() */
        if (!e.isARepeat) en->pm.perspective = (en->pm.perspective + 1) % 3;
        return;
    }
    if (e.keyCode < 256) en->keys[e.keyCode] = YES;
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

- (void)look:(NSEvent *)e
{
    HighEngine *en = self.engine;

    if (!en->captured) return;
    en->yaw += (float)e.deltaX * 0.15f;
    en->pitch += (float)e.deltaY * 0.15f;
    if (en->pitch > 90.0f) en->pitch = 90.0f;
    if (en->pitch < -90.0f) en->pitch = -90.0f;
    if (en->yaw > 360.0f) en->yaw -= 360.0f;
    if (en->yaw < -360.0f) en->yaw += 360.0f;
}

- (void)mouseMoved:(NSEvent *)e { [self look:e]; }
- (void)mouseDragged:(NSEvent *)e { [self look:e]; }
- (void)rightMouseDragged:(NSEvent *)e { [self look:e]; }

- (void)mouseDown:(NSEvent *)e
{
    HighEngine *en = self.engine;

    (void)e;
    if (!en->captured) { [en captureMouse]; return; }
    en->mouseLeft = YES;
}

- (void)mouseUp:(NSEvent *)e { (void)e; self.engine->mouseLeft = NO; }
- (void)rightMouseDown:(NSEvent *)e { (void)e; if (self.engine->captured) self.engine->mouseRight = YES; }
- (void)rightMouseUp:(NSEvent *)e { (void)e; self.engine->mouseRight = NO; }

@end

/* ---- main ---- */

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s --connect HOST:PORT [--name NAME] [--assets DIR] [--distance CHUNKS] [--stats]\n"
        "       %s --connect HOST:PORT --screenshot OUT.png [--frames N] [--size WxH]\n"
        "          [--yaw DEG] [--pitch DEG] [--hold wasdjkc]  (dev: keys held for the run)\n"
        "          [--perspective 0|1|2]  (0 first person, 1 third person back, 2 third person front)\n"
        "Connects to a 26.3 server in offline mode. Click the window to capture the mouse,\n"
        "Esc releases it. WASD move, Space jump, Shift sneak, Ctrl sprint, left/right click\n"
        "attack/use. Assets: --assets DIR, ./assets or $MC_ASSETS.\n", prog, prog);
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
        else if (strcmp(a, "--frames") == 0 && more) opt.frames = atoi(argv[++i]);
        else if (strcmp(a, "--perspective") == 0 && more) opt.perspective = atoi(argv[++i]) % 3;
        else if (strcmp(a, "--distance") == 0 && more) opt.distance = atoi(argv[++i]);
        else if (strcmp(a, "--yaw") == 0 && more) { opt.yaw = (float)atof(argv[++i]); opt.has_yaw = 1; }
        else if (strcmp(a, "--pitch") == 0 && more) { opt.pitch = (float)atof(argv[++i]); opt.has_pitch = 1; }
        else if (strcmp(a, "--size") == 0 && more) {
            if (sscanf(argv[++i], "%dx%d", &opt.width, &opt.height) != 2) { usage(argv[0]); return 2; }
        } else if (strcmp(a, "--hold") == 0 && more) opt.hold = argv[++i];
        else if (strcmp(a, "--stats") == 0) opt.stats = 1;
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
            view.clearColor = MTLClearColorMake(0.753, 0.847, 1.0, 1.0);
            view.delegate = engine;
            view.preferredFramesPerSecond = 120;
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
