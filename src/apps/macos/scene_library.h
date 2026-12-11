/* A native chooser for curated scenes, with a shortcut to the system file picker. */
#import <Cocoa/Cocoa.h>

NS_ASSUME_NONNULL_BEGIN

void RTPresentSceneLibrary(NSWindow* window, NSString* currentScene,
                           void (^openPreset)(NSString* filename, NSString* title),
                           void (^browseFiles)(void));

NS_ASSUME_NONNULL_END
