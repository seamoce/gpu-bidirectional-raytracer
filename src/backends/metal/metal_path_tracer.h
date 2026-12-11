/*
 * metal_path_tracer.h - the Metal rendering backend.
 *
 * Owns GPU buffers and compute pipelines and encodes one progressive
 * sample per pixel per frame. Knows nothing about windows, input or files:
 * callers decide what to do with `pixelBuffer` (display it, save it).
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include "host/render_config.h"
#include "host/scene.h"
#include "kernel/rt_camera.h"

NS_ASSUME_NONNULL_BEGIN

@interface MetalPathTracer : NSObject

@property(nonatomic, readonly) id<MTLDevice> device;
@property(nonatomic, readonly) uint32_t width;
@property(nonatomic, readonly) uint32_t height;
/* Changing the light side depth restarts accumulation without reallocating. */
@property(nonatomic) uint32_t maxLightDepth;
/* Samples per pixel accumulated so far (encoded, not necessarily completed). */
@property(nonatomic, readonly) uint32_t frameCount;
/* width * height BGRA8 pixels, top row first. Shared storage: CPU-readable
 * once the command buffers that wrote it have completed. */
@property(nonatomic, readonly) id<MTLBuffer> pixelBuffer;
/* Read-only RtPrimitive data for interactive tools; replaced when a scene is uploaded. */
@property(nonatomic, readonly) id<MTLBuffer> primitiveBuffer;

- (nullable instancetype)initWithDevice:(id<MTLDevice>)device
                                library:(id<MTLLibrary>)library
                                 config:(RenderConfig)config
                                  error:(NSError* _Nullable* _Nullable)error;

/* Copies the primitives to the GPU and restarts accumulation. Call again after editing the scene. */
- (BOOL)uploadScene:(const Scene*)scene error:(NSError* _Nullable* _Nullable)error;

/* Changes the view and restarts accumulation. */
- (void)setCamera:(RtCamera)camera;

- (void)resetAccumulation;

/* Encodes the light pass and the camera pass for one more sample per pixel. */
- (void)encodeFrameToCommandBuffer:(id<MTLCommandBuffer>)commandBuffer;

@end

NS_ASSUME_NONNULL_END
