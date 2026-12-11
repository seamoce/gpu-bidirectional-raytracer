/*
 * bdpt-metal - Metal port of the bidirectional path tracer for macOS.
 *
 *   bdpt-metal [options] [scene.scn]              interactive window
 *   bdpt-metal --headless --spp 256 -o out.ppm    render to a file
 */
#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include "host/camera_rig.h"
#include "host/cli_options.h"
#include "apps/common/app_common.h"
#import "backends/metal/metal_path_tracer.h"
#import "render_window_controller.h"
#import "backends/metal/shader_compiler.h"

@interface AppDelegate : NSObject <NSApplicationDelegate>
@property(nonatomic, strong) RenderWindowController* renderWindow;
@end

@implementation AppDelegate
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender
{
	return YES;
}
@end

static int RunInteractive(MetalPathTracer* tracer, id<MTLLibrary> library, id<MTLCommandQueue> queue,
                          Scene* scene, const CliOptions* options)
{
	NSApplication* app = [NSApplication sharedApplication];
	app.activationPolicy = NSApplicationActivationPolicyRegular;
	/* NSApplication doesn't own its delegate; keep the window alive until run returns. */
	__attribute__((objc_precise_lifetime)) AppDelegate* delegate = [AppDelegate new];
	delegate.renderWindow = [[RenderWindowController alloc] initWithTracer:tracer library:library
	                                                               queue:queue scene:scene options:options];
	app.delegate = delegate;
	[delegate.renderWindow present];
	[app activateIgnoringOtherApps:YES];
	[app run];
	return EXIT_SUCCESS;
}

static int RunHeadless(MetalPathTracer* tracer, id<MTLCommandQueue> queue, const CliOptions* options)
{
	const uint32_t batch = 8; /* frames in flight between waits */
	NSMutableArray<id<MTLCommandBuffer>>* inFlight = [NSMutableArray array];
	double start = app_seconds_now();

	for (uint32_t i = 0; i < options->samples; ++i)
	{
		id<MTLCommandBuffer> commandBuffer = [queue commandBuffer];
		[tracer encodeFrameToCommandBuffer:commandBuffer];
		[commandBuffer commit];
		[inFlight addObject:commandBuffer];

		if (inFlight.count == batch || i + 1 == options->samples)
		{
			[inFlight.lastObject waitUntilCompleted];
			for (id<MTLCommandBuffer> done in inFlight)
			{
				if (done.status == MTLCommandBufferStatusError)
				{
					fprintf(stderr, "\nGPU error: %s\n", done.error.localizedDescription.UTF8String);
					return EXIT_FAILURE;
				}
			}
			[inFlight removeAllObjects];
			app_report_progress(i + 1, options->samples);
		}
	}

	app_report_throughput(tracer.width, tracer.height, options->samples, app_seconds_now() - start);
	return app_save_image(options->output_path, tracer.width, tracer.height,
	                      (const uint32_t*)tracer.pixelBuffer.contents);
}

int main(int argc, char** argv)
{
	@autoreleasepool
	{
		CliOptions options;
		Scene scene;
		int status = app_init(argc, argv, &options, &scene);
		if (status != APP_CONTINUE)
			return status;

		id<MTLDevice> device = MTLCreateSystemDefaultDevice();
		if (!device)
		{
			fprintf(stderr, "error: no Metal device available\n");
			return EXIT_FAILURE;
		}
		printf("GPU: %s\n", device.name.UTF8String);

		NSString* sourceRoot = RTFindSourceRoot();
		if (!sourceRoot)
		{
			fprintf(stderr, "error: shader sources not found; run from the repository root or set RT_SOURCE_ROOT\n");
			return EXIT_FAILURE;
		}

		NSError* error = nil;
		id<MTLLibrary> library = RTCompileShaderLibrary(device, sourceRoot, &error);
		MetalPathTracer* tracer = library ? [[MetalPathTracer alloc] initWithDevice:device
		                                                                    library:library
		                                                                     config:options.render
		                                                                      error:&error]
		                                  : nil;
		if (!tracer || ![tracer uploadScene:&scene error:&error])
		{
			fprintf(stderr, "error: %s\n", error.localizedDescription.UTF8String);
			return EXIT_FAILURE;
		}

		CameraRig rig = {scene.camera_origin, scene.camera_target};
		[tracer setCamera:camera_rig_to_camera(&rig, options.render.width, options.render.height)];

		id<MTLCommandQueue> queue = [device newCommandQueue];
		int result = options.headless ? RunHeadless(tracer, queue, &options)
		                              : RunInteractive(tracer, library, queue, &scene, &options);
		scene_destroy(&scene);
		return result;
	}
}
