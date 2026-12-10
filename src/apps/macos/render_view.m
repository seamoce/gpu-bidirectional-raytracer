#import "render_view.h"

#include "host/image_writer.h"

void RTPrintControls(void)
{
	printf("Controls:\n"
	       "  arrow keys          rotate camera\n"
	       "  w / s, a / d        move forward / back, left / right\n"
	       "  r / f               move up / down\n"
	       "  PageUp / PageDown   move camera target up / down\n"
	       "  + / -               select next / previous sphere\n"
	       "  4 6 / 8 2 / 9 3     move selected sphere along x / z / y\n"
	       "  space               restart accumulation\n"
	       "  p                   save image\n"
	       "  i                   print camera position\n"
	       "  h                   print this help\n"
	       "  Esc                 quit\n");
}

@interface RenderView () <MTKViewDelegate>
@end

@implementation RenderView
{
	MetalPathTracer* _tracer;
	id<MTLCommandQueue> _queue;
	Scene* _scene;
	NSString* _outputPath;
	CameraRig _rig;
	uint32_t _selectedSphere;
	CFTimeInterval _statsStart;
	uint32_t _statsFrames;
}

- (instancetype)initWithFrame:(NSRect)frame
                       tracer:(MetalPathTracer*)tracer
                        queue:(id<MTLCommandQueue>)queue
                        scene:(Scene*)scene
                   outputPath:(NSString*)outputPath
{
	if (!(self = [super initWithFrame:frame device:tracer.device]))
		return nil;
	_tracer = tracer;
	_queue = queue;
	_scene = scene;
	_outputPath = [outputPath copy];
	_rig.origin = scene->camera_origin;
	_rig.target = scene->camera_target;

	/* The drawable has the render resolution; the layer scales it to the window. */
	self.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
	self.framebufferOnly = NO; /* we blit into it */
	self.autoResizeDrawable = NO;
	self.drawableSize = CGSizeMake(tracer.width, tracer.height);
	self.preferredFramesPerSecond = 60;
	self.delegate = self;

	[self cameraChanged];
	return self;
}

- (BOOL)acceptsFirstResponder
{
	return YES;
}

/* ------------------------------------------------------------- rendering */

- (void)drawInMTKView:(MTKView*)view
{
	id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
	[_tracer encodeFrameToCommandBuffer:commandBuffer];

	id<CAMetalDrawable> drawable = view.currentDrawable;
	if (drawable)
	{
		NSUInteger rowBytes = (NSUInteger)_tracer.width * sizeof(uint32_t);
		id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
		[blit copyFromBuffer:_tracer.pixelBuffer
		           sourceOffset:0
		      sourceBytesPerRow:rowBytes
		    sourceBytesPerImage:rowBytes * _tracer.height
		             sourceSize:MTLSizeMake(_tracer.width, _tracer.height, 1)
		              toTexture:drawable.texture
		       destinationSlice:0
		       destinationLevel:0
		      destinationOrigin:MTLOriginMake(0, 0, 0)];
		[blit endEncoding];
		[commandBuffer presentDrawable:drawable];
	}
	[commandBuffer commit];
	[self updateTitle];
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
	/* Render resolution is fixed; the window only scales the image. */
}

- (void)updateTitle
{
	CFTimeInterval now = CACurrentMediaTime();
	if (_statsFrames++ == 0)
		_statsStart = now;
	if (now - _statsStart < 0.5)
		return;
	double samplesPerSecond = (double)_statsFrames * _tracer.width * _tracer.height / (now - _statsStart);
	self.window.title = [NSString stringWithFormat:@"bdpt Metal - %u spp - %.1f Msamples/s",
	                                               _tracer.frameCount, samplesPerSecond / 1e6];
	_statsFrames = 0;
}

/* ----------------------------------------------------------------- input */

- (void)cameraChanged
{
	[_tracer setCamera:camera_rig_to_camera(&_rig, _tracer.width, _tracer.height)];
}

- (void)sceneChanged
{
	NSError* error = nil;
	if (![_tracer uploadScene:_scene error:&error])
		NSLog(@"scene upload failed: %@", error.localizedDescription);
}

- (void)moveSelectedSphere:(RtVec3)offset
{
	RtSphere* s = &_scene->spheres[_selectedSphere];
	s->position = rt_vec3_add(s->position, offset);
	[self sceneChanged];
}

- (void)selectSphere:(int)step
{
	uint32_t count = _scene->sphere_count;
	_selectedSphere = (uint32_t)((_selectedSphere + count + (uint32_t)step) % count);
	RtVec3 p = _scene->spheres[_selectedSphere].position;
	printf("Selected sphere %u (%.1f %.1f %.1f)\n", _selectedSphere, p.x, p.y, p.z);
}

- (void)saveImage
{
	/* Queues execute in order: once this empty buffer completes, all frames have. */
	id<MTLCommandBuffer> fence = [_queue commandBuffer];
	[fence commit];
	[fence waitUntilCompleted];
	if (image_writer_save_ppm(_outputPath.fileSystemRepresentation, _tracer.width, _tracer.height,
	                    (const uint32_t*)_tracer.pixelBuffer.contents) == 0)
		printf("Saved %s (%u spp)\n", _outputPath.UTF8String, _tracer.frameCount);
	else
		fprintf(stderr, "Cannot write %s\n", _outputPath.UTF8String);
}

- (void)keyDown:(NSEvent*)event
{
	NSString* chars = event.charactersIgnoringModifiers;
	if (chars.length == 0)
		return;
	const float step = CAMERA_RIG_MOVE_STEP;
	const float half = 0.5f * CAMERA_RIG_MOVE_STEP;
	const float angle = CAMERA_RIG_ROTATE_STEP;

	switch ([chars characterAtIndex:0])
	{
	case 27: [NSApp terminate:nil]; return;
	case 'p': [self saveImage]; return;
	case 'h': RTPrintControls(); return;
	case 'i':
		printf("Origin: (%.1f, %.1f, %.1f)  Target: (%.1f, %.1f, %.1f)\n", _rig.origin.x, _rig.origin.y,
		       _rig.origin.z, _rig.target.x, _rig.target.y, _rig.target.z);
		return;
	case ' ': [_tracer resetAccumulation]; return;

	case 'w': camera_rig_move_forward(&_rig, step); break;
	case 's': camera_rig_move_forward(&_rig, -step); break;
	case 'a': camera_rig_move_right(&_rig, -step); break;
	case 'd': camera_rig_move_right(&_rig, step); break;
	case 'r': camera_rig_move_up(&_rig, step); break;
	case 'f': camera_rig_move_up(&_rig, -step); break;
	case NSUpArrowFunctionKey: camera_rig_pitch(&_rig, angle); break;
	case NSDownArrowFunctionKey: camera_rig_pitch(&_rig, -angle); break;
	case NSLeftArrowFunctionKey: camera_rig_yaw(&_rig, angle); break;
	case NSRightArrowFunctionKey: camera_rig_yaw(&_rig, -angle); break;
	case NSPageUpFunctionKey: camera_rig_tilt_target(&_rig, step); break;
	case NSPageDownFunctionKey: camera_rig_tilt_target(&_rig, -step); break;

	case '+':
	case '=': [self selectSphere:+1]; return;
	case '-': [self selectSphere:-1]; return;
	case '4': [self moveSelectedSphere:rt_vec3(-half, 0.f, 0.f)]; return;
	case '6': [self moveSelectedSphere:rt_vec3(half, 0.f, 0.f)]; return;
	case '8': [self moveSelectedSphere:rt_vec3(0.f, 0.f, -half)]; return;
	case '2': [self moveSelectedSphere:rt_vec3(0.f, 0.f, half)]; return;
	case '9': [self moveSelectedSphere:rt_vec3(0.f, half, 0.f)]; return;
	case '3': [self moveSelectedSphere:rt_vec3(0.f, -half, 0.f)]; return;
	default: [super keyDown:event]; return;
	}
	[self cameraChanged];
}

@end
