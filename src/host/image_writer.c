#include "image_writer.h"

#include <stdio.h>
#include <stdlib.h>

int image_writer_save_ppm(const char* path, uint32_t width, uint32_t height, const uint32_t* pixels)
{
	FILE* file = fopen(path, "wb");
	if (!file)
		return -1;

	int ok = fprintf(file, "P6\n%u %u\n255\n", width, height) > 0;
	unsigned char* row = (unsigned char*)malloc((size_t)width * 3u);
	ok = ok && row != NULL;

	for (uint32_t y = 0; ok && y < height; ++y)
	{
		for (uint32_t x = 0; x < width; ++x)
		{
			uint32_t bgra = pixels[(size_t)y * width + x];
			row[x * 3 + 0] = (unsigned char)((bgra >> 16) & 0xFFu); /* R */
			row[x * 3 + 1] = (unsigned char)((bgra >> 8) & 0xFFu);  /* G */
			row[x * 3 + 2] = (unsigned char)(bgra & 0xFFu);         /* B */
		}
		ok = fwrite(row, 3, width, file) == width;
	}

	free(row);
	return (fclose(file) == 0 && ok) ? 0 : -1;
}
