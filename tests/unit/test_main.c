#include <stdio.h>
#include <string.h>

#include "test_framework.h"

extern const TestSuite vec3_suite;
extern const TestSuite rng_suite;
extern const TestSuite geometry_suite;
extern const TestSuite sampling_suite;
extern const TestSuite scattering_suite;
extern const TestSuite camera_suite;
extern const TestSuite film_suite;
extern const TestSuite integrator_suite;
extern const TestSuite scene_suite;
extern const TestSuite camera_rig_suite;
extern const TestSuite cli_options_suite;
extern const TestSuite image_io_suite;
extern const TestSuite cpu_renderer_suite;

int main(int argc, char** argv)
{
	const TestSuite* suites[] = {
	    &vec3_suite,
	    &rng_suite,
	    &geometry_suite,
	    &sampling_suite,
	    &scattering_suite,
	    &camera_suite,
	    &film_suite,
	    &integrator_suite,
	    &scene_suite,
	    &camera_rig_suite,
	    &cli_options_suite,
	    &image_io_suite,
	    &cpu_renderer_suite,
	};
	const char* filter = argc > 1 ? argv[1] : NULL; /* optional substring filter */

	int tests = 0, failed = 0;
	for (size_t s = 0; s < sizeof(suites) / sizeof(suites[0]); ++s)
	{
		const TestSuite* suite = suites[s];
		printf("%s\n", suite->name);
		for (int i = 0; i < suite->case_count; ++i)
		{
			const TestCase* tc = &suite->cases[i];
			if (filter && !strstr(tc->name, filter) && !strstr(suite->name, filter))
				continue;
			TestContext ctx = {0, tc->name};
			tc->run(&ctx);
			++tests;
			if (ctx.failures)
				++failed;
			printf("  %s %s\n", ctx.failures ? "FAIL" : "ok  ", tc->name);
		}
	}
	printf("\n%d tests, %d failed\n", tests, failed);
	return failed ? 1 : 0;
}
