/* Interactive, occlusion-aware selection overlay. Does not change the film. */
#import <Metal/Metal.h>

#import "backends/metal/metal_path_tracer.h"

NS_ASSUME_NONNULL_BEGIN

@interface MetalSelectionOverlay : NSObject

- (nullable instancetype)initWithLibrary:(id<MTLLibrary>)library error:(NSError**)error;
- (BOOL)encodeIn:(id<MTLCommandBuffer>)commandBuffer
          tracer:(MetalPathTracer*)tracer
          camera:(RtCamera)camera
  primitiveCount:(uint32_t)primitiveCount
        selected:(uint32_t)selected
     destination:(id<MTLTexture>)destination;
- (void)invalidate;

@end

NS_ASSUME_NONNULL_END
