/* ANetFLIGHT -- pictures for SyncTERM: RGB pixels to a JPEG XL file in
 * memory (third_party/jxl_tiny). */
#ifndef ANF_PIC_H
#define ANF_PIC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* rgb: w x h x 3 bytes, sRGB.  distance: 1 looks lossless, bigger is smaller
 * and softer.  The result stays valid until the next call; NULL if it
 * couldn't be made. */
const uint8_t *pic_encode(const uint8_t *rgb, int w, int h, float distance, size_t *size);
#ifdef __cplusplus
}
#endif

#endif
