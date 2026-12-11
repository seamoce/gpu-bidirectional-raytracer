#import "render_view.h"

#import <QuartzCore/QuartzCore.h>
#include "host/camera_rig.h"
#include "host/image_writer.h"
#import "selection_overlay.h"
#import "translation_gizmo_view.h"

typedef struct ObjectDrag
{
	NSUInteger index;
	RtVec3 origin;
	RtCamera camera;
	NSPoint filmStart;
	float depth;
	GizmoAxis axis;
	TranslationGizmo gizmo;
	GizmoPoint gizmoStart;
} ObjectDrag;

@interface RenderView () <MTKViewDelegate>
@end

@implementation RenderView
{
	MetalPathTracer* _tracer;
	id<MTLCommandQueue> _queue;
	id<MTLCommandBuffer> _inFlight;
	Scene* _scene;
	NSString* _outputPath;
	CameraRig _rig;
	MetalSelectionOverlay* _overlay;
	TranslationGizmoView* _gizmoView;
	TranslationGizmo _gizmo;
	id<MTLComputePipelineState> _explorationPipeline;
	NSUInteger _selectedObject;
	BOOL _previewDirty;
	BOOL _controlDown;
	BOOL _controlTapPending;
	NSPoint _mouseDownPoint;
	BOOL _mouseDown;
	BOOL _mouseDragged;
	BOOL _dragObjects;
	ObjectDrag _objectDrag;
	NSUInteger _generation;
	CFTimeInterval _activeSeconds;
	CFTimeInterval _resumedAt;
}

- (instancetype)initWithFrame:(NSRect)frame
                       tracer:(MetalPathTracer*)tracer
                      library:(id<MTLLibrary>)library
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
	_selectedObject = NSNotFound;
	_objectDrag.index = NSNotFound;
	_gizmoView = [[TranslationGizmoView alloc] initWithFrame:NSZeroRect];
	_gizmoView.hidden = YES;
	NSError* overlayError = nil;
	_overlay = [[MetalSelectionOverlay alloc] initWithLibrary:library error:&overlayError];
	if (!_overlay)
		NSLog(@"Object outlines unavailable: %@", overlayError.localizedDescription);
	id<MTLFunction> explore = [library newFunctionWithName:@"display_scene_preview"];
	if (explore)
	{
		NSError* error = nil;
		_explorationPipeline = [tracer.device newComputePipelineStateWithFunction:explore error:&error];
		if (!_explorationPipeline)
			NSLog(@"Explore Scene unavailable: %@", error.localizedDescription);
	}

	self.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
	self.framebufferOnly = NO;
	/* The render size is independent of the window and display scale. */
	self.autoResizeDrawable = NO;
	self.drawableSize = CGSizeMake(tracer.width, tracer.height);
	self.preferredFramesPerSecond = 60;
	self.delegate = self;
	[self resetCamera];
	return self;
}

- (NSView*)translationGizmoOverlay
{
	return _gizmoView;
}

- (void)setFrameSize:(NSSize)size
{
	NSSize previous = self.frame.size;
	[super setFrameSize:size];
	if (_gizmoView && !NSEqualSizes(previous, size))
	{
		_objectDrag.index = NSNotFound;
		[self refreshGizmo];
	}
}

- (BOOL)acceptsFirstResponder
{
	return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event
{
	return YES;
}

/* ------------------------------------------------------------- rendering */

- (void)drawInMTKView:(MTKView*)view
{
	/* One frame in flight keeps window actions responsive and makes it cheap
	 * to read a snapshot or discard an outdated sample after a reset. */
	BOOL exploring = self.isExploring;
	BOOL sample = !_renderPaused;
	if (_inFlight || (!sample && (!_previewDirty || (!exploring && _completedSamples == 0))))
		return;
	id<CAMetalDrawable> drawable = view.currentDrawable;
	if (!drawable || drawable.texture.width != view.drawableSize.width || drawable.texture.height != view.drawableSize.height)
		return;

	id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
	if (sample)
	{
		if (_resumedAt == 0)
			_resumedAt = CACurrentMediaTime();
		[_tracer encodeFrameToCommandBuffer:commandBuffer];
	}
	if (exploring)
		[self encodeExplorationTo:drawable.texture commandBuffer:commandBuffer];
	else if (_selectedObject == NSNotFound ||
	         ![_overlay encodeIn:commandBuffer tracer:_tracer camera:[self renderCamera]
	              primitiveCount:_scene->primitive_count selected:(uint32_t)_selectedObject destination:drawable.texture])
		[self blitPreviewTo:drawable.texture commandBuffer:commandBuffer];
	_previewDirty = NO;
	[commandBuffer presentDrawable:drawable];

	NSUInteger generation = _generation;
	uint32_t samples = _tracer.frameCount;
	__weak RenderView* weakSelf = self;
	[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> done) {
		dispatch_async(dispatch_get_main_queue(), ^{
			[weakSelf finishFrame:done generation:generation samples:sample ? samples : 0 exploration:exploring];
		});
	}];
	_inFlight = commandBuffer;
	[commandBuffer commit];
}

- (void)encodeExplorationTo:(id<MTLTexture>)texture commandBuffer:(id<MTLCommandBuffer>)commandBuffer
{
	RtCamera camera = [self renderCamera];
	uint32_t settings[2] = {_scene->primitive_count, (uint32_t)_selectedObject};
	id<MTLComputeCommandEncoder> encoder = [commandBuffer computeCommandEncoder];
	encoder.label = @"scene exploration";
	[encoder setComputePipelineState:_explorationPipeline];
	[encoder setBuffer:_tracer.primitiveBuffer offset:0 atIndex:0];
	[encoder setBytes:&camera length:sizeof(camera) atIndex:1];
	[encoder setBytes:settings length:sizeof(settings) atIndex:2];
	[encoder setTexture:texture atIndex:0];
	NSUInteger w = _explorationPipeline.threadExecutionWidth;
	NSUInteger h = MIN(_explorationPipeline.maxTotalThreadsPerThreadgroup / w, 8u);
	[encoder dispatchThreadgroups:MTLSizeMake((texture.width + w - 1) / w, (texture.height + h - 1) / h, 1)
	        threadsPerThreadgroup:MTLSizeMake(w, h, 1)];
	[encoder endEncoding];
}

- (void)blitPreviewTo:(id<MTLTexture>)texture commandBuffer:(id<MTLCommandBuffer>)commandBuffer
{
	NSUInteger rowBytes = (NSUInteger)_tracer.width * sizeof(uint32_t);
	id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
	[blit copyFromBuffer:_tracer.pixelBuffer
	           sourceOffset:0
	      sourceBytesPerRow:rowBytes
	    sourceBytesPerImage:rowBytes * _tracer.height
	             sourceSize:MTLSizeMake(_tracer.width, _tracer.height, 1)
	              toTexture:texture
	       destinationSlice:0
	       destinationLevel:0
	      destinationOrigin:MTLOriginMake(0, 0, 0)];
	[blit endEncoding];
}

- (void)finishFrame:(id<MTLCommandBuffer>)frame generation:(NSUInteger)generation
           samples:(uint32_t)samples exploration:(BOOL)exploring
{
	_inFlight = nil;
	if (generation == _generation)
	{
		if (frame.status == MTLCommandBufferStatusCompleted)
		{
			if (samples)
				_completedSamples = samples;
		}
		else if (exploring)
		{
			if (self.isExploring)
			{
				self.exploring = NO;
				[self showMessage:@"Cannot Explore Scene" text:frame.error.localizedDescription ?: @"The preview could not be drawn."];
			}
		}
		else
		{
			[_overlay invalidate];
			if (self.isExploring)
				self.exploring = NO;
			_renderError = frame.error ?: [NSError errorWithDomain:@"RenderView" code:1 userInfo:nil];
			self.renderPaused = YES;
		}
	}
	/* A camera update may have arrived while an earlier frame was in flight. */
	if (_renderPaused && _previewDirty)
		self.needsDisplay = YES;
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
	/* The drawable is independent of window size. A paused preview may need to
	 * retry after a drawable size change. */
	if (_renderPaused && _previewDirty)
		self.needsDisplay = YES;
}

- (double)renderSeconds
{
	return _activeSeconds + (_resumedAt == 0 ? 0 : CACurrentMediaTime() - _resumedAt);
}

- (void)setRenderPaused:(BOOL)paused
{
	if (paused == _renderPaused)
		return;
	_activeSeconds = self.renderSeconds;
	_resumedAt = !paused && _completedSamples > 0 ? CACurrentMediaTime() : 0;
	_renderPaused = paused;
	self.enableSetNeedsDisplay = paused;
	self.paused = paused;
	if (paused && _previewDirty)
		self.needsDisplay = YES;
}

- (void)invalidatePreview
{
	_previewDirty = YES;
	if (_renderPaused)
		self.needsDisplay = YES;
}

- (BOOL)canExplore
{
	return _explorationPipeline != nil && !_renderError;
}

- (void)updateDrawableSize
{
	CGFloat width = _tracer.width;
	CGFloat height = _tracer.height;
	CGFloat scale = self.isExploring ? MIN(1, 640 / MAX(width, height)) : 1;
	self.drawableSize = CGSizeMake(MAX(1, round(width * scale)), MAX(1, round(height * scale)));
}

- (void)setExploring:(BOOL)exploring
{
	if (exploring == _exploring || (exploring && !self.canExplore))
		return;
	_exploring = exploring;
	[self updateDrawableSize];
	self.renderPaused = exploring;
	[self invalidatePreview];
}

- (void)beginAccumulation
{
	++_generation;
	_completedSamples = 0;
	_activeSeconds = 0;
	_resumedAt = 0;
	_renderError = nil;
	if (self.isExploring)
		[self invalidatePreview];
	else
		self.renderPaused = NO;
}

- (void)restartRender
{
	[_tracer resetAccumulation];
	[self beginAccumulation];
}

- (RtCamera)renderCamera
{
	return camera_rig_to_camera(&_rig, _tracer.width, _tracer.height);
}

- (void)cameraChanged
{
	_objectDrag.index = NSNotFound;
	[_tracer setCamera:[self renderCamera]];
	[self beginAccumulation];
	[self refreshGizmo];
}

- (void)resetCamera
{
	_rig.origin = _scene->camera_origin;
	_rig.target = _scene->camera_target;
	[self cameraChanged];
}

- (void)setLightDepth:(uint32_t)depth
{
	if (_tracer.maxLightDepth != depth)
	{
		_tracer.maxLightDepth = depth;
		[self beginAccumulation];
	}
}

- (BOOL)replaceScene:(Scene*)scene error:(NSError**)error
{
	if (![_tracer uploadScene:scene error:error])
		return NO;
	scene_destroy(_scene);
	*_scene = *scene;
	*scene = (Scene){0};
	_selectedObject = NSNotFound;
	_selectionMode = NO;
	[self resetCamera];
	return YES;
}

- (BOOL)replaceTracer:(MetalPathTracer*)tracer error:(NSError**)error
{
	if (![tracer uploadScene:_scene error:error])
		return NO;
	_tracer = tracer;
	[self updateDrawableSize];
	[self cameraChanged];
	return YES;
}

/* ----------------------------------------------------------------- export */

- (BOOL)waitForImage:(NSError**)error
{
	if (self.isExploring)
	{
		if (error)
			*error = [NSError errorWithDomain:@"RenderView" code:4 userInfo:@{
				NSLocalizedDescriptionKey: @"Resume rendering before exporting an image."
			}];
		return NO;
	}
	if (self.completedSamples == 0 || self.renderError)
	{
		if (error)
			*error = self.renderError ?: [NSError errorWithDomain:@"RenderView" code:2 userInfo:@{
				NSLocalizedDescriptionKey: @"Wait for the first sample to finish before exporting."
			}];
		return NO;
	}
	/* We're on the UI thread, so no new frames can be encoded while copying. */
	[_inFlight waitUntilCompleted];
	if (_inFlight.error)
	{
		if (error)
			*error = _inFlight.error;
		return NO;
	}
	return YES;
}

- (NSBitmapImageRep*)snapshot:(NSError**)error
{
	if (![self waitForImage:error])
		return nil;
	NSBitmapImageRep* image = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
	                                                               pixelsWide:_tracer.width
	                                                               pixelsHigh:_tracer.height
	                                                             bitsPerSample:8
	                                                           samplesPerPixel:3
	                                                                  hasAlpha:NO
	                                                                  isPlanar:NO
	                                                            colorSpaceName:NSDeviceRGBColorSpace
	                                                               bytesPerRow:_tracer.width * 3u
	                                                              bitsPerPixel:24];
	uint8_t* rgb = image.bitmapData;
	if (!rgb)
	{
		if (error)
			*error = [NSError errorWithDomain:@"RenderView" code:3 userInfo:@{
				NSLocalizedDescriptionKey: @"There is not enough memory to export this image."
			}];
		return nil;
	}
	const uint32_t* bgra = _tracer.pixelBuffer.contents;
	NSUInteger pixels = (NSUInteger)_tracer.width * _tracer.height;
	for (NSUInteger i = 0; i < pixels; ++i)
	{
		uint32_t pixel = bgra[i];
		*rgb++ = (uint8_t)(pixel >> 16);
		*rgb++ = (uint8_t)(pixel >> 8);
		*rgb++ = (uint8_t)pixel;
	}
	return image;
}

- (void)showMessage:(NSString*)title text:(NSString*)text
{
	NSAlert* alert = [NSAlert new];
	alert.messageText = title;
	alert.informativeText = text;
	[alert beginSheetModalForWindow:self.window completionHandler:nil];
}

- (void)saveQuickImage
{
	NSError* error = nil;
	if (![self waitForImage:&error])
	{
		[self showMessage:@"Cannot Save Image" text:error.localizedDescription];
		return;
	}
	if (image_writer_save_ppm(_outputPath.fileSystemRepresentation, _tracer.width, _tracer.height,
	                          _tracer.pixelBuffer.contents) != 0)
		[self showMessage:@"Cannot Save Image" text:_outputPath];
	else
		[self showMessage:@"Image Saved" text:_outputPath];
}

/* ----------------------------------------------------------------- selection */

- (void)refreshGizmo
{
	RtCamera camera = [self renderCamera];
	BOOL hasSelection = _selectedObject != NSNotFound;
	RtVec3 pivot = hasSelection ? rt_primitive_center(_scene->primitives[_selectedObject]) : _rig.target;
	float focusDepth = rt_vec3_dot(rt_vec3_sub(_rig.target, camera.origin), camera.forward);
	_gizmo = translation_gizmo_layout(camera, pivot, focusDepth, NSWidth(self.bounds), NSHeight(self.bounds));
	GizmoAxis active = _objectDrag.index == NSNotFound ? GIZMO_AXIS_NONE : _objectDrag.axis;
	_gizmoView.alphaValue = hasSelection ? 1 : 0.72;
	[_gizmoView showLayout:_gizmo activeAxis:active];
}

- (NSString*)selectedObjectName
{
	if (_selectedObject == NSNotFound)
		return nil;
	RtPrimitive object = _scene->primitives[_selectedObject];
	BOOL isQuad = object.shape == RT_SHAPE_QUAD;
	if (rt_material_is_emitter(object.material))
		return isQuad ? @"Panel light" : @"Light source";
	NSString* shape = isQuad ? @"quad" : (object.radius >= 1000.f ? @"surface" : @"sphere");
	NSString* material = @"Diffuse";
	switch (object.material.kind)
	{
	case RT_MATERIAL_SPECULAR: material = @"Mirror"; break;
	case RT_MATERIAL_REFRACTIVE:
	case RT_MATERIAL_LIGHT: material = @"Glass"; break;
	case RT_MATERIAL_ROUGH_METAL: material = @"Rough metal"; break;
	}
	return [NSString stringWithFormat:@"%@ %@", material, shape];
}

- (NSString*)selectedObjectLocation
{
	if (_selectedObject == NSNotFound)
		return nil;
	RtVec3 center = rt_primitive_center(_scene->primitives[_selectedObject]);
	return [NSString stringWithFormat:@"Center  %.4g, %.4g, %.4g", center.x, center.y, center.z];
}

- (void)selectObject:(NSUInteger)index
{
	if (_selectedObject == index)
		return;
	_selectedObject = index;
	_objectDrag.index = NSNotFound;
	[self invalidatePreview];
	[self refreshGizmo];
}

- (void)clearSelection
{
	[self selectObject:NSNotFound];
}

- (void)setSelectionMode:(BOOL)selectionMode
{
	if (_selectionMode == selectionMode)
		return;
	_objectDrag.index = NSNotFound;
	_selectionMode = selectionMode;
	[self refreshGizmo];
}

- (void)stepSelection:(NSInteger)direction
{
	NSUInteger count = _scene->primitive_count;
	if (!count)
		return;
	NSUInteger index = _selectedObject;
	if (index == NSNotFound)
		index = direction < 0 ? count - 1 : 0;
	else if (direction < 0)
		index = index == 0 ? count - 1 : index - 1;
	else
		index = (index + 1) % count;
	[self selectObject:index];
}

- (BOOL)filmPoint:(NSPoint*)film forWindowPoint:(NSPoint)windowPoint allowOutside:(BOOL)allowOutside
{
	NSPoint point = [self convertPoint:windowPoint fromView:nil];
	NSRect image = self.bounds;
	if (NSIsEmptyRect(image) || (!allowOutside && !NSPointInRect(point, image)))
		return NO;
	CGFloat u = (point.x - NSMinX(image)) / NSWidth(image);
	CGFloat v = (point.y - NSMinY(image)) / NSHeight(image);
	*film = NSMakePoint(u, self.isFlipped ? v : 1 - v);
	return YES;
}

- (GizmoPoint)gizmoPointForFilm:(NSPoint)film
{
	return (GizmoPoint){(float)(film.x * NSWidth(self.bounds)), (float)(film.y * NSHeight(self.bounds))};
}

- (BOOL)beginGizmoDragAtWindowPoint:(NSPoint)windowPoint
{
	NSPoint film;
	if (_selectedObject == NSNotFound || !_gizmo.visible ||
	    ![self filmPoint:&film forWindowPoint:windowPoint allowOutside:NO])
		return NO;
	GizmoPoint point = [self gizmoPointForFilm:film];
	GizmoAxis axis = translation_gizmo_pick(&_gizmo, point);
	if (axis == GIZMO_AXIS_NONE)
		return NO;
	_objectDrag = (ObjectDrag){
	    .index = _selectedObject,
	    .origin = _scene->primitives[_selectedObject].position,
	    .axis = axis,
	    .gizmo = _gizmo,
	    .gizmoStart = point,
	};
	[self refreshGizmo];
	return YES;
}

- (void)pickObjectAtWindowPoint:(NSPoint)windowPoint beginDrag:(BOOL)beginDrag
{
	NSPoint film;
	if (![self filmPoint:&film forWindowPoint:windowPoint allowOutside:NO])
		return;
	RtCamera camera = [self renderCamera];
	RtRay ray = rt_camera_generate_ray(camera, (float)film.x, (float)film.y);
	RtHit hit = rt_scene_intersect(_scene->primitives, _scene->primitive_count, ray);
	[self selectObject:hit.found ? hit.primitive_index : NSNotFound];
	if (beginDrag && hit.found)
	{
		_objectDrag = (ObjectDrag){
		    .index = hit.primitive_index,
		    .origin = _scene->primitives[hit.primitive_index].position,
		    .camera = camera,
		    .filmStart = film,
		    .depth = hit.distance * rt_vec3_dot(ray.direction, camera.forward),
		    .axis = GIZMO_AXIS_NONE,
		};
	}
}

- (void)dragObjectToWindowPoint:(NSPoint)windowPoint
{
	ObjectDrag drag = _objectDrag;
	if (drag.index == NSNotFound || drag.index != _selectedObject ||
	    (drag.axis == GIZMO_AXIS_NONE && !self.selectionMode))
		return;
	NSPoint film;
	if (![self filmPoint:&film forWindowPoint:windowPoint allowOutside:YES])
		return;
	if (drag.axis != GIZMO_AXIS_NONE)
	{
		RtVec3 offset = translation_gizmo_drag(&drag.gizmo, drag.axis, drag.gizmoStart, [self gizmoPointForFilm:film]);
		[self setSelectedObjectPosition:rt_vec3_add(drag.origin, offset)];
		return;
	}
	/* Map the pointer onto the camera-facing plane through the grabbed point.
	 * Use the original position, so repeat events don't add drift. */
	float dx = (float)(film.x - drag.filmStart.x) * (2.f * drag.depth * drag.camera.tan_half_fov_x);
	float dy = (float)(drag.filmStart.y - film.y) * (2.f * drag.depth * drag.camera.tan_half_fov_y);
	RtVec3 offset = rt_vec3_add_scaled(rt_vec3_scale(drag.camera.right, dx), drag.camera.up, dy);
	[self setSelectedObjectPosition:rt_vec3_add(drag.origin, offset)];
}

/* ----------------------------------------------------------------- input */

- (void)flagsChanged:(NSEvent*)event
{
	NSEventModifierFlags others = NSEventModifierFlagCommand | NSEventModifierFlagOption | NSEventModifierFlagShift;
	BOOL control = (event.modifierFlags & NSEventModifierFlagControl) != 0;
	if (control && !_controlDown)
		_controlTapPending = !(event.modifierFlags & others);
	if (event.modifierFlags & others)
		_controlTapPending = NO;
	if (!control && _controlDown)
	{
		if (_controlTapPending)
			self.selectionMode = !self.selectionMode;
		_controlTapPending = NO;
	}
	_controlDown = control;
	[super flagsChanged:event];
}

- (BOOL)resignFirstResponder
{
	_controlDown = NO;
	_controlTapPending = NO;
	_objectDrag.index = NSNotFound;
	[self refreshGizmo];
	return [super resignFirstResponder];
}

- (void)mouseDown:(NSEvent*)event
{
	_controlTapPending = NO;
	[self.window makeFirstResponder:self];
	_mouseDown = YES;
	_mouseDragged = NO;
	_mouseDownPoint = event.locationInWindow;
	_objectDrag.index = NSNotFound;
	BOOL shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
	BOOL grabbedHandle = !shift && [self beginGizmoDragAtWindowPoint:_mouseDownPoint];
	_dragObjects = grabbedHandle || (!shift && self.selectionMode);
	if (_dragObjects && !grabbedHandle)
		[self pickObjectAtWindowPoint:_mouseDownPoint beginDrag:YES];
}

- (void)mouseUp:(NSEvent*)event
{
	if (_mouseDown)
	{
		if (_dragObjects && _mouseDragged)
			[self dragObjectToWindowPoint:event.locationInWindow];
		else if (!_dragObjects && !_mouseDragged)
			[self pickObjectAtWindowPoint:event.locationInWindow beginDrag:NO];
	}
	_mouseDown = NO;
	_dragObjects = NO;
	_objectDrag.index = NSNotFound;
	[self refreshGizmo];
}

- (void)rightMouseDown:(NSEvent*)event
{
	_controlTapPending = NO;
	[self.window makeFirstResponder:self];
}

- (void)dragCamera:(NSEvent*)event pan:(BOOL)pan
{
	float dx = (float)event.deltaX;
	float dy = (float)event.deltaY;
	if (dx == 0.f && dy == 0.f)
		return;
	if (pan)
	{
		const float unitsPerPoint = CAMERA_RIG_MOVE_STEP / 40.f;
		/* Grab the image: the scene follows the pointer, not the camera. */
		camera_rig_pan(&_rig, -dx * unitsPerPoint, dy * unitsPerPoint);
	}
	else
	{
		const float radiansPerPoint = 0.0035f;
		camera_rig_yaw(&_rig, -dx * radiansPerPoint);
		camera_rig_pitch(&_rig, -dy * radiansPerPoint);
	}
	[self cameraChanged];
}

- (void)mouseDragged:(NSEvent*)event
{
	if (_mouseDown && !_mouseDragged)
	{
		NSPoint point = event.locationInWindow;
		CGFloat x = point.x - _mouseDownPoint.x;
		CGFloat y = point.y - _mouseDownPoint.y;
		if (x * x + y * y < 9)
			return;
		_mouseDragged = YES;
	}
	if (_dragObjects)
		[self dragObjectToWindowPoint:event.locationInWindow];
	else
		[self dragCamera:event pan:(_mouseDown && self.selectionMode) ||
		                            (event.modifierFlags & NSEventModifierFlagShift) != 0];
}

- (void)rightMouseDragged:(NSEvent*)event
{
	[self dragCamera:event pan:YES];
}

- (void)scrollWheel:(NSEvent*)event
{
	/* Wheel notches and trackpad points use different scales. No inertial
	 * movement after release: it would keep restarting the render. */
	if (event.momentumPhase != NSEventPhaseNone || event.scrollingDeltaY == 0)
		return;
	float scale = event.hasPreciseScrollingDeltas ? 0.20f : 2.5f;
	camera_rig_move_forward(&_rig, (float)event.scrollingDeltaY * scale);
	[self cameraChanged];
}

- (void)setSelectedObjectPosition:(RtVec3)position
{
	if (_selectedObject == NSNotFound)
		return;
	RtPrimitive* object = &_scene->primitives[_selectedObject];
	RtVec3 previous = object->position;
	if (rt_vec3_is_zero(rt_vec3_sub(position, previous)))
		return;
	object->position = position;
	NSError* error = nil;
	if ([_tracer uploadScene:_scene error:&error])
		[self beginAccumulation];
	else
	{
		object->position = previous;
		_objectDrag.index = NSNotFound;
		[self showMessage:@"Cannot Move Object" text:error.localizedDescription];
	}
	[self refreshGizmo];
}

- (void)moveSelectedObject:(RtVec3)offset
{
	_objectDrag.index = NSNotFound;
	if (_selectedObject != NSNotFound)
		[self setSelectedObjectPosition:rt_vec3_add(_scene->primitives[_selectedObject].position, offset)];
}

- (void)showKeyboardShortcuts
{
	[self showMessage:@"Scene Controls" text:
	    @"Click: select an object\nRight-drag or Shift-drag: pan the camera\nScroll: move the camera forward or back\n\n"
	     "With an object selected, drag a corner X/Y/Z handle to move it along that axis.\n"
	     "Tap Control or Tab: toggle Selection Mode to drag objects directly. In this mode, arrows browse objects and W A S D / R F move the selection.\n"
	     "Escape: clear selection and exit Selection Mode\n\n"
	     "Outside Selection Mode, drag or use the arrows to look around; W A S D and R F move the camera.\n"
	     "Page Up / Page Down: move the camera target\nSpace: restart render\n"
	     "⌘E: toggle Explore Scene (fast preview without accumulating samples)\n"
	     "P: quick-save a PPM image\nI: show camera position\nH: show this help\n⌘Q: quit"];
}

- (BOOL)handleSelectionKey:(unichar)key
{
	/* Small objects need finer nudges than Cornell-sized walls. */
	float step = 0.f;
	if (_selectedObject != NSNotFound)
	{
		const RtPrimitive* object = &_scene->primitives[_selectedObject];
		float size = object->shape == RT_SHAPE_QUAD ?
		    0.5f * fminf(rt_vec3_length(object->edge_u), rt_vec3_length(object->edge_v)) : object->radius;
		step = fminf(0.5f * CAMERA_RIG_MOVE_STEP, 0.15f * size);
	}
	switch (key)
	{
	case NSLeftArrowFunctionKey:
	case NSUpArrowFunctionKey: [self stepSelection:-1]; return YES;
	case NSRightArrowFunctionKey:
	case NSDownArrowFunctionKey: [self stepSelection:+1]; return YES;
	case 'a': [self moveSelectedObject:rt_vec3(-step, 0.f, 0.f)]; return YES;
	case 'd': [self moveSelectedObject:rt_vec3(step, 0.f, 0.f)]; return YES;
	case 'w': [self moveSelectedObject:rt_vec3(0.f, 0.f, -step)]; return YES;
	case 's': [self moveSelectedObject:rt_vec3(0.f, 0.f, step)]; return YES;
	case 'r': [self moveSelectedObject:rt_vec3(0.f, step, 0.f)]; return YES;
	case 'f': [self moveSelectedObject:rt_vec3(0.f, -step, 0.f)]; return YES;
	default: return NO;
	}
}

- (void)keyDown:(NSEvent*)event
{
	_controlTapPending = NO;
	NSString* chars = event.charactersIgnoringModifiers.lowercaseString;
	NSEventModifierFlags modifiers = NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption;
	if (chars.length == 0 || (event.modifierFlags & modifiers))
	{
		[super keyDown:event];
		return;
	}
	unichar key = [chars characterAtIndex:0];
	if (self.selectionMode && [self handleSelectionKey:key])
		return;
	const float step = CAMERA_RIG_MOVE_STEP;
	const float angle = CAMERA_RIG_ROTATE_STEP;

	switch (key)
	{
	case 27:
		[self clearSelection];
		self.selectionMode = NO;
		return;
	case '\t': self.selectionMode = !self.selectionMode; return;
	case 'p': [self saveQuickImage]; return;
	case 'h': [self showKeyboardShortcuts]; return;
	case 'i':
		[self showMessage:@"Camera Position" text:[NSString stringWithFormat:
		    @"Origin: (%.1f, %.1f, %.1f)\nTarget: (%.1f, %.1f, %.1f)",
		     _rig.origin.x, _rig.origin.y, _rig.origin.z, _rig.target.x, _rig.target.y, _rig.target.z]];
		return;
	case ' ': [self restartRender]; return;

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

	default: [super keyDown:event]; return;
	}
	[self cameraChanged];
}

@end
