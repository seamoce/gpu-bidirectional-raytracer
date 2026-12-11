#import "scene_library.h"

static const struct
{
	const char* filename;
	const char* title;
	const char* summary;
} kScenePresets[] = {
	{"cornell.scn", "Cornell Box", "Colored walls, a mirror sphere, and a glass sphere."},
	{"cornell_quads.scn", "Flat Cornell", "A panel light over two blocks, satin copper, and glass."},
	{"aperture_house.scn", "Aperture House", "A daylit reading room with olive linen, oak slats, and brass."},
	{"porcelain_orbit.scn", "Porcelain Orbit", "Ivory, glass and terracotta under soft studio lighting."},
	{"neon_nocturne.scn", "Neon Nocturne", "A dark sculpture lit by cyan and magenta emitters."},
	{"monolith.scn", "Monolith", "A black 1:4:9 slab under a sun just clearing a planet."},
	{"pantheon.scn", "Pantheon", "A coffered rotunda lit only by sunlight through its oculus."},
	{"neon_alley.scn", "Neon Alley", "A wet side street under pink, cyan and amber signs."},
	{"louvre_pyramid.scn", "Louvre Pyramid", "A glass pyramid glowing at dusk in its palace court."},
	{"stonehenge.scn", "Stonehenge", "Sarsens and trilithons against a solstice sunrise."},
	{"matrix_construct.scn", "The Construct", "A white void, two armchairs, and coloured glass caustics."},
	{"cornell_2luci.scn", "Two-Light Cornell", "Two emitters inside a Cornell-style room."},
	{"caustic.scn", "Glass Caustic", "An isolated glass sphere and a spherical light."},
	{"hall_of_mirrors.scn", "Hall of Mirrors", "Repeated reflections between mirrored surfaces."},
	{"complex.scn", "Sierpiński Triangle", "A more demanding scene made of 783 spheres."},
};
static const NSInteger kPresetCount = sizeof(kScenePresets) / sizeof(kScenePresets[0]);

@interface SceneLibraryRows : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(nonatomic, weak) NSButton* openButton;
@end

@implementation SceneLibraryRows
- (NSInteger)numberOfRowsInTableView:(NSTableView*)tableView
{
	return kPresetCount;
}

- (NSView*)tableView:(NSTableView*)tableView viewForTableColumn:(NSTableColumn*)column row:(NSInteger)row
{
	NSTableCellView* cell = [NSTableCellView new];
	NSTextField* title = [NSTextField labelWithString:@(kScenePresets[row].title)];
	title.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
	cell.textField = title;
	NSTextField* summary = [NSTextField labelWithString:@(kScenePresets[row].summary)];
	summary.font = [NSFont systemFontOfSize:11];
	summary.textColor = NSColor.secondaryLabelColor;
	NSStackView* labels = [NSStackView stackViewWithViews:@[title, summary]];
	labels.orientation = NSUserInterfaceLayoutOrientationVertical;
	labels.alignment = NSLayoutAttributeLeading;
	labels.spacing = 2;
	labels.translatesAutoresizingMaskIntoConstraints = NO;
	[cell addSubview:labels];
	[NSLayoutConstraint activateConstraints:@[
		[labels.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:8],
		[labels.trailingAnchor constraintLessThanOrEqualToAnchor:cell.trailingAnchor constant:-8],
		[labels.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
	]];
	return cell;
}

- (void)openSelectedRow:(NSTableView*)tableView
{
	if (tableView.clickedRow >= 0)
		[self.openButton performClick:tableView];
}
@end

void RTPresentSceneLibrary(NSWindow* window, NSString* currentScene,
                           void (^openPreset)(NSString* filename, NSString* title),
                           void (^browseFiles)(void))
{
	NSAlert* alert = [NSAlert new];
	alert.alertStyle = NSAlertStyleInformational;
	alert.messageText = @"Scene Library";
	alert.informativeText = @"Choose a ready-made scene, or browse for a .scn file.";
	NSButton* open = [alert addButtonWithTitle:@"Open Scene"];
	[alert addButtonWithTitle:@"Cancel"];
	[alert addButtonWithTitle:@"Browse Files…"];

	const CGFloat width = 365;
	const CGFloat rowHeight = 42;
	NSScrollView* list = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, width, kPresetCount * rowHeight + 4)];
	list.borderType = NSBezelBorder;
	list.hasVerticalScroller = YES;
	list.autohidesScrollers = YES;
	NSTableView* table = [[NSTableView alloc] initWithFrame:list.contentView.bounds];
	NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:@"scene"];
	column.width = NSWidth(list.contentView.bounds);
	column.resizingMask = NSTableColumnAutoresizingMask;
	[table addTableColumn:column];
	table.columnAutoresizingStyle = NSTableViewLastColumnOnlyAutoresizingStyle;
	table.headerView = nil;
	table.rowHeight = rowHeight;
	table.intercellSpacing = NSZeroSize;
	table.allowsEmptySelection = NO;
	table.usesAlternatingRowBackgroundColors = YES;
	[table setAccessibilityLabel:@"Example Scenes"];

	SceneLibraryRows* rows = [SceneLibraryRows new];
	rows.openButton = open;
	table.dataSource = rows;
	table.delegate = rows;
	table.target = rows;
	table.doubleAction = @selector(openSelectedRow:);
	list.documentView = table;
	alert.accessoryView = list;
	alert.window.initialFirstResponder = table;

	NSInteger selected = 0;
	for (NSInteger i = 0; i < kPresetCount; ++i)
		if ([currentScene isEqualToString:@(kScenePresets[i].title)] ||
		    [currentScene isEqualToString:[@(kScenePresets[i].filename) stringByDeletingPathExtension]])
			selected = i;
	[table reloadData];
	[table selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)selected] byExtendingSelection:NO];
	[table scrollRowToVisible:selected];

	[alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse response) {
		/* NSTableView does not own its delegate; keep it alive through the sheet. */
		(void)rows;
		if (response == NSAlertThirdButtonReturn)
			browseFiles();
		else if (response == NSAlertFirstButtonReturn && table.selectedRow >= 0)
		{
			NSInteger row = table.selectedRow;
			openPreset(@(kScenePresets[row].filename), @(kScenePresets[row].title));
		}
	}];
}
