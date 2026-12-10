/*
 * image_writer.h - writing rendered frames to disk.
 */
#ifndef HOST_IMAGE_WRITER_H
#define HOST_IMAGE_WRITER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Writes a binary PPM (P6). `pixels` holds width*height BGRA8 values as
 * produced by rt_film_pack_bgra8(), row 0 being the top of the image.
 * Returns 0 on success, -1 on I/O error.
 */
int image_writer_save_ppm(const char* path, uint32_t width, uint32_t height, const uint32_t* pixels);

#ifdef __cplusplus
}
#endif

#endif /* HOST_IMAGE_WRITER_H */
