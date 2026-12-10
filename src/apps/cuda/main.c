/*
 * bdpt-cuda - headless CUDA renderer.
 *
 *   bdpt-cuda [options] [scene.scn]      renders --spp samples, saves --out
 */
#include <stdio.h>
#include <stdlib.h>

#include "apps/common/app_common.h"
#include "backends/cuda/cuda_path_tracer.h"
#include "host/camera_rig.h"

int main(int argc, char** argv)
{
	CliOptions options;
	Scene scene;
	int status = app_init(argc, argv, &options, &scene);
	if (status != APP_CONTINUE)
		return status;

	char error[256] = "";
	uint32_t* pixels = (uint32_t*)malloc(sizeof(uint32_t) * options.render.width * options.render.height);
	CudaPathTracer* tracer = pixels ? cuda_path_tracer_create(&options.render, error, sizeof(error)) : NULL;
	status = EXIT_FAILURE;

	if (!pixels)
		fprintf(stderr, "error: out of memory\n");
	else if (!tracer || cuda_path_tracer_upload_scene(tracer, &scene, error, sizeof(error)) != 0)
		fprintf(stderr, "error: %s\n", error);
	else
	{
		fprintf(stderr, "GPU: %s\n", cuda_path_tracer_device_name(tracer));
		CameraRig rig = {scene.camera_origin, scene.camera_target};
		cuda_path_tracer_set_camera(tracer, camera_rig_to_camera(&rig, options.render.width, options.render.height));

		double start = app_seconds_now();
		int ok = 1;
		for (uint32_t i = 0; ok && i < options.samples; ++i)
		{
			ok = cuda_path_tracer_render_frame(tracer, error, sizeof(error)) == 0;
			if (ok && ((i + 1) % 8 == 0 || i + 1 == options.samples))
			{
				/* Reading back synchronises, so progress and errors are reported as they happen. */
				ok = cuda_path_tracer_read_pixels(tracer, pixels, error, sizeof(error)) == 0;
				app_report_progress(i + 1, options.samples);
			}
		}
		if (!ok)
			fprintf(stderr, "\nerror: %s\n", error);
		else
		{
			app_report_throughput(options.render.width, options.render.height, options.samples, app_seconds_now() - start);
			status = app_save_image(options.output_path, options.render.width, options.render.height, pixels);
		}
	}

	cuda_path_tracer_destroy(tracer);
	free(pixels);
	scene_destroy(&scene);
	return status;
}
