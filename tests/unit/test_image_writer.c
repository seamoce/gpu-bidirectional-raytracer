/* Unit tests for src/host/image_writer.c. */
#include <stdio.h>
#include <string.h>
#include "host/image_writer.h"
#include "kernel/rt_film.h"

#include "test_framework.h"

TEST(ppm_writer_emits_header_and_rgb)
{
	const char* path = "build/test_image.ppm";
	uint32_t pixels[2] = {rt_film_pack_bgra8(rt_vec3(1.f, 0.f, 0.f)), rt_film_pack_bgra8(rt_vec3(0.f, 0.f, 1.f))};
	EXPECT_EQ_INT(0, image_writer_save_ppm(path, 2, 1, pixels));

	unsigned char buffer[64];
	FILE* f = fopen(path, "rb");
	EXPECT_TRUE(f != NULL);
	if (!f)
		return;
	size_t n = fread(buffer, 1, sizeof(buffer), f);
	fclose(f);
	remove(path);

	const char header[] = "P6\n2 1\n255\n";
	EXPECT_EQ_INT(sizeof(header) - 1 + 6, n);
	EXPECT_TRUE(memcmp(buffer, header, sizeof(header) - 1) == 0);
	const unsigned char rgb[6] = {255, 0, 0, 0, 0, 255};
	EXPECT_TRUE(memcmp(buffer + sizeof(header) - 1, rgb, 6) == 0);
}

const TestSuite image_writer_suite = TEST_SUITE("image_writer",
                                                TEST_CASE(ppm_writer_emits_header_and_rgb));
