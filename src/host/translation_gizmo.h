/* Camera projection, hit testing, and dragging for a screen-space move gizmo. */
#ifndef HOST_TRANSLATION_GIZMO_H
#define HOST_TRANSLATION_GIZMO_H

#include "kernel/rt_camera.h"

typedef struct GizmoPoint
{
	float x, y; /* view points from the top-left (not drawable pixels) */
} GizmoPoint;

typedef enum GizmoAxis
{
	GIZMO_AXIS_X,
	GIZMO_AXIS_Y,
	GIZMO_AXIS_Z,
	GIZMO_AXIS_NONE,
} GizmoAxis;

typedef struct GizmoHandle
{
	GizmoPoint direction; /* screen-space unit direction of the positive world axis */
	float length;         /* zero for hidden or poorly projected axes */
	float points_per_unit;
	float depth_slope;
} GizmoHandle;

enum
{
	GIZMO_PANEL_HALF_SIZE = 56,
	GIZMO_HANDLE_LABEL_OFFSET = 11,
};

typedef struct TranslationGizmo
{
	bool visible;
	GizmoPoint center; /* bottom-right panel center, independent of the object pivot */
	GizmoHandle handles[GIZMO_AXIS_NONE];
} TranslationGizmo;

/* Offscreen or behind-camera pivots use the camera's focus depth for drag scale. */
TranslationGizmo translation_gizmo_layout(RtCamera camera, RtVec3 pivot, float focus_depth, float width, float height);
GizmoAxis translation_gizmo_pick(const TranslationGizmo* layout, GizmoPoint point);
/* Use the layout captured when the drag began, not the moving overlay layout. */
RtVec3 translation_gizmo_drag(const TranslationGizmo* layout, GizmoAxis axis, GizmoPoint start, GizmoPoint point);

#endif /* HOST_TRANSLATION_GIZMO_H */
