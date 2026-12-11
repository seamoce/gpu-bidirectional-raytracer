#import "selection_overlay.h"

#include <string.h>

static void Dispatch(id<MTLComputeCommandEncoder> encoder, id<MTLComputePipelineState> pipeline,
                     uint32_t width, uint32_t height)
{
	NSUInteger w = pipeline.threadExecutionWidth;
	NSUInteger h = MIN(pipeline.maxTotalThreadsPerThreadgroup / w, 4u);
	[encoder dispatchThreadgroups:MTLSizeMake((width + w - 1) / w, (height + h - 1) / h, 1)
	        threadsPerThreadgroup:MTLSizeMake(w, h, 1)];
}

@implementation MetalSelectionOverlay
{
	id<MTLComputePipelineState> _markPipeline;
	id<MTLComputePipelineState> _displayPipeline;
	id<MTLBuffer> _mask;
	__weak id<MTLBuffer> _lastScene;
	RtCamera _lastCamera;
	uint32_t _lastSettings[4];
}

- (instancetype)initWithLibrary:(id<MTLLibrary>)library error:(NSError**)error
{
	if (!(self = [super init]))
		return nil;
	id<MTLFunction> mark = [library newFunctionWithName:@"mark_selected_object"];
	id<MTLFunction> display = [library newFunctionWithName:@"display_object_selection"];
	if (!mark || !display)
	{
		if (error)
			*error = [NSError errorWithDomain:@"MetalSelectionOverlay" code:1 userInfo:@{
				NSLocalizedDescriptionKey: @"Selection shaders not found."
			}];
		return nil;
	}
	_markPipeline = [library.device newComputePipelineStateWithFunction:mark error:error];
	if (!_markPipeline)
		return nil;
	_displayPipeline = [library.device newComputePipelineStateWithFunction:display error:error];
	return _displayPipeline ? self : nil;
}

- (void)invalidate
{
	_lastScene = nil;
}

- (BOOL)encodeIn:(id<MTLCommandBuffer>)commandBuffer
          tracer:(MetalPathTracer*)tracer
          camera:(RtCamera)camera
  primitiveCount:(uint32_t)primitiveCount
        selected:(uint32_t)selected
     destination:(id<MTLTexture>)destination
{
	if (selected >= primitiveCount)
		return NO;
	uint32_t settings[4] = {tracer.width, tracer.height, primitiveCount, selected};
	NSUInteger bytes = (NSUInteger)tracer.width * tracer.height;
	if (_mask.length != bytes)
	{
		_mask = [tracer.device newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
		[self invalidate];
	}
	if (!_mask)
		return NO;

	/* Recapture visibility only when the camera, scene, resolution, or selection changes. */
	id<MTLBuffer> scene = tracer.primitiveBuffer;
	if (scene != _lastScene || memcmp(&_lastCamera, &camera, sizeof(camera)) ||
	    memcmp(_lastSettings, settings, sizeof(settings)))
	{
		id<MTLComputeCommandEncoder> mark = [commandBuffer computeCommandEncoder];
		mark.label = @"selection visibility";
		[mark setComputePipelineState:_markPipeline];
		[mark setBuffer:scene offset:0 atIndex:0];
		[mark setBytes:&camera length:sizeof(camera) atIndex:1];
		[mark setBytes:settings length:sizeof(settings) atIndex:2];
		[mark setBuffer:_mask offset:0 atIndex:3];
		Dispatch(mark, _markPipeline, tracer.width, tracer.height);
		[mark endEncoding];
		_lastScene = scene;
		_lastCamera = camera;
		memcpy(_lastSettings, settings, sizeof(settings));
	}

	id<MTLComputeCommandEncoder> display = [commandBuffer computeCommandEncoder];
	display.label = @"selection preview";
	[display setComputePipelineState:_displayPipeline];
	[display setBuffer:_mask offset:0 atIndex:0];
	[display setBuffer:tracer.pixelBuffer offset:0 atIndex:1];
	[display setBytes:settings length:sizeof(settings) atIndex:2];
	[display setTexture:destination atIndex:0];
	Dispatch(display, _displayPipeline, tracer.width, tracer.height);
	[display endEncoding];
	return YES;
}

@end
