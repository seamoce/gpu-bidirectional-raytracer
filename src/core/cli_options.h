/*
 * cli_options.h - command line parsing shared by the renderer executables.
 */
#ifndef CORE_CLI_OPTIONS_H
#define CORE_CLI_OPTIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "render_config.h"

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct CliOptions
	{
		RenderConfig render;
		uint32_t samples;        /* samples per pixel to render before writing output */
		const char* scene_path;  /* NULL selects the built-in Cornell box */
		const char* output_path; /* image written when rendering finishes (or on 'p') */
		bool headless;           /* no window: render `samples` frames, save, exit */
		bool show_help;
	} CliOptions;

	void cli_options_set_defaults(CliOptions* options);

	/*
	 * Accepts
	 *   [options] [scene.scn]
	 *   [options] <width> <height> <scene.scn>      (legacy smallptCPU form)
	 * Returns 0 on success, -1 on error (message in `error`).
	 */
	int cli_options_parse(int argc, char** argv, CliOptions* options, char* error, size_t error_size);

	void cli_options_print_usage(FILE* stream, const char* program);

#ifdef __cplusplus
}
#endif

#endif /* CORE_CLI_OPTIONS_H */
