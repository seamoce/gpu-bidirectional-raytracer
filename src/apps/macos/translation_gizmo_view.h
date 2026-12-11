#import <Cocoa/Cocoa.h>
#include "host/translation_gizmo.h"

/* A display-only overlay. The canvas owns picking and drag state. */
@interface TranslationGizmoView : NSView
- (void)showLayout:(TranslationGizmo)layout activeAxis:(GizmoAxis)axis;
@end
