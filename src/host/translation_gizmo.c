#include "translation_gizmo.h"

#define PANEL_MARGIN 14.f
#define HANDLE_LENGTH 36.f
#define HANDLE_MIN_LENGTH 11.f
#define HANDLE_MAX_LENGTH 36.f
#define HANDLE_PICK_RADIUS 9.f
#define HANDLE_PICK_START 10.f

static const RtVec3 world_axes[] = {{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}};

static GizmoPoint subtract(GizmoPoint a, GizmoPoint b)
{
	return (GizmoPoint){a.x - b.x, a.y - b.y};
}

static float dot(GizmoPoint a, GizmoPoint b)
{
	return a.x * b.x + a.y * b.y;
}

TranslationGizmo translation_gizmo_layout(RtCamera camera, RtVec3 pivot, float focus_depth, float width, float height)
{
	TranslationGizmo layout = {0};
	float inset = GIZMO_PANEL_HALF_SIZE + PANEL_MARGIN;
	if (width < 2.f * inset || height < 2.f * inset)
		return layout;

	RtVec3 offset = rt_vec3_sub(pivot, camera.origin);
	float depth = rt_vec3_dot(offset, camera.forward);
	float x = 0.f, y = 0.f;
	if (depth > RT_RAY_EPSILON)
	{
		x = rt_vec3_dot(offset, camera.right) / depth;
		y = rt_vec3_dot(offset, camera.up) / depth;
	}
	if (depth <= RT_RAY_EPSILON || fabsf(x) > camera.tan_half_fov_x || fabsf(y) > camera.tan_half_fov_y)
	{
		/* A selectable surface can extend into view even when its center is
		 * far outside it (e.g. the classic Cornell wall spheres). A corner
		 * control doesn't need that pivot to be visible. Use the center of
		 * the view at the focus depth as the reference for dragging. */
		depth = focus_depth;
		x = y = 0.f;
	}
	if (depth <= RT_RAY_EPSILON)
		return layout;

	float scale_x = 0.5f * width / camera.tan_half_fov_x;
	float scale_y = 0.5f * height / camera.tan_half_fov_y;
	layout.visible = true;
	layout.center = (GizmoPoint){width - inset, height - inset};
	for (GizmoAxis axis = GIZMO_AXIS_X; axis < GIZMO_AXIS_NONE; ++axis)
	{
		RtVec3 direction = world_axes[axis];
		float dz = rt_vec3_dot(direction, camera.forward);
		/* Project the derivative at the pivot, including the perspective
		 * motion of world axes that point partly toward or away from us. */
		float dx = scale_x * (rt_vec3_dot(direction, camera.right) - x * dz) / depth;
		float dy = -scale_y * (rt_vec3_dot(direction, camera.up) - y * dz) / depth;
		float points_per_unit = sqrtf(dx * dx + dy * dy);
		float length = HANDLE_LENGTH * points_per_unit * depth / scale_y;
		if (length < HANDLE_MIN_LENGTH)
			continue; /* collapsed axes cannot be dragged reliably */
		layout.handles[axis] = (GizmoHandle){
		    {dx / points_per_unit, dy / points_per_unit},
		    fminf(length, HANDLE_MAX_LENGTH), points_per_unit, dz / depth,
		};
	}

	/* When two axes project onto nearly the same line, keep the clearer
	 * one. The other axis is still available via keyboard or a new view. */
	for (GizmoAxis a = GIZMO_AXIS_X; a < GIZMO_AXIS_NONE; ++a)
	{
		for (GizmoAxis b = a + 1; b < GIZMO_AXIS_NONE; ++b)
		{
			GizmoHandle* first = &layout.handles[a];
			GizmoHandle* second = &layout.handles[b];
			if (first->length > 0.f && second->length > 0.f && dot(first->direction, second->direction) > 0.95f)
			{
				GizmoHandle* shorter = first->points_per_unit < second->points_per_unit ? first : second;
				shorter->length = 0.f;
			}
		}
	}
	return layout;
}

GizmoAxis translation_gizmo_pick(const TranslationGizmo* layout, GizmoPoint point)
{
	if (!layout->visible)
		return GIZMO_AXIS_NONE;
	GizmoPoint offset = subtract(point, layout->center);
	float best = HANDLE_PICK_RADIUS;
	GizmoAxis picked = GIZMO_AXIS_NONE;
	for (GizmoAxis axis = GIZMO_AXIS_X; axis < GIZMO_AXIS_NONE; ++axis)
	{
		GizmoHandle handle = layout->handles[axis];
		if (handle.length == 0.f)
			continue;
		float along = dot(offset, handle.direction);
		float across = fabsf(offset.x * handle.direction.y - offset.y * handle.direction.x);
		if (along >= HANDLE_PICK_START && along <= handle.length + GIZMO_HANDLE_LABEL_OFFSET + HANDLE_PICK_RADIUS && across < best)
		{
			best = across;
			picked = axis;
		}
	}
	return picked;
}

RtVec3 translation_gizmo_drag(const TranslationGizmo* layout, GizmoAxis axis, GizmoPoint start, GizmoPoint point)
{
	if (!layout->visible || axis >= GIZMO_AXIS_NONE)
		return rt_vec3_zero();
	GizmoHandle handle = layout->handles[axis];
	if (handle.length == 0.f)
		return rt_vec3_zero();
	float points = dot(subtract(point, start), handle.direction);
	/* Invert points = t * points_per_unit / (1 + t * depth_slope).
	 * Stop before the vanishing point so a long drag cannot throw the
	 * object through infinity. Shorter gestures remain perspective-correct. */
	float limit = 0.7f * handle.points_per_unit;
	if (points * handle.depth_slope > limit)
		points = limit / handle.depth_slope;
	float amount = points / (handle.points_per_unit - points * handle.depth_slope);
	return rt_vec3_scale(world_axes[axis], amount);
}
