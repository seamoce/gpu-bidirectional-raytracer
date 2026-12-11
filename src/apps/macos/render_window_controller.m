#import "render_window_controller.h"

#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "host/scene_loader.h"
#import "backends/metal/shader_compiler.h"
#import "render_view.h"
#import "scene_library.h"

static NSString* const kOpenItem = @"open-scene";
static NSString* const kPauseItem = @"pause-render";
static NSString* const kExploreItem = @"explore-scene";
static NSString* const kRestartItem = @"restart-render";
static NSString* const kDepthItem = @"light-depth";
static NSString* const kSizeItem = @"image-size";
static NSString* const kExportItem = @"export-image";

static const NSSize kImageSizes[] = {{640, 480}, {800, 600}, {1280, 720}, {1920, 1080}, {3840, 2160}};
static const NSUInteger kImageSizeCount = sizeof(kImageSizes) / sizeof(kImageSizes[0]);
static const uint32_t kMaxImageDimension = 8192u;
static const uint32_t kMaxImagePixels = 16u * 1024u * 1024u;

static NSURL* PresetSceneURL(NSString* filename)
{
	NSURL* bundled = [NSBundle.mainBundle URLForResource:filename.stringByDeletingPathExtension
	                                      withExtension:filename.pathExtension subdirectory:@"assets/scenes"];
	if (bundled)
		return bundled;
	NSString* root = RTFindSourceRoot();
	NSString* path = [[root stringByAppendingPathComponent:@"assets/scenes"] stringByAppendingPathComponent:filename];
	return path && [NSFileManager.defaultManager isReadableFileAtPath:path] ? [NSURL fileURLWithPath:path] : nil;
}

static NSString* ImageSizeTitle(uint32_t width, uint32_t height)
{
	return [NSString stringWithFormat:@"%u × %u", width, height];
}

static BOOL ParsePositiveNumber(NSString* input, uint32_t maxValue, uint32_t* result)
{
	NSString* text = [input stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
	NSScanner* scanner = [NSScanner scannerWithString:text];
	scanner.charactersToBeSkipped = nil;
	long long value;
	if (![scanner scanLongLong:&value] || !scanner.isAtEnd || value < 1 || value > maxValue)
		return NO;
	*result = (uint32_t)value;
	return YES;
}

static void ShowAlert(NSWindow* window, NSString* title, NSString* details)
{
	NSAlert* alert = [NSAlert new];
	alert.messageText = title;
	alert.informativeText = details;
	[alert beginSheetModalForWindow:window completionHandler:nil];
}

/* The numeric sheet owns its editable fields until Apply or Cancel. */
static void EditNumbers(NSWindow* window, NSString* title, NSString* details, NSArray<NSString*>* labels,
                        NSArray<NSNumber*>* values, void (^apply)(NSArray<NSString*>*))
{
	NSAlert* alert = [NSAlert new];
	alert.messageText = title;
	alert.informativeText = details;
	[alert addButtonWithTitle:@"Apply"];
	[alert addButtonWithTitle:@"Cancel"];

	NSMutableArray<NSTextField*>* fields = [NSMutableArray array];
	NSMutableArray<NSArray<NSView*>*>* rows = [NSMutableArray array];
	for (NSUInteger i = 0; i < labels.count; ++i)
	{
		NSTextField* field = [NSTextField textFieldWithString:values[i].stringValue];
		field.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
		[field.widthAnchor constraintEqualToConstant:94].active = YES;
		[field setAccessibilityLabel:labels[i]];
		[fields addObject:field];
		[rows addObject:@[[NSTextField labelWithString:labels[i]], field]];
	}
	NSGridView* grid = [NSGridView gridViewWithViews:rows];
	grid.columnSpacing = 12;
	grid.rowSpacing = 8;
	grid.rowAlignment = NSGridRowAlignmentFirstBaseline;
	[grid setFrameSize:grid.fittingSize];
	alert.accessoryView = grid;
	alert.window.initialFirstResponder = fields.firstObject;
	[alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse response) {
		if (response == NSAlertFirstButtonReturn)
		{
			[alert.window makeFirstResponder:nil];
			apply([fields valueForKey:@"stringValue"]);
		}
	}];
}

/* Read-only overlays: drags and wheel events go to the canvas below them. */
@interface ViewerHUD : NSVisualEffectView
- (instancetype)initWithContent:(NSView*)content verticalPadding:(CGFloat)verticalPadding;
@end

@implementation ViewerHUD
- (instancetype)initWithContent:(NSView*)content verticalPadding:(CGFloat)verticalPadding
{
	if (!(self = [super initWithFrame:NSZeroRect]))
		return nil;
	self.translatesAutoresizingMaskIntoConstraints = NO;
	self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
	self.material = NSVisualEffectMaterialHUDWindow;
	self.state = NSVisualEffectStateActive;
	self.blendingMode = NSVisualEffectBlendingModeWithinWindow;
	self.wantsLayer = YES;
	self.layer.cornerRadius = 9;
	self.layer.masksToBounds = YES;
	content.translatesAutoresizingMaskIntoConstraints = NO;
	[self addSubview:content];
	[NSLayoutConstraint activateConstraints:@[
		[content.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:12],
		[content.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-12],
		[content.topAnchor constraintEqualToAnchor:self.topAnchor constant:verticalPadding],
		[content.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-verticalPadding],
	]];
	return self;
}

- (NSView*)hitTest:(NSPoint)point
{
	return nil;
}
@end

static ViewerHUD* MakeControlsHUD(void)
{
	NSTextField* heading = [NSTextField labelWithString:@"SCENE CONTROLS"];
	heading.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightSemibold];
	heading.textColor = [NSColor colorWithRed:0.68 green:0.91 blue:0.82 alpha:1];
	NSArray<NSArray<NSString*>*>* controls = @[
		@[@"Look around", @"Drag in camera mode"],
		@[@"Pan", @"Right-drag / ⇧ drag"],
		@[@"Move in / out", @"Scroll"],
		@[@"Move camera", @"W A S D · R F"],
		@[@"Explore / render", @"⌘E"],
		@[@"Select object", @"Click"],
		@[@"Move selection", @"Drag a corner X/Y/Z handle"],
		@[@"Drag objects directly", @"Tap Control / Tab first"],
		@[@"Browse in selection mode", @"Arrow keys"],
		@[@"All controls", @"H"],
	];
	NSMutableArray<NSArray<NSView*>*>* rows = [NSMutableArray array];
	for (NSArray<NSString*>* control in controls)
	{
		NSTextField* action = [NSTextField labelWithString:control[0]];
		action.font = [NSFont systemFontOfSize:11 weight:NSFontWeightMedium];
		action.textColor = [NSColor colorWithWhite:0.96 alpha:1];
		NSTextField* gesture = [NSTextField labelWithString:control[1]];
		gesture.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
		gesture.textColor = [NSColor colorWithWhite:0.86 alpha:1];
		[rows addObject:@[action, gesture]];
	}
	NSGridView* grid = [NSGridView gridViewWithViews:rows];
	grid.columnSpacing = 14;
	grid.rowSpacing = 5;
	grid.rowAlignment = NSGridRowAlignmentFirstBaseline;
	NSStackView* content = [NSStackView stackViewWithViews:@[heading, grid]];
	content.orientation = NSUserInterfaceLayoutOrientationVertical;
	content.alignment = NSLayoutAttributeLeading;
	content.spacing = 9;
	return [[ViewerHUD alloc] initWithContent:content verticalPadding:11];
}

@interface RenderWindowController () <NSToolbarDelegate, NSMenuItemValidation, NSToolbarItemValidation>
@end

@implementation RenderWindowController
{
	id<MTLLibrary> _library;
	RenderConfig _config;
	RenderView* _canvas;
	NSView* _stage;
	NSLayoutConstraint* _aspect;
	ViewerHUD* _hud;
	ViewerHUD* _controlsHUD;
	ViewerHUD* _selectionHUD;
	NSTextField* _selectionModeLabel;
	NSTextField* _selectionNameLabel;
	NSTextField* _selectionDetailLabel;
	NSTextField* _hudLabel;
	NSToolbarItem* _pauseButton;
	NSToolbarItem* _exploreButton;
	NSTimer* _hudTimer;
	NSString* _sceneName;
}

- (instancetype)initWithTracer:(MetalPathTracer*)tracer
                       library:(id<MTLLibrary>)library
                         queue:(id<MTLCommandQueue>)queue
                         scene:(Scene*)scene
                       options:(const CliOptions*)options
{
	NSSize screen = NSScreen.mainScreen.visibleFrame.size;
	NSSize start = NSMakeSize(MAX(580, MIN(options->render.width, screen.width - 80)),
	                         MAX(360, MIN(options->render.height, screen.height - 160)));
	NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, start.width, start.height)
	                                                 styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
	                                                           NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
	                                                   backing:NSBackingStoreBuffered
	                                                     defer:NO];
	if (!(self = [super initWithWindow:window]))
		return nil;

	_library = library;
	_config = options->render;
	_sceneName = options->scene_path ? [@(options->scene_path) lastPathComponent].stringByDeletingPathExtension : @"Cornell Box";
	window.contentMinSize = NSMakeSize(580, 320);
	window.toolbarStyle = NSWindowToolbarStyleUnified;
	window.title = [NSString stringWithFormat:@"BDPT — %@", _sceneName];
	_canvas = [[RenderView alloc] initWithFrame:NSZeroRect tracer:tracer library:library queue:queue scene:scene
	                               outputPath:@(options->output_path)];
	[self buildStage];

	NSToolbar* toolbar = [[NSToolbar alloc] initWithIdentifier:@"BDPT.RenderToolbar"];
	toolbar.delegate = self;
	toolbar.displayMode = NSToolbarDisplayModeIconAndLabel;
	window.toolbar = toolbar;
	return self;
}

- (void)dealloc
{
	[_hudTimer invalidate];
}

- (void)present
{
	[self installMenus];
	[self.window center];
	[self showWindow:nil];
	[self.window makeKeyAndOrderFront:nil];
	[self.window makeFirstResponder:_canvas];
	[self refreshHUD];
	__weak RenderWindowController* weakSelf = self;
	_hudTimer = [NSTimer timerWithTimeInterval:0.25 repeats:YES block:^(NSTimer* timer) {
		(void)timer;
		[weakSelf refreshHUD];
	}];
	[NSRunLoop.mainRunLoop addTimer:_hudTimer forMode:NSRunLoopCommonModes];
}

/* --------------------------------------------------------- canvas and HUD */

- (void)buildStage
{
	_stage = [NSView new];
	_stage.wantsLayer = YES;
	_stage.layer.backgroundColor = [NSColor colorWithWhite:0.072 alpha:1].CGColor;
	self.window.contentView = _stage;
	_canvas.translatesAutoresizingMaskIntoConstraints = NO;
	[_stage addSubview:_canvas];

	NSLayoutConstraint* fillWidth = [_canvas.widthAnchor constraintEqualToAnchor:_stage.widthAnchor];
	NSLayoutConstraint* fillHeight = [_canvas.heightAnchor constraintEqualToAnchor:_stage.heightAnchor];
	fillWidth.priority = NSLayoutPriorityDefaultHigh;
	fillHeight.priority = NSLayoutPriorityDefaultHigh;
	[NSLayoutConstraint activateConstraints:@[
		[_canvas.centerXAnchor constraintEqualToAnchor:_stage.centerXAnchor],
		[_canvas.centerYAnchor constraintEqualToAnchor:_stage.centerYAnchor],
		[_canvas.widthAnchor constraintLessThanOrEqualToAnchor:_stage.widthAnchor],
		[_canvas.heightAnchor constraintLessThanOrEqualToAnchor:_stage.heightAnchor],
		fillWidth, fillHeight,
	]];
	[self updateAspect];

	NSView* gizmo = _canvas.translationGizmoOverlay;
	gizmo.translatesAutoresizingMaskIntoConstraints = NO;
	[_stage addSubview:gizmo positioned:NSWindowAbove relativeTo:_canvas];
	[NSLayoutConstraint activateConstraints:@[
		[gizmo.leadingAnchor constraintEqualToAnchor:_canvas.leadingAnchor],
		[gizmo.trailingAnchor constraintEqualToAnchor:_canvas.trailingAnchor],
		[gizmo.topAnchor constraintEqualToAnchor:_canvas.topAnchor],
		[gizmo.bottomAnchor constraintEqualToAnchor:_canvas.bottomAnchor],
	]];

	_hudLabel = [NSTextField labelWithString:@""];
	_hud = [[ViewerHUD alloc] initWithContent:_hudLabel verticalPadding:8];
	[_stage addSubview:_hud positioned:NSWindowAbove relativeTo:gizmo];
	_controlsHUD = MakeControlsHUD();
	_controlsHUD.hidden = [NSUserDefaults.standardUserDefaults boolForKey:@"BDPTControlsHUDHidden"];
	[_stage addSubview:_controlsHUD positioned:NSWindowAbove relativeTo:gizmo];
	[self buildSelectionHUD];
	[NSLayoutConstraint activateConstraints:@[
		[_hud.leadingAnchor constraintEqualToAnchor:_stage.leadingAnchor constant:16],
		[_hud.bottomAnchor constraintEqualToAnchor:_stage.bottomAnchor constant:-16],
		[_controlsHUD.trailingAnchor constraintEqualToAnchor:_stage.trailingAnchor constant:-16],
		[_controlsHUD.topAnchor constraintEqualToAnchor:_stage.topAnchor constant:16],
	]];
}

- (void)buildSelectionHUD
{
	_selectionModeLabel = [NSTextField labelWithString:@"SELECTED OBJECT"];
	_selectionModeLabel.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightSemibold];
	_selectionModeLabel.textColor = [NSColor colorWithRed:0.68 green:0.91 blue:0.82 alpha:1];
	_selectionNameLabel = [NSTextField labelWithString:@""];
	_selectionNameLabel.font = [NSFont systemFontOfSize:14 weight:NSFontWeightSemibold];
	_selectionNameLabel.textColor = [NSColor colorWithWhite:0.98 alpha:1];
	_selectionDetailLabel = [NSTextField labelWithString:@""];
	_selectionDetailLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
	_selectionDetailLabel.textColor = [NSColor colorWithWhite:0.87 alpha:1];
	NSStackView* labels = [NSStackView stackViewWithViews:@[_selectionModeLabel, _selectionNameLabel, _selectionDetailLabel]];
	labels.orientation = NSUserInterfaceLayoutOrientationVertical;
	labels.alignment = NSLayoutAttributeLeading;
	labels.spacing = 4;
	_selectionHUD = [[ViewerHUD alloc] initWithContent:labels verticalPadding:11];
	_selectionHUD.hidden = YES;
	[_stage addSubview:_selectionHUD positioned:NSWindowAbove relativeTo:_canvas.translationGizmoOverlay];
	[NSLayoutConstraint activateConstraints:@[
		[_selectionHUD.leadingAnchor constraintEqualToAnchor:_stage.leadingAnchor constant:16],
		[_selectionHUD.topAnchor constraintEqualToAnchor:_stage.topAnchor constant:16],
	]];
}

- (void)updateAspect
{
	_aspect.active = NO;
	_aspect = [_canvas.widthAnchor constraintEqualToAnchor:_canvas.heightAnchor
	                                           multiplier:(CGFloat)_config.width / _config.height];
	_aspect.active = YES;
}

- (void)refreshSelectionHUD
{
	NSString* object = _canvas.selectedObjectName;
	_selectionHUD.hidden = !_canvas.selectionMode && !object;
	if (_selectionHUD.hidden)
		return;
	_selectionModeLabel.stringValue = _canvas.selectionMode ? @"SELECTION MODE" : @"SELECTED OBJECT";
	_selectionNameLabel.stringValue = object ?: @"Drag an object or use the arrows";
	_selectionDetailLabel.stringValue = _canvas.selectedObjectLocation ?: @"Tap Control or Tab to exit";
}

- (void)refreshHUD
{
	[self refreshSelectionHUD];
	NSString* state = _canvas.renderError ? @"Failed" : _canvas.isExploring ? @"Exploring" : _canvas.isRenderPaused ? @"Paused" : @"Rendering";
	NSString* exploreLabel = _canvas.isExploring ? @"Render" : @"Explore";
	if (_exploreButton && ![_exploreButton.label isEqualToString:exploreLabel])
	{
		_exploreButton.label = exploreLabel;
		_exploreButton.image = [NSImage imageWithSystemSymbolName:_canvas.isExploring ? @"play.fill" : @"viewfinder"
		                                     accessibilityDescription:exploreLabel];
	}
	NSString* pauseLabel = _canvas.renderError ? @"Retry" : _canvas.isRenderPaused ? @"Resume" : @"Pause";
	if (_pauseButton && ![_pauseButton.label isEqualToString:pauseLabel])
	{
		_pauseButton.label = pauseLabel;
		_pauseButton.image = [NSImage imageWithSystemSymbolName:_canvas.isRenderPaused ? @"play.fill" : @"pause.fill"
		                              accessibilityDescription:pauseLabel];
	}
	if (_hud.hidden)
		return;

	NSString* details = _canvas.isExploring ? @"   Geometry preview · No sampling · ⌘E to render" :
	    [NSString stringWithFormat:@"   %u spp    %.1f s   ·   Light depth %u   ·   %@",
	                     _canvas.completedSamples, _canvas.renderSeconds, _config.max_light_depth,
	                     ImageSizeTitle(_config.width, _config.height)];
	NSString* text = [NSString stringWithFormat:@"● %@%@", state, details];
	if ([_hudLabel.stringValue isEqualToString:text])
		return;
	NSMutableAttributedString* label = [[NSMutableAttributedString alloc] initWithString:text attributes:@{
		NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium],
		NSForegroundColorAttributeName: [NSColor colorWithWhite:0.94 alpha:1],
	}];
	NSColor* lamp = _canvas.renderError ? [NSColor colorWithRed:1 green:0.49 blue:0.42 alpha:1]
	               : _canvas.isRenderPaused ? [NSColor colorWithRed:1 green:0.76 blue:0.34 alpha:1]
	               : [NSColor colorWithRed:0.56 green:0.90 blue:0.72 alpha:1];
	[label addAttribute:NSForegroundColorAttributeName value:lamp range:NSMakeRange(0, 1)];
	_hudLabel.attributedStringValue = label;
	[_hudLabel setAccessibilityLabel:[state stringByAppendingString:details]];
	_hud.toolTip = _canvas.isExploring ? @"Drag to look around, scroll to move, or use W A S D and R F." :
	    _canvas.renderError.localizedDescription ?: @"Completed samples · Active render time · Light path depth · Output size";
}

/* --------------------------------------------------------- menus and toolbar */

- (NSMenuItem*)item:(NSString*)title action:(SEL)action key:(NSString*)key
{
	NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
	item.target = self;
	return item;
}

- (NSMenu*)submenu:(NSString*)title of:(NSMenu*)parent
{
	NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:nil keyEquivalent:@""];
	NSMenu* menu = [[NSMenu alloc] initWithTitle:title];
	item.submenu = menu;
	[parent addItem:item];
	return menu;
}

- (void)installMenus
{
	NSMenu* bar = [NSMenu new];
	NSMenu* app = [self submenu:@"BDPT" of:bar];
	[app addItem:[self item:@"About BDPT" action:@selector(showProjectInfo:) key:@""]];
	[app addItem:NSMenuItem.separatorItem];
	[app addItemWithTitle:@"Quit BDPT" action:@selector(terminate:) keyEquivalent:@"q"];

	NSMenu* file = [self submenu:@"File" of:bar];
	[file addItem:[self item:@"Open Scene…" action:@selector(openScene:) key:@"o"]];
	[file addItem:[self item:@"Browse Files…" action:@selector(browseSceneFiles:) key:@"O"]];
	[file addItem:NSMenuItem.separatorItem];
	NSMenuItem* export = [self item:@"Export PNG…" action:@selector(exportPNG:) key:@"S"];
	[file addItem:export];

	NSMenu* render = [self submenu:@"Render" of:bar];
	[render addItem:[self item:@"Pause" action:@selector(togglePaused:) key:@""]];
	[render addItem:[self item:@"Explore Scene" action:@selector(toggleExploring:) key:@"e"]];
	[render addItem:[self item:@"Restart" action:@selector(restart:) key:@"r"]];
	[render addItem:NSMenuItem.separatorItem];
	NSMenu* depths = [self submenu:@"Light Path Depth" of:render];
	for (NSNumber* number in @[@1, @2, @4, @8])
	{
		NSMenuItem* item = [self item:[NSString stringWithFormat:@"%@", number]
		                       action:@selector(chooseDepth:) key:@""];
		item.tag = number.integerValue;
		[depths addItem:item];
	}
	[depths addItem:NSMenuItem.separatorItem];
	[depths addItem:[self item:@"Custom…" action:@selector(editDepth:) key:@""]];
	NSMenu* sizes = [self submenu:@"Image Size" of:render];
	for (NSUInteger i = 0; i < kImageSizeCount; ++i)
	{
		NSSize size = kImageSizes[i];
		NSMenuItem* item = [self item:ImageSizeTitle((uint32_t)size.width, (uint32_t)size.height)
		                       action:@selector(chooseSize:) key:@""];
		item.tag = (NSInteger)i;
		[sizes addItem:item];
	}
	[sizes addItem:NSMenuItem.separatorItem];
	[sizes addItem:[self item:@"Custom…" action:@selector(editSize:) key:@"I"]];

	NSMenu* scene = [self submenu:@"Scene" of:bar];
	[scene addItem:[self item:@"Selection Mode" action:@selector(toggleSelectionMode:) key:@""]];
	[scene addItem:[self item:@"Select Next Object" action:@selector(selectNextObject:) key:@""]];
	[scene addItem:[self item:@"Select Previous Object" action:@selector(selectPreviousObject:) key:@""]];
	[scene addItem:[self item:@"Clear Selection" action:@selector(clearObjectSelection:) key:@""]];

	NSMenu* view = [self submenu:@"View" of:bar];
	[view addItem:[self item:@"Show HUD" action:@selector(toggleHUD:) key:@"H"]];
	[view addItem:[self item:@"Show Controls HUD" action:@selector(toggleControlsHUD:) key:@"K"]];
	[view addItem:[self item:@"Fit Window to Image" action:@selector(fitWindow:) key:@"0"]];
	[view addItem:[self item:@"Reset Camera" action:@selector(resetCamera:) key:@""]];

	NSMenu* help = [self submenu:@"Help" of:bar];
	[help addItem:[self item:@"Mouse & Keyboard Controls" action:@selector(showControls:) key:@"?"]];
	[help addItem:[self item:@"Project Info…" action:@selector(showProjectInfo:) key:@""]];
	NSApp.mainMenu = bar;
	NSApp.helpMenu = help;
}

- (BOOL)validateMenuItem:(NSMenuItem*)item
{
	if (item.action == @selector(toggleHUD:))
		item.state = _hud.hidden ? NSControlStateValueOff : NSControlStateValueOn;
	else if (item.action == @selector(toggleControlsHUD:))
		item.state = _controlsHUD.hidden ? NSControlStateValueOff : NSControlStateValueOn;
	else if (item.action == @selector(toggleSelectionMode:))
		item.state = _canvas.selectionMode ? NSControlStateValueOn : NSControlStateValueOff;
	else if (item.action == @selector(clearObjectSelection:))
		return _canvas.selectedObjectName != nil;
	else if (item.action == @selector(togglePaused:))
		item.title = _canvas.renderError ? @"Retry" : _canvas.isRenderPaused ? @"Resume" : @"Pause";
	else if (item.action == @selector(toggleExploring:))
	{
		item.title = _canvas.isExploring ? @"Return to Render" : @"Explore Scene";
		return _canvas.canExplore;
	}
	else if (item.action == @selector(chooseDepth:))
		item.state = _config.max_light_depth == item.tag ? NSControlStateValueOn : NSControlStateValueOff;
	else if (item.action == @selector(chooseSize:))
	{
		NSSize size = kImageSizes[item.tag];
		item.state = _config.width == size.width && _config.height == size.height ? NSControlStateValueOn : NSControlStateValueOff;
	}
	if (item.action == @selector(exportPNG:))
		return [self canExport];
	return YES;
}

- (BOOL)canExport
{
	return !_canvas.isExploring && _canvas.completedSamples > 0 && !_canvas.renderError;
}

- (BOOL)validateToolbarItem:(NSToolbarItem*)item
{
	if (item.action == @selector(toggleExploring:))
		return _canvas.canExplore;
	if (item.action == @selector(exportPNG:))
		return [self canExport];
	return YES;
}

- (NSArray<NSToolbarItemIdentifier>*)toolbarAllowedItemIdentifiers:(NSToolbar*)toolbar
{
	return [self toolbarDefaultItemIdentifiers:toolbar];
}

- (NSArray<NSToolbarItemIdentifier>*)toolbarDefaultItemIdentifiers:(NSToolbar*)toolbar
{
	return @[kOpenItem, NSToolbarFlexibleSpaceItemIdentifier, kExploreItem, kPauseItem, kRestartItem, kDepthItem, kSizeItem, kExportItem];
}

- (NSToolbarItem*)toolbar:(NSToolbar*)toolbar itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
       willBeInsertedIntoToolbar:(BOOL)inserted
{
	NSToolbarItem* item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
	NSString* icon;
	if ([identifier isEqualToString:kOpenItem])
	{
		item.label = @"Open Scene";
		icon = @"folder";
		item.action = @selector(openScene:);
	}
	else if ([identifier isEqualToString:kExploreItem])
	{
		item.label = @"Explore";
		icon = @"viewfinder";
		item.action = @selector(toggleExploring:);
		_exploreButton = item;
	}
	else if ([identifier isEqualToString:kPauseItem])
	{
		item.label = @"Pause";
		icon = @"pause.fill";
		item.action = @selector(togglePaused:);
		_pauseButton = item;
	}
	else if ([identifier isEqualToString:kRestartItem])
	{
		item.label = @"Restart";
		icon = @"arrow.counterclockwise";
		item.action = @selector(restart:);
	}
	else if ([identifier isEqualToString:kDepthItem])
	{
		item.label = @"Light Depth";
		icon = @"slider.horizontal.3";
		item.action = @selector(editDepth:);
	}
	else if ([identifier isEqualToString:kSizeItem])
	{
		item.label = @"Image Size";
		icon = @"aspectratio";
		item.action = @selector(editSize:);
	}
	else if ([identifier isEqualToString:kExportItem])
	{
		item.label = @"Export PNG";
		icon = @"square.and.arrow.up";
		item.action = @selector(exportPNG:);
	}
	else
		return nil;
	item.image = [NSImage imageWithSystemSymbolName:icon accessibilityDescription:item.label];
	item.paletteLabel = item.label;
	item.target = self;
	return item;
}

/* -------------------------------------------------------------- actions */

- (void)loadSceneAtURL:(NSURL*)url title:(NSString*)title
{
	Scene scene = {0};
	char details[256] = "";
	if (scene_loader_load_file(url.fileSystemRepresentation, &scene, details, sizeof(details)) != SCENE_OK)
	{
		ShowAlert(self.window, @"Cannot Open Scene", @(details));
		return;
	}
	NSError* error = nil;
	BOOL loaded = [_canvas replaceScene:&scene error:&error];
	scene_destroy(&scene);
	if (!loaded)
	{
		ShowAlert(self.window, @"Cannot Open Scene", error.localizedDescription);
		return;
	}
	_sceneName = title;
	self.window.title = [NSString stringWithFormat:@"BDPT — %@", _sceneName];
	[self.window makeFirstResponder:_canvas];
	[self refreshHUD];
}

- (void)browseSceneFiles:(id)sender
{
	NSOpenPanel* panel = [NSOpenPanel openPanel];
	UTType* type = [UTType typeWithFilenameExtension:@"scn"];
	if (type)
		panel.allowedContentTypes = @[type];
	panel.prompt = @"Open Scene";
	[panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response) {
		if (response == NSModalResponseOK && panel.URL)
			[self loadSceneAtURL:panel.URL title:panel.URL.URLByDeletingPathExtension.lastPathComponent];
	}];
}

- (void)openScene:(id)sender
{
	RTPresentSceneLibrary(self.window, _sceneName, ^(NSString* filename, NSString* title) {
		NSURL* url = PresetSceneURL(filename);
		if (url)
			[self loadSceneAtURL:url title:title];
		else
			ShowAlert(self.window, @"Example Scene Not Found", filename);
	}, ^{
		[self browseSceneFiles:nil];
	});
}

- (void)showProjectInfo:(id)sender
{
	NSURL* project = [NSURL URLWithString:@"https://github.com/seamoce/gpu-bidirectional-raytracer"];
	NSAlert* info = [NSAlert new];
	info.alertStyle = NSAlertStyleInformational;
	info.messageText = @"About BDPT";
	info.informativeText = @"A bidirectional path tracing experiment based on Simone Celestino’s 2013 master’s thesis.\n\n"
	                       "Open the repository for source code, examples, and build instructions.";
	[info addButtonWithTitle:@"Close"];
	[info addButtonWithTitle:@"Open on GitHub"];
	NSString* address = [project.host stringByAppendingString:project.path];
	NSTextField* link = [NSTextField labelWithString:address];
	link.selectable = YES;
	link.allowsEditingTextAttributes = YES;
	link.attributedStringValue = [[NSAttributedString alloc] initWithString:address attributes:@{
		NSLinkAttributeName: project,
	}];
	[link sizeToFit];
	info.accessoryView = link;
	[info beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response) {
		if (response == NSAlertSecondButtonReturn)
			[NSWorkspace.sharedWorkspace openURL:project];
	}];
}

- (void)exportPNG:(id)sender
{
	NSError* error = nil;
	NSBitmapImageRep* snapshot = [_canvas snapshot:&error];
	if (!snapshot)
	{
		ShowAlert(self.window, @"Cannot Export Image", error.localizedDescription);
		return;
	}
	NSSavePanel* panel = [NSSavePanel savePanel];
	panel.allowedContentTypes = @[UTTypePNG];
	panel.nameFieldStringValue = [_sceneName stringByAppendingPathExtension:@"png"];
	panel.prompt = @"Export PNG";
	[panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response) {
		if (response != NSModalResponseOK)
			return;
		NSData* data = [snapshot representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
		NSError* writeError = nil;
		if (![data writeToURL:panel.URL options:NSDataWritingAtomic error:&writeError])
			ShowAlert(self.window, @"Cannot Export Image", writeError.localizedDescription ?: @"The PNG could not be encoded.");
	}];
}

- (void)toggleExploring:(id)sender
{
	_canvas.exploring = !_canvas.isExploring;
	[self.window makeFirstResponder:_canvas];
	[self refreshHUD];
}

- (void)togglePaused:(id)sender
{
	if (_canvas.isExploring)
		[self toggleExploring:sender];
	else if (_canvas.renderError)
		[_canvas restartRender];
	else
		_canvas.renderPaused = !_canvas.isRenderPaused;
	[self refreshHUD];
}

- (void)restart:(id)sender
{
	[_canvas restartRender];
	[self refreshHUD];
}

- (void)toggleSelectionMode:(id)sender
{
	_canvas.selectionMode = !_canvas.selectionMode;
	[self.window makeFirstResponder:_canvas];
	[self refreshSelectionHUD];
}

- (void)selectNextObject:(id)sender
{
	[_canvas stepSelection:1];
	[self refreshSelectionHUD];
}

- (void)selectPreviousObject:(id)sender
{
	[_canvas stepSelection:-1];
	[self refreshSelectionHUD];
}

- (void)clearObjectSelection:(id)sender
{
	[_canvas clearSelection];
	[self refreshSelectionHUD];
}

- (void)toggleHUD:(id)sender
{
	_hud.hidden = !_hud.hidden;
	[self refreshHUD];
}

- (void)toggleControlsHUD:(id)sender
{
	_controlsHUD.hidden = !_controlsHUD.hidden;
	[NSUserDefaults.standardUserDefaults setBool:_controlsHUD.hidden forKey:@"BDPTControlsHUDHidden"];
}

- (void)resetCamera:(id)sender
{
	[_canvas resetCamera];
	[self refreshHUD];
}

- (void)fitWindow:(id)sender
{
	NSSize screen = (self.window.screen ?: NSScreen.mainScreen).visibleFrame.size;
	CGFloat scale = MIN(1, MIN((screen.width - 50) / _config.width, (screen.height - 120) / _config.height));
	[self.window setContentSize:NSMakeSize(MAX(580, _config.width * scale), MAX(320, _config.height * scale))];
	[self.window center];
}

- (void)showControls:(id)sender
{
	[_canvas showKeyboardShortcuts];
}

- (void)applyDepth:(uint32_t)depth
{
	_config.max_light_depth = depth;
	[_canvas setLightDepth:depth];
	[self refreshHUD];
}

- (void)chooseDepth:(NSMenuItem*)sender
{
	[self applyDepth:(uint32_t)sender.tag];
}

- (void)editDepth:(id)sender
{
	EditNumbers(self.window, @"Light Path Depth", @"Maximum surface hits from a lamp (1–64). Changing it restarts the render.",
	            @[@"Surface hits"], @[@(_config.max_light_depth)], ^(NSArray<NSString*>* values) {
		uint32_t depth;
		if (ParsePositiveNumber(values[0], 64u, &depth))
			[self applyDepth:depth];
		else
			ShowAlert(self.window, @"Invalid Light Depth", @"Enter a whole number from 1 to 64.");
	});
}

- (void)applyWidth:(uint32_t)width height:(uint32_t)height
{
	if (_config.width == width && _config.height == height)
		return;
	RenderConfig next = _config;
	next.width = width;
	next.height = height;
	NSError* error = nil;
	MetalPathTracer* tracer = [[MetalPathTracer alloc] initWithDevice:_canvas.device library:_library
	                                                         config:next error:&error];
	if (!tracer || ![_canvas replaceTracer:tracer error:&error])
	{
		ShowAlert(self.window, @"Cannot Change Image Size", error.localizedDescription);
		return;
	}
	_config = next;
	[self updateAspect];
	[self refreshHUD];
}

- (void)chooseSize:(NSMenuItem*)sender
{
	NSSize size = kImageSizes[sender.tag];
	[self applyWidth:(uint32_t)size.width height:(uint32_t)size.height];
}

- (void)editSize:(id)sender
{
	EditNumbers(self.window, @"Image Size", @"Set the rendered and exported size in pixels. This restarts the render; resizing the window does not.",
	            @[@"Width", @"Height"], @[@(_config.width), @(_config.height)], ^(NSArray<NSString*>* values) {
		uint32_t width, height;
		if (ParsePositiveNumber(values[0], kMaxImageDimension, &width) &&
		    ParsePositiveNumber(values[1], kMaxImageDimension, &height) && width * height <= kMaxImagePixels)
			[self applyWidth:width height:height];
		else
			ShowAlert(self.window, @"Invalid Image Size", @"Enter whole numbers between 1 and 8192, with at most 16,777,216 pixels total.");
	});
}

@end
