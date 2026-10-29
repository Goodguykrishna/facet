// --quiet on macOS: the automated checks must never get in the person's way. The app stays out of the menu bar and
// the Dock ("accessory"), and every test window is fully transparent, lets every click through and sits behind all
// other windows, so a video or another app in front keeps working as if nothing ran.
#import <AppKit/AppKit.h>

void quietMacBackground() { [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory]; }

void quietMacWindow(void* nsView) {
  NSWindow* w = [(__bridge NSView*)nsView window];
  if (!w) return;
  [w setAlphaValue:0.0];
  [w setIgnoresMouseEvents:YES];
  [w setLevel:kCGDesktopWindowLevel];
  [w setCollectionBehavior:NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary | NSWindowCollectionBehaviorIgnoresCycle];
  [w setHasShadow:NO];
}
