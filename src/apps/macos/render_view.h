/* Interactive Metal canvas: presents samples and handles direct camera input. */
#import <MetalKit/MetalKit.h>

#include "host/scene.h"
#import "backends/metal/metal_path_tracer.h"

NS_ASSUME_NONNULL_BEGIN

@interface RenderView : MTKView

/* The caller owns `scene` for the lifetime of the view. */
- (instancetype)initWithFrame:(NSRect)frame
                       tracer:(MetalPathTracer*)tracer
                      library:(id<MTLLibrary>)library
                        queue:(id<MTLCommandQueue>)queue
                        scene:(Scene*)scene
                   outputPath:(NSString*)outputPath;

@property(nonatomic, getter=isRenderPaused) BOOL renderPaused;
/* On-demand geometry preview: no path-traced samples or image export. */
@property(nonatomic, getter=isExploring) BOOL exploring;
@property(nonatomic, readonly) BOOL canExplore;
@property(nonatomic, readonly) uint32_t completedSamples;
@property(nonatomic, readonly) double renderSeconds;
@property(nonatomic, readonly, nullable) NSError* renderError;
@property(nonatomic) BOOL selectionMode;
/* Place above the canvas with the same bounds; not part of exported pixels. */
@property(nonatomic, readonly) NSView* translationGizmoOverlay;
@property(nonatomic, readonly, nullable) NSString* selectedObjectName;
@property(nonatomic, readonly, nullable) NSString* selectedObjectLocation;

- (void)stepSelection:(NSInteger)direction;
- (void)clearSelection;
- (void)restartRender;
- (void)resetCamera;
- (void)setLightDepth:(uint32_t)depth;
/* On success, takes the loaded scene's contents and leaves `scene` empty. */
- (BOOL)replaceScene:(Scene*)scene error:(NSError**)error;
/* Reconfigures the output size without losing the scene or current camera. */
- (BOOL)replaceTracer:(MetalPathTracer*)tracer error:(NSError**)error;
- (nullable NSBitmapImageRep*)snapshot:(NSError**)error;
- (void)showKeyboardShortcuts;

@end

NS_ASSUME_NONNULL_END
