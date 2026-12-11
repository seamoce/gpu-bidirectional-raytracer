/* Test runner: one suite per module, in dependency order. */
#include <stdio.h>
#include <string.h>

#include "test_framework.h"

extern const TestSuite rt_vec3_suite;
extern const TestSuite rt_rng_suite;
extern const TestSuite rt_geometry_suite;
extern const TestSuite rt_sampling_suite;
extern const TestSuite rt_scattering_suite;
extern const TestSuite rt_camera_suite;
extern const TestSuite rt_film_suite;
extern const TestSuite rt_integrator_suite;
extern const TestSuite scene_suite;
extern const TestSuite scene_loader_suite;
extern const TestSuite camera_rig_suite;
extern const TestSuite translation_gizmo_suite;
extern const TestSuite render_config_suite;
extern const TestSuite cli_options_suite;
extern const TestSuite image_writer_suite;
extern const TestSuite cpu_path_tracer_suite;

int main(int argc, char** argv)
{
	const TestSuite* suites[] = {
	    &rt_vec3_suite,
	    &rt_rng_suite,
	    &rt_geometry_suite,
	    &rt_sampling_suite,
	    &rt_scattering_suite,
	    &rt_camera_suite,
	    &rt_film_suite,
	    &rt_integrator_suite,
	    &scene_suite,
	    &scene_loader_suite,
	    &camera_rig_suite,
	    &translation_gizmo_suite,
	    &render_config_suite,
	    &cli_options_suite,
	    &image_writer_suite,
	    &cpu_path_tracer_suite,
	};
	const char* filter = argc > 1 ? argv[1] : NULL; /* optional substring filter */

	int tests = 0, failed = 0;
	for (size_t s = 0; s < sizeof(suites) / sizeof(suites[0]); ++s)
	{
		const TestSuite* suite = suites[s];
		int printed_header = 0;
		for (int i = 0; i < suite->case_count; ++i)
		{
			const TestCase* tc = &suite->cases[i];
			if (filter && !strstr(tc->name, filter) && !strstr(suite->name, filter))
				continue;
			if (!printed_header++)
				printf("%s\n", suite->name);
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
