#import "shader_compiler.h"

static NSString* const kShaderRelativePath = @"src/backends/metal/shaders/path_tracer.metal";

static NSError* MakeError(NSString* message)
{
	return [NSError errorWithDomain:@"RTShaderLibrary"
	                           code:1
	                       userInfo:@{NSLocalizedDescriptionKey : message}];
}

static BOOL IsSourceRoot(NSString* dir)
{
	return [[NSFileManager defaultManager]
	    fileExistsAtPath:[dir stringByAppendingPathComponent:kShaderRelativePath]];
}

NSString* RTFindSourceRoot(void)
{
	NSMutableArray<NSString*>* candidates = [NSMutableArray array];
	NSString* fromEnv = NSProcessInfo.processInfo.environment[@"RT_SOURCE_ROOT"];
	if (fromEnv)
		[candidates addObject:fromEnv];
	NSString* bundleResources = NSBundle.mainBundle.resourcePath;
	if (bundleResources)
		[candidates addObject:bundleResources];
#ifdef RT_SOURCE_ROOT
	[candidates addObject:@RT_SOURCE_ROOT];
#endif
	NSString* executableDir = [NSBundle.mainBundle.executablePath stringByDeletingLastPathComponent];
	if (executableDir)
		[candidates addObject:[executableDir stringByDeletingLastPathComponent]]; /* build/.. */
	[candidates addObject:NSFileManager.defaultManager.currentDirectoryPath];

	for (NSString* dir in candidates)
		if (IsSourceRoot(dir))
			return dir;
	return nil;
}

static NSString* ResolveInclude(NSString* name, NSString* includingDir, NSArray<NSString*>* includeDirs)
{
	NSFileManager* fm = NSFileManager.defaultManager;
	NSString* local = [includingDir stringByAppendingPathComponent:name];
	if ([fm fileExistsAtPath:local])
		return local.stringByStandardizingPath;
	for (NSString* dir in includeDirs)
	{
		NSString* candidate = [dir stringByAppendingPathComponent:name];
		if ([fm fileExistsAtPath:candidate])
			return candidate.stringByStandardizingPath;
	}
	return nil;
}

static BOOL AppendExpanded(NSMutableString* output, NSString* path, NSArray<NSString*>* includeDirs,
                           NSMutableSet<NSString*>* visited, NSError** error)
{
	NSString* text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:error];
	if (!text)
		return NO;
	[visited addObject:path];

	NSRegularExpression* includePattern =
	    [NSRegularExpression regularExpressionWithPattern:@"^\\s*#\\s*include\\s*\"([^\"]+)\""
	                                              options:0
	                                                error:nil];
	NSArray<NSString*>* lines = [text componentsSeparatedByString:@"\n"];
	[output appendFormat:@"#line 1 \"%@\"\n", path];

	for (NSUInteger i = 0; i < lines.count; ++i)
	{
		NSString* line = lines[i];
		NSTextCheckingResult* match = [includePattern firstMatchInString:line
		                                                         options:0
		                                                           range:NSMakeRange(0, line.length)];
		if (!match)
		{
			[output appendFormat:@"%@\n", line];
			continue;
		}

		NSString* name = [line substringWithRange:[match rangeAtIndex:1]];
		NSString* resolved = ResolveInclude(name, path.stringByDeletingLastPathComponent, includeDirs);
		if (!resolved)
		{
			if (error)
				*error = MakeError([NSString stringWithFormat:@"%@:%lu: cannot find include \"%@\"",
				                                              path, (unsigned long)(i + 1), name]);
			return NO;
		}
		if (![visited containsObject:resolved] &&
		    !AppendExpanded(output, resolved, includeDirs, visited, error))
			return NO;
		[output appendFormat:@"#line %lu \"%@\"\n", (unsigned long)(i + 2), path];
	}
	return YES;
}

NSString* RTExpandIncludes(NSString* path, NSArray<NSString*>* includeDirs, NSError** error)
{
	NSMutableString* output = [NSMutableString string];
	NSMutableSet<NSString*>* visited = [NSMutableSet set];
	return AppendExpanded(output, path.stringByStandardizingPath, includeDirs, visited, error) ? output : nil;
}

id<MTLLibrary> RTCompileShaderLibrary(id<MTLDevice> device, NSString* sourceRoot, NSError** error)
{
	NSString* shaderPath = [sourceRoot stringByAppendingPathComponent:kShaderRelativePath];
	NSString* includeDir = [sourceRoot stringByAppendingPathComponent:@"src"];
	NSString* source = RTExpandIncludes(shaderPath, @[ includeDir ], error);
	if (!source)
		return nil;

	MTLCompileOptions* options = [MTLCompileOptions new];
	options.languageVersion = MTLLanguageVersion2_3;
	return [device newLibraryWithSource:source options:options error:error];
}
