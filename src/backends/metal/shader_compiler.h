/*
 * shader_compiler.h - locating and compiling the Metal shader source.
 *
 * Shaders are compiled at runtime from source so the app builds with the
 * Xcode Command Line Tools alone (the offline `metal` compiler needs the
 * full Xcode). Metal's runtime compiler has no include path option, so
 * local #include "..." directives are expanded here first.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

NS_ASSUME_NONNULL_BEGIN

/* Repository root (contains src/kernel and src/backends/metal/shaders), or nil if not found. */
NSString* _Nullable RTFindSourceRoot(void);

/* Reads `path` and recursively inlines every #include "..." found in `includeDirs`. */
NSString* _Nullable RTExpandIncludes(NSString* path, NSArray<NSString*>* includeDirs,
                                     NSError* _Nullable* _Nullable error);

id<MTLLibrary> _Nullable RTCompileShaderLibrary(id<MTLDevice> device, NSString* sourceRoot,
                                                NSError* _Nullable* _Nullable error);

NS_ASSUME_NONNULL_END
