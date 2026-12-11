/* Native menus, toolbar, settings sheets, and HUD for the interactive viewer. */
#import <Cocoa/Cocoa.h>

#include "host/cli_options.h"
#import "backends/metal/metal_path_tracer.h"

NS_ASSUME_NONNULL_BEGIN

@interface RenderWindowController : NSWindowController

- (instancetype)initWithTracer:(MetalPathTracer*)tracer
                       library:(id<MTLLibrary>)library
                         queue:(id<MTLCommandQueue>)queue
                         scene:(Scene*)scene
                       options:(const CliOptions*)options;

- (void)present;

@end

NS_ASSUME_NONNULL_END
