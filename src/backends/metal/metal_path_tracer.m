#import "metal_path_tracer.h"

#include "kernel/rt_integrator.h"

/* Buffer indices shared with shaders/path_tracer.metal. */
enum
{
	kLightPassPrimitives = 0,
	kLightPassEmitters = 1,
	kLightPassSettings = 2,
	kLightPassVirtualLights = 3,
};
enum
{
	kCameraPassPrimitives = 0,
	kCameraPassVirtualLights = 1,
	kCameraPassSettings = 2,
	kCameraPassCamera = 3,
	kCameraPassAccumulation = 4,
	kCameraPassPixels = 5,
};

static NSError* MakeError(NSString* message)
{
	return [NSError errorWithDomain:@"MetalPathTracer"
	                           code:1
	                       userInfo:@{NSLocalizedDescriptionKey : message}];
}

@implementation MetalPathTracer
{
	RenderConfig _config;
	RtCamera _camera;
	uint32_t _primitiveCount;
	uint32_t _emitterCount;
	id<MTLComputePipelineState> _lightPipeline;
	id<MTLComputePipelineState> _cameraPipeline;
	id<MTLBuffer> _primitiveBuffer;
	id<MTLBuffer> _emitterBuffer;
	id<MTLBuffer> _virtualLightBuffer;
	id<MTLBuffer> _accumulationBuffer;
}

- (nullable instancetype)initWithDevice:(id<MTLDevice>)device
                                library:(id<MTLLibrary>)library
                                 config:(RenderConfig)config
                                  error:(NSError**)error
{
	if (!(self = [super init]))
		return nil;
	_device = device;
	_config = config;
	_width = config.width;
	_height = config.height;

	_lightPipeline = [self pipelineNamed:@"trace_light_paths" library:library error:error];
	_cameraPipeline = [self pipelineNamed:@"trace_camera_paths" library:library error:error];
	if (!_lightPipeline || !_cameraPipeline)
		return nil;

	NSUInteger pixels = (NSUInteger)_width * _height;
	NSUInteger virtualLights = MAX(config.virtual_light_count, 1u);
	_virtualLightBuffer = [device newBufferWithLength:virtualLights * sizeof(RtVirtualLight)
	                                          options:MTLResourceStorageModePrivate];
	_accumulationBuffer = [device newBufferWithLength:pixels * sizeof(RtVec3)
	                                          options:MTLResourceStorageModePrivate];
	_pixelBuffer = [device newBufferWithLength:pixels * sizeof(uint32_t)
	                                   options:MTLResourceStorageModeShared];
	if (!_virtualLightBuffer || !_accumulationBuffer || !_pixelBuffer)
	{
		if (error)
			*error = MakeError(@"cannot allocate GPU buffers");
		return nil;
	}
	return self;
}

- (nullable id<MTLComputePipelineState>)pipelineNamed:(NSString*)name
                                              library:(id<MTLLibrary>)library
                                                error:(NSError**)error
{
	id<MTLFunction> function = [library newFunctionWithName:name];
	if (!function)
	{
		if (error)
			*error = MakeError([NSString stringWithFormat:@"kernel '%@' not found", name]);
		return nil;
	}
	return [_device newComputePipelineStateWithFunction:function error:error];
}

- (BOOL)uploadScene:(const Scene*)scene error:(NSError**)error
{
	uint32_t emitterCount = scene_collect_emitters(scene, NULL, 0);
	NSMutableData* emitters = [NSMutableData dataWithLength:MAX(emitterCount, 1u) * sizeof(uint32_t)];
	scene_collect_emitters(scene, emitters.mutableBytes, emitterCount);

	/* New buffers each time: frames still in flight keep the old ones alive. */
	id<MTLBuffer> primitives = [_device newBufferWithBytes:scene->primitives
	                                                length:scene->primitive_count * sizeof(RtPrimitive)
	                                               options:MTLResourceStorageModeShared];
	id<MTLBuffer> emitterBuffer = [_device newBufferWithBytes:emitters.bytes
	                                                   length:emitters.length
	                                                  options:MTLResourceStorageModeShared];
	if (!primitives || !emitterBuffer)
	{
		if (error)
			*error = MakeError(@"cannot allocate scene buffers");
		return NO;
	}
	_primitiveBuffer = primitives;
	_emitterBuffer = emitterBuffer;
	_primitiveCount = scene->primitive_count;
	_emitterCount = emitterCount;
	[self resetAccumulation];
	return YES;
}

- (void)setCamera:(RtCamera)camera
{
	_camera = camera;
	[self resetAccumulation];
}

- (id<MTLBuffer>)primitiveBuffer
{
	return _primitiveBuffer;
}

- (uint32_t)maxLightDepth
{
	return _config.max_light_depth;
}

- (void)setMaxLightDepth:(uint32_t)depth
{
	if (_config.max_light_depth == depth)
		return;
	_config.max_light_depth = depth;
	[self resetAccumulation];
}

- (void)resetAccumulation
{
	_frameCount = 0;
}

- (void)encodeFrameToCommandBuffer:(id<MTLCommandBuffer>)commandBuffer
{
	NSAssert(_primitiveBuffer != nil, @"uploadScene: must be called before rendering");
	RtRenderSettings settings = render_config_to_settings(&_config, _primitiveCount, _emitterCount, _frameCount);

	/* A serial compute encoder runs the dispatches in order, so the camera
	 * pass sees the virtual lights written by the light pass. */
	id<MTLComputeCommandEncoder> encoder = [commandBuffer computeCommandEncoder];
	encoder.label = @"path tracer frame";

	if (settings.virtual_light_count > 0)
	{
		[encoder setComputePipelineState:_lightPipeline];
		[encoder setBuffer:_primitiveBuffer offset:0 atIndex:kLightPassPrimitives];
		[encoder setBuffer:_emitterBuffer offset:0 atIndex:kLightPassEmitters];
		[encoder setBytes:&settings length:sizeof(settings) atIndex:kLightPassSettings];
		[encoder setBuffer:_virtualLightBuffer offset:0 atIndex:kLightPassVirtualLights];
		NSUInteger groupWidth = _lightPipeline.threadExecutionWidth;
		[encoder dispatchThreadgroups:MTLSizeMake((settings.virtual_light_count + groupWidth - 1) / groupWidth, 1, 1)
		        threadsPerThreadgroup:MTLSizeMake(groupWidth, 1, 1)];
	}

	[encoder setComputePipelineState:_cameraPipeline];
	[encoder setBuffer:_primitiveBuffer offset:0 atIndex:kCameraPassPrimitives];
	[encoder setBuffer:_virtualLightBuffer offset:0 atIndex:kCameraPassVirtualLights];
	[encoder setBytes:&settings length:sizeof(settings) atIndex:kCameraPassSettings];
	[encoder setBytes:&_camera length:sizeof(_camera) atIndex:kCameraPassCamera];
	[encoder setBuffer:_accumulationBuffer offset:0 atIndex:kCameraPassAccumulation];
	[encoder setBuffer:_pixelBuffer offset:0 atIndex:kCameraPassPixels];

	NSUInteger w = _cameraPipeline.threadExecutionWidth;
	NSUInteger h = MAX(_cameraPipeline.maxTotalThreadsPerThreadgroup / w, 1u);
	h = MIN(h, 8u);
	MTLSize group = MTLSizeMake(w, h, 1);
	MTLSize grid = MTLSizeMake((_width + w - 1) / w, (_height + h - 1) / h, 1);
	[encoder dispatchThreadgroups:grid threadsPerThreadgroup:group];
	[encoder endEncoding];

	++_frameCount;
}

@end
