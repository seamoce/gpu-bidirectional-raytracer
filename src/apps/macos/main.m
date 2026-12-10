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
#import "render_view.h"
#import "backends/metal/shader_compiler.h"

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
	window.title = @"bdpt Metal";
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
		                              : RunInteractive(tracer, queue, &scene, &options);
		scene_destroy(&scene);
		return result;
	}
}
