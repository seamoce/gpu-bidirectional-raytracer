/* Unit tests for src/host/cli_options.c. */
#include <string.h>
#include "host/cli_options.h"

#include "test_framework.h"

TEST(cli_defaults_and_flags)
{
	CliOptions o;
	char error[128] = "";
	cli_options_set_defaults(&o);
	char* argv[] = {"prog", "--width", "320", "--height", "200", "--spp", "8", "--seed", "7",
	                "--light-depth", "4", "--out", "x.ppm", "--headless", "scene.scn"};
	EXPECT_EQ_INT(0, cli_options_parse((int)(sizeof(argv) / sizeof(argv[0])), argv, &o, error, sizeof(error)));
	EXPECT_EQ_INT(320, o.render.width);
	EXPECT_EQ_INT(200, o.render.height);
	EXPECT_EQ_INT(8, o.samples);
	EXPECT_EQ_INT(7, o.render.seed);
	EXPECT_EQ_INT(4, o.render.max_light_depth);
	EXPECT_TRUE(o.headless);
	EXPECT_TRUE(strcmp(o.output_path, "x.ppm") == 0);
	EXPECT_TRUE(strcmp(o.scene_path, "scene.scn") == 0);
}

TEST(cli_accepts_legacy_positional_form)
{
	CliOptions o;
	char error[128] = "";
	cli_options_set_defaults(&o);
	char* argv[] = {"prog", "800", "600", "cornell.scn"};
	EXPECT_EQ_INT(0, cli_options_parse(4, argv, &o, error, sizeof(error)));
	EXPECT_EQ_INT(800, o.render.width);
	EXPECT_EQ_INT(600, o.render.height);
	EXPECT_TRUE(strcmp(o.scene_path, "cornell.scn") == 0);
}

TEST(cli_rejects_bad_input)
{
	char error[128];
	char* bad_number[] = {"prog", "--width", "-5"};
	char* missing_value[] = {"prog", "--spp"};
	char* unknown[] = {"prog", "--fast"};
	char* two_positional[] = {"prog", "a", "b"};
	char** cases[] = {bad_number, missing_value, unknown, two_positional};
	int counts[] = {3, 2, 2, 3};
	for (int i = 0; i < 4; ++i)
	{
		CliOptions o;
		cli_options_set_defaults(&o);
		error[0] = '\0';
		EXPECT_EQ_INT(-1, cli_options_parse(counts[i], cases[i], &o, error, sizeof(error)));
		EXPECT_TRUE(error[0] != '\0');
	}
}

const TestSuite cli_options_suite = TEST_SUITE("cli_options",
                                               TEST_CASE(cli_defaults_and_flags),
                                               TEST_CASE(cli_accepts_legacy_positional_form),
                                               TEST_CASE(cli_rejects_bad_input));
