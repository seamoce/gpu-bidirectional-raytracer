#include "app_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "host/image_writer.h"
#include "host/scene_loader.h"

int app_init(int argc, char** argv, CliOptions* options, Scene* scene)
{
	char error[256];
	cli_options_set_defaults(options);
	if (cli_options_parse(argc, argv, options, error, sizeof(error)) != 0)
	{
		fprintf(stderr, "error: %s\n\n", error);
		cli_options_print_usage(stderr, argv[0]);
		return EXIT_FAILURE;
	}
	if (options->show_help)
	{
		cli_options_print_usage(stdout, argv[0]);
		return EXIT_SUCCESS;
	}

	SceneStatus status = options->scene_path
	                         ? scene_loader_load_file(options->scene_path, scene, error, sizeof(error))
	                         : scene_loader_cornell_box(scene);
	if (status != SCENE_OK)
	{
		fprintf(stderr, "error: %s\n", options->scene_path ? error : "built-in scene is invalid");
		return EXIT_FAILURE;
	}
	return APP_CONTINUE;
}

double app_seconds_now(void)
{
	struct timespec ts;
	timespec_get(&ts, TIME_UTC);
	return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

void app_report_progress(uint32_t frames_done, uint32_t frames_total)
{
	fprintf(stderr, "\rpass %u/%u", frames_done, frames_total);
	if (frames_done == frames_total)
		fputc('\n', stderr);
}

void app_report_throughput(uint32_t width, uint32_t height, uint32_t samples, double seconds)
{
	fprintf(stderr, "rendered %ux%u @ %u spp in %.2fs (%.2f Msamples/s)\n", width, height, samples, seconds,
	        (double)width * height * samples / seconds / 1e6);
}

int app_save_image(const char* path, uint32_t width, uint32_t height, const uint32_t* bgra_pixels)
{
	if (image_writer_save_ppm(path, width, height, bgra_pixels) != 0)
	{
		fprintf(stderr, "error: cannot write '%s'\n", path);
		return EXIT_FAILURE;
	}
	fprintf(stderr, "saved %s\n", path);
	return EXIT_SUCCESS;
}
