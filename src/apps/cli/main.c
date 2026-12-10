/*
 * bdpt-cpu - headless CPU reference renderer.
 *
 * Runs exactly the same integrator as the GPU backends, so its output is a
 * reference image for them, and it lets the renderer run on any machine.
 */
#include <stdio.h>
#include <stdlib.h>

#include "apps/common/app_common.h"
#include "backends/cpu/cpu_path_tracer.h"

int main(int argc, char** argv)
{
	CliOptions options;
	Scene scene;
	int status = app_init(argc, argv, &options, &scene);
	if (status != APP_CONTINUE)
		return status;

	CpuPathTracer tracer;
	if (cpu_path_tracer_create(&tracer, &scene, &options.render) != 0)
	{
		scene_destroy(&scene);
		fprintf(stderr, "error: out of memory\n");
		return EXIT_FAILURE;
	}

	double start = app_seconds_now();
	for (uint32_t i = 0; i < options.samples; ++i)
	{
		cpu_path_tracer_render_frame(&tracer);
		app_report_progress(i + 1, options.samples);
	}
	app_report_throughput(options.render.width, options.render.height, options.samples, app_seconds_now() - start);

	status = app_save_image(options.output_path, options.render.width, options.render.height, tracer.pixels);
	cpu_path_tracer_destroy(&tracer);
	scene_destroy(&scene);
	return status;
}
