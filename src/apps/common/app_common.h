/*
 * app_common.h - start-up and reporting shared by the bdpt executables,
 * so each main() only contains what is specific to its backend.
 */
#ifndef APPS_COMMON_APP_COMMON_H
#define APPS_COMMON_APP_COMMON_H

#include <stdint.h>

#include "host/cli_options.h"
#include "host/scene.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_CONTINUE (-1)

/*
 * Parses the command line and loads the scene. Returns APP_CONTINUE when the
 * program should go on rendering, otherwise the exit code to return (after
 * printing help or an error). `scene` must be released with scene_destroy()
 * only when APP_CONTINUE is returned.
 */
int app_init(int argc, char** argv, CliOptions* options, Scene* scene);

double app_seconds_now(void);

void app_report_progress(uint32_t frames_done, uint32_t frames_total);
void app_report_throughput(uint32_t width, uint32_t height, uint32_t samples, double seconds);

/* Writes the image and reports it; returns an exit code. */
int app_save_image(const char* path, uint32_t width, uint32_t height, const uint32_t* bgra_pixels);

#ifdef __cplusplus
}
#endif

#endif /* APPS_COMMON_APP_COMMON_H */
