// ANetFLIGHT -- pictures for SyncTERM.  See pic.h.
#include "pic.h"

#include <math.h>
#include <string.h>

#include <vector>

#include "encoder/enc_file.h"
#include "encoder/image.h"

const uint8_t *pic_encode(const uint8_t *rgb, int w, int h, float distance, size_t *size)
{
    static std::vector<uint8_t> out;
    static float lin[256];
    static bool built = false;
    *size = 0;
    if (w <= 0 || h <= 0) return NULL;
    if (!built) {                                  /* the encoder wants linear light */
        for (int i = 0; i < 256; i++) {
            double v = i / 255.0;
            lin[i] = (float)(v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4));
        }
        built = true;
    }
    jxl::Image3F im((size_t)w, (size_t)h);
    for (int y = 0; y < h; y++) {
        const uint8_t *p = rgb + (size_t)y * (size_t)w * 3;
        float *r = im.PlaneRow(0, (size_t)y), *g = im.PlaneRow(1, (size_t)y), *b = im.PlaneRow(2, (size_t)y);
        for (int x = 0; x < w; x++, p += 3) { r[x] = lin[p[0]]; g[x] = lin[p[1]]; b[x] = lin[p[2]]; }
    }
    out.clear();
    if (!jxl::EncodeFile(im, distance, &out) || out.empty()) return NULL;
    *size = out.size();
    return out.data();
}
