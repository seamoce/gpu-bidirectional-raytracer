#import "translation_gizmo_view.h"

static NSColor* AxisColor(GizmoAxis axis)
{
	switch (axis)
	{
	case GIZMO_AXIS_X: return [NSColor colorWithSRGBRed:1.0 green:0.35 blue:0.43 alpha:1.0];
	case GIZMO_AXIS_Y: return [NSColor colorWithSRGBRed:0.40 green:0.90 blue:0.58 alpha:1.0];
	case GIZMO_AXIS_Z: return [NSColor colorWithSRGBRed:0.39 green:0.66 blue:1.0 alpha:1.0];
	default: return NSColor.whiteColor;
	}
}

static NSPoint Along(NSPoint center, GizmoPoint direction, CGFloat length)
{
	return NSMakePoint(center.x + length * direction.x, center.y + length * direction.y);
}

@implementation TranslationGizmoView
{
	TranslationGizmo _layout;
	GizmoAxis _activeAxis;
}

- (BOOL)isFlipped
{
	return YES;
}

- (NSView*)hitTest:(NSPoint)point
{
	return nil;
}

- (void)showLayout:(TranslationGizmo)layout activeAxis:(GizmoAxis)axis
{
	_layout = layout;
	_activeAxis = axis;
	self.hidden = !layout.visible;
	if (layout.visible)
		self.needsDisplay = YES;
}

- (void)drawRect:(NSRect)dirtyRect
{
	if (!_layout.visible)
		return;
	NSPoint center = NSMakePoint(_layout.center.x, _layout.center.y);
	CGFloat half = GIZMO_PANEL_HALF_SIZE;
	NSBezierPath* panel = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(center.x - half, center.y - half, 2 * half, 2 * half)
	                                                     xRadius:10 yRadius:10];
	[[NSColor colorWithSRGBRed:0.06 green:0.08 blue:0.10 alpha:0.62] setFill];
	[panel fill];
	[[NSColor colorWithWhite:1 alpha:0.20] setStroke];
	panel.lineWidth = 1;
	[panel stroke];

	NSColor* ink = [NSColor colorWithSRGBRed:0.06 green:0.08 blue:0.10 alpha:0.90];
	for (GizmoAxis axis = GIZMO_AXIS_X; axis < GIZMO_AXIS_NONE; ++axis)
	{
		GizmoHandle handle = _layout.handles[axis];
		if (handle.length == 0.f)
			continue;

		GizmoPoint direction = handle.direction;
		GizmoPoint side = {-direction.y, direction.x};
		NSPoint tip = Along(center, direction, handle.length);
		NSPoint tail = Along(tip, direction, -8);
		NSBezierPath* arrow = [NSBezierPath bezierPath];
		arrow.lineJoinStyle = NSLineJoinStyleRound;
		arrow.lineCapStyle = NSLineCapStyleRound;
		[arrow moveToPoint:center];
		[arrow lineToPoint:tip];
		[arrow moveToPoint:Along(tail, side, -4)];
		[arrow lineToPoint:tip];
		[arrow lineToPoint:Along(tail, side, 4)];
		BOOL active = _activeAxis == axis;
		NSColor* color = AxisColor(axis);
		arrow.lineWidth = active ? 7 : 5;
		[ink setStroke];
		[arrow stroke];
		arrow.lineWidth = active ? 4 : 2.5;
		[color setStroke];
		[arrow stroke];

		NSPoint label = Along(tip, direction, GIZMO_HANDLE_LABEL_OFFSET);
		[ink setFill];
		[[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(label.x - 7, label.y - 7, 14, 14)
		                               xRadius:4 yRadius:4] fill];
		NSString* name = @[@"X", @"Y", @"Z"][axis];
		NSDictionary* style = @{NSFontAttributeName: [NSFont monospacedSystemFontOfSize:9 weight:NSFontWeightBold],
		                        NSForegroundColorAttributeName: color};
		NSSize size = [name sizeWithAttributes:style];
		[name drawAtPoint:NSMakePoint(label.x - size.width / 2, label.y - size.height / 2) withAttributes:style];
	}
	[ink setFill];
	[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(center.x - 5, center.y - 5, 10, 10)] fill];
	[NSColor.whiteColor setFill];
	[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(center.x - 2, center.y - 2, 4, 4)] fill];
}

@end
