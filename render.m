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

typedef struct {
    char *name;
    MTex *tex;
    int ntex;
    MElem *el;
    int nel;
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
    s->u0 = (float)s->x / (float)ATLAS_SIZE;
    s->v0 = (float)s->y / (float)ATLAS_SIZE;
    s->u1 = (float)(s->x + w) / (float)ATLAS_SIZE;
    s->v1 = (float)(s->y + h) / (float)ATLAS_SIZE;
    m->version++;
    if (s->y + ch * 16 > m->used_height) m->used_height = s->y + ch * 16;
    return s;
}

/* Animation strip of a texture (name.png.mcmeta): the size of one frame and
 * the position of the frame the animation starts with. Returns 1 when the
 * texture is animated. A texture without such a file is used whole. */
static int sprite_animation(const HMesher *m, const char *name, int iw, int ih, int *fw,
    int *fh, int *fx, int *fy)
{
    char rel[512];
    size_t n = 0;
    uint8_t *data;
    HJson *j;
    const HJson *anim, *frames;
    int w, h, index = 0, cols, idx_x, idx_y;

    snprintf(rel, sizeof(rel), "textures/%s.png.mcmeta", name);
    data = read_asset(m, rel, &n);
    if (data == NULL) return 0;
    j = hjson_parse((const char *)data, n);
    free(data);
    anim = hjson_get(j, "animation");
    if (anim == NULL) { hjson_free(j); return 0; }
    w = (int)hjson_num(hjson_get(anim, "width"), 0.0);
    h = (int)hjson_num(hjson_get(anim, "height"), 0.0);
    if (w <= 0 && h <= 0) { w = iw; h = iw < ih ? iw : ih; }
    else if (w <= 0) w = iw;
    else if (h <= 0) h = ih < w ? ih : w;
    if (w > iw) w = iw;
    if (h > ih) h = ih;
    frames = hjson_get(anim, "frames");
    if (frames != NULL && frames->type == HJ_ARR && frames->count > 0U) {
        const HJson *f0 = hjson_at(frames, 0);

        index = (int)hjson_num(f0->type == HJ_OBJ ? hjson_get(f0, "index") : f0, 0.0);
    }
    cols = iw / w;
    if (cols < 1) cols = 1;
    idx_x = index % cols;
    idx_y = index / cols;
    if ((idx_y + 1) * h > ih) { idx_x = 0; idx_y = 0; }
    *fw = w;
    *fh = h;
    *fx = idx_x * w;
    *fy = idx_y * h;
    hjson_free(j);
    return 1;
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
        int fw, fh, fx, fy;

        if (sprite_animation(m, name, img.width, img.height, &fw, &fh, &fx, &fy)) {
            /* animated strips: keep the first frame, cropped to the frame size */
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
                if (s != NULL) s->animated = 1;
                himage_free(&img);
                return s != NULL ? s : &m->sprites[0];
            }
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
    if (strcmp(name, "water") == 0) { bs->fluid = 1; bs->empty = 1; return bs; }
    if (strcmp(name, "lava") == 0) { bs->fluid = 2; bs->empty = 1; return bs; }
    {
        const char *wl = hb_prop(m->blocks, state, "waterlogged");

        if ((wl != NULL && strcmp(wl, "true") == 0) || is_water_plant(name)) bs->fluid = 1;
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

        nb = nst >= 0 ? state_get(m, nst) : NULL;
        if (nst >= 0 && nb == NULL) continue;
        if (nb != NULL && nb->fluid == fluid) continue;
        if (nb != NULL && (nb->occ & (1 << OPP[d])) != 0) continue;
        if (d == D_UP || d == D_DOWN) {
            fluid_quad(m, out, still, d, from, to, uv_full, rgb, layer, sky, blk, wx, wy, wz);
        } else {
            uv[0] = 0.0f; uv[1] = (1.0f - height) * 16.0f; uv[2] = 8.0f; uv[3] = 16.0f;
            fluid_quad(m, out, flow, d, from, to, uv, rgb, layer, sky, blk, wx, wy, wz);
        }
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
    HA_ANIMATED = 1 << 9,    /* uses an animated texture, the first frame is drawn */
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
    fprintf(out, "  stand-in %d, nothing to draw on purpose %d, animated (first frame) %d, ok %d\n",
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
    fprintf(out, "\nanimated textures drawn as their first frame (cropped to the frame size):\n");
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
        /* hm_light_brightness in the mesher: the curve above an ambient floor */
        float v = l / (4.0 - 3.0 * l);
        float g = 1.0 - pow(1.0 - v, 4.0);
        return 0.05 + 0.95 * mix(v, g, gamma);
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
#define PKT_REMOVE_ENTITIES 78
#define PKT_SECTION_BLOCKS_UPDATE 86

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
    int distance;
    int width, height;
    int has_yaw, has_pitch;
    float yaw, pitch;
    const char *hold;    /* dev: keys held for the whole run, e.g. "w", "wc" (c = ctrl) */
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
    struct { double prev[3], cur[3]; long tick; } entTrack[4096];   /* parallel to entityIds */

    Samples cpuSamples, gpuSamples, meshSamples, snapSamples, meshAll, snapAll;
    double lastFrameTime;
    int lightCursor;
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
- (int)runAudit;
@end

static void engine_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size);

@implementation HighEngine

- (instancetype)initWithOptions:(Options)options
{
    self = [super init];
    if (self != nil) {
        opt = options;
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

    if (state != MC_STATE_PLAY) return;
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
            entityIds[entityCount++] = eid;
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

    if (partial > 1.0) partial = 1.0;
    if (partial < 0.0) partial = 0.0;
    if (!gotPosition) { a = b; }
    ex = a.x + (b.x - a.x) * partial;
    ey = a.y + (b.y - a.y) * partial;
    ez = a.z + (b.z - a.z) * partial;
    if ((b.flags & MC_PLAYER_FLAG_CROUCHING) != 0U) eye = 1.27;
    if ((b.flags & MC_PLAYER_FLAG_SWIMMING) != 0U) eye = 0.4;
    ey += eye;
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
            double bb[6], box[6], d[3];
            int32_t sky = 15, blk = 0;
            int k;

            if (!mc_world_entity_state(world, entityIds[i], &es)) {
                entityIds[i] = entityIds[--entityCount];
                entTrack[i] = entTrack[entityCount];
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
            for (k = 0; k < 3; k++) {
                d[k] = entTrack[i].prev[k] + (entTrack[i].cur[k] - entTrack[i].prev[k]) * partial -
                    entTrack[i].cur[k];
            }
            if (!es.alive || !hm_entity_boxed(es.type_id) || fabs(es.x - ex) > 60.0 ||
                    fabs(es.z - ez) > 60.0 || fabs(es.y - ey) > 60.0) {
                continue;
            }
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
        }
        mc_error_clear(&err);
        if (gotPosition && mc_local_player_pick(mc_session_player(session), &target, &err) &&
                target.hit) {
            hm_emit_outline(mesher, &tmp, target.x, target.y, target.z, target.x + 1,
                target.y + 1, target.z + 1, 0.0035);
        }
        if (tmp.count > capVerts) tmp.count = capVerts;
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
        if (pass_i == 0 && dyn.count > 0U) {
            float org[4];

            org[0] = (float)((double)camOrigin[0] - ex);
            org[1] = (float)((double)camOrigin[1] - ey);
            org[2] = (float)((double)camOrigin[2] - ez);
            org[3] = 0.0f;
            [enc setVertexBytes:org length:sizeof(org) atIndex:2];
            [enc setVertexBuffer:dynRing[slot] offset:0 atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                indexCount:(NSUInteger)(dyn.count / 4U) * 6U indexType:MTLIndexTypeUInt32
                indexBuffer:indexBuffer indexBufferOffset:0];
            draws++;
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

    if (e.keyCode == 53) { [en releaseMouse]; return; }   /* Esc */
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
        "       %s --connect HOST:PORT --audit REPORT.txt [--distance CHUNKS]  (block audit of the world)\n"
        "       %s --connect HOST:PORT --screenshot OUT.png [--frames N] [--size WxH]\n"
        "          [--yaw DEG] [--pitch DEG] [--hold wasdjkc]  (dev: keys held for the run)\n"
        "Connects to a 26.3 server in offline mode. Click the window to capture the mouse,\n"
        "Esc releases it. WASD move, Space jump, Shift sneak, Ctrl sprint, left/right click\n"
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
