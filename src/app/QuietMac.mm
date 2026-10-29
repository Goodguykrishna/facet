// --quiet on macOS: the test run never takes the menu bar or the Dock (an "accessory" app), so the person's
// own windows stay in front and nothing that looks like a broken Facet appears.
#import <AppKit/AppKit.h>

void quietMacBackground() { [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory]; }
