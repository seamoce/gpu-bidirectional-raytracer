/*
 * smallpt_metal - Metal port of the bidirectional path tracer for macOS.
 *
 *   smallpt_metal [options] [scene.scn]              interactive window
 *   smallpt_metal --headless --spp 256 -o out.ppm    render to a file
 */
#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include "core/camera_rig.h"
#include "core/cli_options.h"
#include "core/image_io.h"
#include "core/scene.h"
#import "metal_path_tracer.h"
#import "render_view.h"
#import "shader_library.h"

@interface AppDelegate : NSObject <NSApplicationDelegate>
@property(nonatomic, strong) NSWindow* window;
@end

@implementation AppDelegate
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender
{
	return YES;
}
@end

static void InstallMenu(void)
{
	NSMenu* menuBar = [NSMenu new];
	NSMenuItem* appItem = [NSMenuItem new];
	[menuBar addItem:appItem];
	NSMenu* appMenu = [NSMenu new];
	[appMenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
	appItem.submenu = appMenu;
	NSApp.mainMenu = menuBar;
}

static int RunInteractive(MetalPathTracer* tracer, id<MTLCommandQueue> queue, Scene* scene,
                          const CliOptions* options)
{
	NSApplication* app = [NSApplication sharedApplication];
	app.activationPolicy = NSApplicationActivationPolicyRegular;
	InstallMenu();

	AppDelegate* delegate = [AppDelegate new];
	app.delegate = delegate;

	NSRect frame = NSMakeRect(0, 0, options->render.width, options->render.height);
	NSWindow* window = [[NSWindow alloc]
	    initWithContentRect:frame
	              styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
	                        NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
	                backing:NSBackingStoreBuffered
	                  defer:NO];
	window.title = @"smallpt Metal";
	window.contentAspectRatio = frame.size;
	RenderView* view = [[RenderView alloc] initWithFrame:frame
	                                              tracer:tracer
	                                               queue:queue
	                                               scene:scene
	                                          outputPath:@(options->output_path)];
	window.contentView = view;
	[window center];
	[window makeKeyAndOrderFront:nil];
	[window makeFirstResponder:view];
	delegate.window = window;

	RTPrintControls();
	[app activateIgnoringOtherApps:YES];
	[app run];
	return EXIT_SUCCESS;
}

static int RunHeadless(MetalPathTracer* tracer, id<MTLCommandQueue> queue, const CliOptions* options)
{
	const uint32_t batch = 8; /* frames in flight between waits */
	NSMutableArray<id<MTLCommandBuffer>>* inFlight = [NSMutableArray array];
	CFTimeInterval start = CACurrentMediaTime();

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
			fprintf(stderr, "\rpass %u/%u", i + 1, options->samples);
		}
	}

	double elapsed = CACurrentMediaTime() - start;
	fprintf(stderr, "\nrendered %ux%u @ %u spp in %.2fs (%.2f Msamples/s)\n", tracer.width,
	        tracer.height, options->samples, elapsed,
	        (double)tracer.width * tracer.height * options->samples / elapsed / 1e6);

	if (image_write_ppm(options->output_path, tracer.width, tracer.height,
	                    (const uint32_t*)tracer.pixelBuffer.contents) != 0)
	{
		fprintf(stderr, "error: cannot write '%s'\n", options->output_path);
		return EXIT_FAILURE;
	}
	fprintf(stderr, "saved %s\n", options->output_path);
	return EXIT_SUCCESS;
}

int main(int argc, char** argv)
{
	@autoreleasepool
	{
		CliOptions options;
		char message[256];
		cli_options_set_defaults(&options);
		if (cli_options_parse(argc, argv, &options, message, sizeof(message)) != 0)
		{
			fprintf(stderr, "error: %s\n\n", message);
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
		                         ? scene_load_file(options.scene_path, &scene, message, sizeof(message))
		                         : scene_create_cornell_box(&scene);
		if (status != SCENE_OK)
		{
			fprintf(stderr, "error: %s\n", options.scene_path ? message : "built-in scene is invalid");
			return EXIT_FAILURE;
		}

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
		                              : RunInteractive(tracer, queue, &scene, &options);
		scene_destroy(&scene);
		return result;
	}
}
