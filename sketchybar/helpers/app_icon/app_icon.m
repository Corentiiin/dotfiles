// app_icon: tells sketchybar where to find the icon of a running app.
//
//   app_icon <pid> <image dir>
//
// Prints the app's bundle id when macOS can find the app from it (sketchybar
// then loads "app.<bundle id>" itself), or else the path of a PNG of its icon
// written to <image dir>: apps without a bundle id (command line tools opening
// a window, Java, games…) or not registered with LaunchServices. Asks AppKit
// rather than parsing lsappinfo, whose output changed in macOS 27.

#import <AppKit/AppKit.h>
#include <libproc.h>

#define ICON_PX 32 // shown at image.scale 0.5: 16 pt on a retina display

// The innermost .app around an executable, or the executable itself
static NSString *app_path(NSString *executable) {
  for (NSString *path = executable; path.length > 1; path = path.stringByDeletingLastPathComponent)
    if ([path.pathExtension isEqualToString:@"app"]) return path;
  return executable;
}

static bool write_png(NSImage *icon, NSString *path) {
  NSBitmapImageRep *bitmap = [[NSBitmapImageRep alloc]
      initWithBitmapDataPlanes:NULL pixelsWide:ICON_PX pixelsHigh:ICON_PX bitsPerSample:8 samplesPerPixel:4
                      hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap];
  NSGraphicsContext.currentContext.imageInterpolation = NSImageInterpolationHigh;
  [icon drawInRect:NSMakeRect(0, 0, ICON_PX, ICON_PX)];
  [NSGraphicsContext.currentContext flushGraphics];
  NSData *png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
  return [png writeToFile:path atomically:YES];
}

int main(int argc, char **argv) {
  @autoreleasepool {
    pid_t pid = argc == 3 ? atoi(argv[1]) : 0;
    if (pid <= 0) {
      fprintf(stderr, "usage: %s <pid> <image dir>\n", argv[0]);
      return 1;
    }

    NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
    NSString *path = app.bundleURL.path;
    if (!path) {
      char executable[PROC_PIDPATHINFO_MAXSIZE];
      if (proc_pidpath(pid, executable, sizeof(executable)) > 0) path = app_path(@(executable));
    }

    NSString *bundle = app.bundleIdentifier;
    if (!bundle && path) bundle = [NSBundle bundleWithPath:path].bundleIdentifier;
    if (bundle && [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:bundle]) {
      printf("%s\n", bundle.UTF8String);
      return 0;
    }

    NSImage *icon = app.icon;
    if (!icon && path) icon = [NSWorkspace.sharedWorkspace iconForFile:path];
    if (!icon) return 1; // the process is gone

    NSString *dir = @(argv[2]);
    [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *image = [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%d.png", pid]];
    if (!write_png(icon, image)) return 1;
    printf("%s\n", image.UTF8String);
  }
  return 0;
}
