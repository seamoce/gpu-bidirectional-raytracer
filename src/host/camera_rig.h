/*
 * camera_rig.h - user-controlled camera position (eye + look-at target) and
 * the movements bound to keyboard keys. Pure math, no windowing code.
 */
#ifndef HOST_CAMERA_RIG_H
#define HOST_CAMERA_RIG_H

#include "kernel/rt_camera.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CAMERA_RIG_MOVE_STEP 10.0f
#define CAMERA_RIG_ROTATE_STEP (2.f * RT_PI / 180.f)

typedef struct CameraRig
{
	RtVec3 origin;
	RtVec3 target;
} CameraRig;

/* Translates eye and target along the viewing direction, camera right, or world up. */
void camera_rig_move_forward(CameraRig* rig, float distance);
void camera_rig_move_right(CameraRig* rig, float distance);
void camera_rig_move_up(CameraRig* rig, float distance);

/* Translates in the image plane, even when the camera is pitched. */
void camera_rig_pan(CameraRig* rig, float right, float up);

/* Rotates the target around the eye (yaw about world Y, pitch about camera right). */
void camera_rig_yaw(CameraRig* rig, float radians);
void camera_rig_pitch(CameraRig* rig, float radians);

/* Moves only the target vertically (PageUp / PageDown). */
void camera_rig_tilt_target(CameraRig* rig, float distance);

RtCamera camera_rig_to_camera(const CameraRig* rig, uint32_t width, uint32_t height);

#ifdef __cplusplus
}
#endif

#endif /* HOST_CAMERA_RIG_H */
