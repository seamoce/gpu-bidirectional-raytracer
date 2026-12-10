/*
 * render_view.h - interactive window content: presents the path tracer's
 * output every frame and turns keyboard input into camera / scene edits.
 */
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>

#include "host/camera_rig.h"
#include "host/scene.h"
#import "backends/metal/metal_path_tracer.h"

NS_ASSUME_NONNULL_BEGIN

@interface RenderView : MTKView

- (instancetype)initWithFrame:(NSRect)frame
                       tracer:(MetalPathTracer*)tracer
                        queue:(id<MTLCommandQueue>)queue
                        scene:(Scene*)scene
                   outputPath:(NSString*)outputPath;

@end

/* Printed at startup and on 'h'. */
void RTPrintControls(void);

NS_ASSUME_NONNULL_END
