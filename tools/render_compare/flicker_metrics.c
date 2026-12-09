/* Temporal stability metrics for a numbered PNG sequence (flicker_metrics.c).
 *
 *   cc -O2 -o flicker_metrics flicker_metrics.c -lz -lm
 *   flicker_metrics PREFIX COUNT PITCH [HORIZON_BAND_ONLY]
 *
 * Reads PREFIX000.png .. PREFIX(COUNT-1).png (8-bit RGB/RGBA, equal size) taken with the camera at
 * eye height 1.62, vertical FOV 70 degrees and the given pitch, and prints one line per band:
 *
 *   band     rows of the image whose ground point is at a distance in the band (near < 6 blocks,
 *            mid 6..16, far > 16, up to the horizon) or above the horizon ("top": sky and the
 *            parts of plants that stand above it)
 *   blip     per million pixels and frame: pixels that differ strongly (max channel > 48) from both
 *            temporal neighbours while the neighbours agree (< 16): an A-B-A flash
 *   chg      per cent of pixels whose max channel changed by more than 24 between two frames
 *   mad      mean absolute channel change between consecutive frames (0..255)
 *   cov      per cent of pixels that are plant coloured (green, yellow, red: g-b > 25 or r-b > 40)
 *   cov2     RMS of the second difference of the coverage, in pixels per 100000 of the band
 *
 * Nothing here depends on the renderer: the same program reads the real client's and our frames. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint8_t *read_png(const char *path, int *pw, int *ph)
{
    FILE *f = fopen(path, "rb");
    uint8_t *file, *idat = NULL, *raw, *out, *prev;
    long n, pos = 8;
    size_t idat_len = 0;
    int w = 0, h = 0, ct = 2, bpp, y, x;
    uLongf rawlen;

    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    file = malloc((size_t)n);
    if (fread(file, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(file); return NULL; }
    fclose(f);
    while (pos + 12 <= n) {
        uint32_t len = (uint32_t)file[pos] << 24 | (uint32_t)file[pos + 1] << 16 |
                       (uint32_t)file[pos + 2] << 8 | file[pos + 3];
        const uint8_t *type = file + pos + 4, *d = file + pos + 8;

        if (memcmp(type, "IHDR", 4) == 0) {
            w = (int)((uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3]);
            h = (int)((uint32_t)d[4] << 24 | (uint32_t)d[5] << 16 | (uint32_t)d[6] << 8 | d[7]);
            ct = d[9];
        } else if (memcmp(type, "IDAT", 4) == 0) {
            idat = realloc(idat, idat_len + len);
            memcpy(idat + idat_len, d, len);
            idat_len += len;
        }
        pos += 12 + (long)len;
    }
    free(file);
    bpp = ct == 6 ? 4 : 3;
    rawlen = (uLongf)h * (uLongf)(1 + w * bpp);
    raw = malloc(rawlen);
    if (uncompress(raw, &rawlen, idat, (uLong)idat_len) != Z_OK) { free(raw); free(idat); return NULL; }
    free(idat);
    out = malloc((size_t)w * (size_t)h * 3U);
    prev = calloc((size_t)w * (size_t)bpp, 1);
    for (y = 0; y < h; y++) {
        uint8_t *line = raw + (size_t)y * (size_t)(1 + w * bpp) + 1;
        int f_ = line[-1], i, st = w * bpp;

        for (i = 0; i < st; i++) {
            int a = i >= bpp ? line[i - bpp] : 0, b = prev[i], c = i >= bpp ? prev[i - bpp] : 0, v = line[i];

            if (f_ == 1) v += a;
            else if (f_ == 2) v += b;
            else if (f_ == 3) v += (a + b) >> 1;
            else if (f_ == 4) {
                int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);

                v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
            }
            line[i] = (uint8_t)v;
        }
        memcpy(prev, line, (size_t)st);
        for (x = 0; x < w; x++) memcpy(out + ((size_t)y * (size_t)w + (size_t)x) * 3U, line + x * bpp, 3);
    }
    free(prev);
    free(raw);
    *pw = w;
    *ph = h;
    return out;
}

static int maxdiff(const uint8_t *a, const uint8_t *b)
{
    int d0 = abs(a[0] - b[0]), d1 = abs(a[1] - b[1]), d2 = abs(a[2] - b[2]);

    return d0 > d1 ? (d0 > d2 ? d0 : d2) : (d1 > d2 ? d1 : d2);
}

int main(int argc, char **argv)
{
    const char *prefix;
    int count, w = 0, h = 0, t, nb = 4, b, y, x;
    double pitch, fpx;
    uint8_t **fr;
    int *band;   /* per row: 0 near, 1 mid, 2 far, 3 top, -1 none */
    double blips[4] = {0}, chg[4] = {0}, mad[4] = {0}, npx[4] = {0}, npairs[4] = {0};
    double covs[64][4];
    static const char *names[4] = {"near", "mid", "far", "top"};

    if (argc < 4) { fprintf(stderr, "usage: flicker_metrics PREFIX COUNT PITCH\n"); return 2; }
    prefix = argv[1];
    count = atoi(argv[2]);
    pitch = atof(argv[3]);
    if (count > 64 || count < 3) { fprintf(stderr, "COUNT 3..64\n"); return 2; }
    fr = calloc((size_t)count, sizeof(*fr));
    for (t = 0; t < count; t++) {
        char path[1024];
        int cw, ch;

        snprintf(path, sizeof(path), "%s%03d.png", prefix, t);
        fr[t] = read_png(path, &cw, &ch);
        if (fr[t] == NULL) { fprintf(stderr, "cannot read %s\n", path); return 1; }
        if (t == 0) { w = cw; h = ch; }
        else if (cw != w || ch != h) { fprintf(stderr, "size mismatch %s\n", path); return 1; }
    }
    fpx = (h / 2.0) / tan(35.0 * M_PI / 180.0);
    band = malloc((size_t)h * sizeof(int));
    for (y = 0; y < h; y++) {
        double dep = pitch + atan(((double)y + 0.5 - h / 2.0) / fpx) * 180.0 / M_PI;

        if (dep <= 0.2) band[y] = 3;
        else {
            double d = 1.62 / tan(dep * M_PI / 180.0);

            band[y] = d < 6.0 ? 0 : (d < 16.0 ? 1 : 2);
        }
    }
    for (y = 0; y < h; y++) npx[band[y]] += w;
    memset(covs, 0, sizeof(covs));
    for (t = 0; t < count; t++) {
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const uint8_t *p = fr[t] + ((size_t)y * (size_t)w + (size_t)x) * 3U;

                if (p[1] - p[2] > 25 || p[0] - p[2] > 40) covs[t][band[y]] += 1.0;
            }
        }
        if (t + 1 < count) {
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    size_t o = ((size_t)y * (size_t)w + (size_t)x) * 3U;
                    int d = maxdiff(fr[t] + o, fr[t + 1] + o);

                    mad[band[y]] += (abs(fr[t][o] - fr[t + 1][o]) + abs(fr[t][o + 1] - fr[t + 1][o + 1]) +
                                     abs(fr[t][o + 2] - fr[t + 1][o + 2])) / 3.0;
                    if (d > 24) chg[band[y]] += 1.0;
                }
            }
            for (b = 0; b < nb; b++) npairs[b] += 1.0;
        }
        if (t >= 1 && t + 1 < count) {
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    size_t o = ((size_t)y * (size_t)w + (size_t)x) * 3U;

                    if (maxdiff(fr[t] + o, fr[t - 1] + o) > 48 && maxdiff(fr[t] + o, fr[t + 1] + o) > 48 &&
                            maxdiff(fr[t - 1] + o, fr[t + 1] + o) < 16) {
                        blips[band[y]] += 1.0;
                    }
                }
            }
        }
    }
    printf("%-5s %10s %9s %8s %7s %10s\n", "band", "blip/Mpx", "chg%", "mad", "cov%", "cov2/1e5");
    for (b = 0; b < nb; b++) {
        double s2 = 0.0, cmean = 0.0;

        for (t = 0; t < count; t++) cmean += covs[t][b];
        cmean /= count;
        for (t = 1; t + 1 < count; t++) {
            double d2 = covs[t + 1][b] - 2.0 * covs[t][b] + covs[t - 1][b];

            s2 += d2 * d2;
        }
        s2 = sqrt(s2 / (count - 2));
        printf("%-5s %10.1f %9.4f %8.4f %7.2f %10.1f\n", names[b],
               blips[b] / (npx[b] * (count - 2)) * 1e6, 100.0 * chg[b] / (npx[b] * npairs[b]),
               mad[b] / (npx[b] * npairs[b]), 100.0 * cmean / npx[b], s2 / npx[b] * 1e5);
    }
    return 0;
}
