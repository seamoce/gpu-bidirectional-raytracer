/*
 * smallpt_ref - headless CPU reference renderer.
 *
 * Runs exactly the same integrator as the Metal backend, so its output is a
 * golden image for comparing GPU results, and it lets the renderer be used
 * and tested on any machine.
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "core/cli_options.h"
#include "core/image_io.h"
#include "core/scene.h"
#include "cpu/cpu_renderer.h"

static double seconds_now(void)
{
	struct timespec ts;
	timespec_get(&ts, TIME_UTC);
	return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(int argc, char** argv)
{
	CliOptions options;
	char error[256];
	cli_options_set_defaults(&options);
	if (cli_options_parse(argc, argv, &options, error, sizeof(error)) != 0)
	{
		fprintf(stderr, "error: %s\n\n", error);
		cli_options_print_usage(stderr, argv[0]);
		return EXIT_FAILURE;
	}
	if (options.show_help)
	{
		cli_options_print_usage(stdout, argv[0]);
		return EXIT_SUCCESS;
	}

	Scene scene;
	SceneStatus status = options.scene_path
	                         ? scene_load_file(options.scene_path, &scene, error, sizeof(error))
	                         : scene_create_cornell_box(&scene);
	if (status != SCENE_OK)
	{
		fprintf(stderr, "error: %s\n", options.scene_path ? error : "built-in scene is invalid");
		return EXIT_FAILURE;
	}

	CpuRenderer renderer;
	if (cpu_renderer_create(&renderer, &scene, &options.render) != 0)
	{
		fprintf(stderr, "error: out of memory\n");
		scene_destroy(&scene);
		return EXIT_FAILURE;
	}

	double start = seconds_now();
	for (uint32_t i = 0; i < options.samples; ++i)
	{
		cpu_renderer_render_frame(&renderer);
		fprintf(stderr, "\rpass %u/%u", i + 1, options.samples);
	}
	double elapsed = seconds_now() - start;
	fprintf(stderr, "\nrendered %ux%u @ %u spp in %.2fs (%.2f Msamples/s)\n",
	        options.render.width, options.render.height, options.samples, elapsed,
	        (double)options.render.width * options.render.height * options.samples / elapsed / 1e6);

	int result = image_write_ppm(options.output_path, options.render.width, options.render.height,
	                             renderer.pixels);
	if (result != 0)
		fprintf(stderr, "error: cannot write '%s'\n", options.output_path);
	else
		fprintf(stderr, "saved %s\n", options.output_path);

	cpu_renderer_destroy(&renderer);
	scene_destroy(&scene);
	return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
