// battery_icon: draws the macOS 26 menu bar battery with the percentage
// inside, as a PNG for sketchybar (icon.background.image).
//
//   battery_icon <percent> <fill ARGB> <track ARGB> <power 0|1|2> <out.png>
//
// power: 0 on battery, 1 on the adapter and not yet charged (bolt, also
// while charging is paused), 2 on the adapter and charged (plug).
//
// The body is the track colour and the charged part the fill colour. The
// digits (plus the bolt or plug) are cut out of both, like macOS: they
// show the wallpaper through the battery. Proportions measured on the macOS
// 26 menu bar, then enlarged by ZOOM to match the bar. Drawn at 2x for retina
// displays; sketchybar shows it at image.scale 0.5.

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Points before ZOOM; the PNG is SCALE times larger
#define ZOOM      1.12  // 28 pt wide: ICON_W in items/widgets/battery.lua
#define SCALE     (2.0 * ZOOM)
#define BODY_W    22.5
#define BODY_H    12.0
#define BODY_R    3.75
#define NUB_GAP   1.25
#define NUB_W     1.25
#define NUB_H     3.5
#define CANVAS_W  (BODY_W + NUB_GAP + NUB_W)
#define CANVAS_H  BODY_H
#define TEXT_MAX  (BODY_W - 3.0)  // room left for the digits and the bolt
#define BOLT_W    5.0
#define BOLT_H    8.0
#define BOLT_GAP  0.75
#define PLUG_W    5.0
#define PLUG_H    8.0

static void set_argb(CGContextRef ctx, unsigned long argb)
{
    CGContextSetRGBFillColor(ctx,
                             ((argb >> 16) & 0xff) / 255.0,
                             ((argb >>  8) & 0xff) / 255.0,
                             ( argb        & 0xff) / 255.0,
                             ((argb >> 24) & 0xff) / 255.0);
}

static CTFontRef digits_font(CGFloat size)
{
    CTFontRef base = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL);
    CGFloat weight = 0.4; // bold, like the system battery
    CFNumberRef weight_ref = CFNumberCreate(NULL, kCFNumberCGFloatType, &weight);
    const void *trait_keys[] = { kCTFontWeightTrait };
    const void *trait_values[] = { weight_ref };
    CFDictionaryRef traits = CFDictionaryCreate(NULL, trait_keys, trait_values, 1,
                                                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const void *keys[] = { kCTFontTraitsAttribute };
    const void *values[] = { traits };
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 1,
                                                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef descriptor = CTFontDescriptorCreateWithAttributes(attributes);
    CTFontRef font = CTFontCreateCopyWithAttributes(base, size, NULL, descriptor);
    CFRelease(descriptor);
    CFRelease(attributes);
    CFRelease(traits);
    CFRelease(weight_ref);
    CFRelease(base);
    return font;
}

static CTLineRef digits_line(const char *text, CGFloat size)
{
    CTFontRef font = digits_font(size);
    CFStringRef string = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    const void *keys[] = { kCTFontAttributeName, kCTForegroundColorFromContextAttributeName };
    const void *values[] = { font, kCFBooleanTrue };
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2,
                                                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attributed = CFAttributedStringCreate(NULL, string, attributes);
    CTLineRef line = CTLineCreateWithAttributedString(attributed);
    CFRelease(attributed);
    CFRelease(attributes);
    CFRelease(string);
    CFRelease(font);
    return line;
}

static void bolt_path(CGContextRef ctx, CGFloat x, CGFloat y)
{
    // bolt.fill, in a BOLT_W x BOLT_H box with its origin at the bottom left
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx,    x + 0.62 * BOLT_W, y + 1.00 * BOLT_H);
    CGContextAddLineToPoint(ctx, x + 0.00 * BOLT_W, y + 0.42 * BOLT_H);
    CGContextAddLineToPoint(ctx, x + 0.46 * BOLT_W, y + 0.42 * BOLT_H);
    CGContextAddLineToPoint(ctx, x + 0.38 * BOLT_W, y + 0.00 * BOLT_H);
    CGContextAddLineToPoint(ctx, x + 1.00 * BOLT_W, y + 0.58 * BOLT_H);
    CGContextAddLineToPoint(ctx, x + 0.54 * BOLT_W, y + 0.58 * BOLT_H);
    CGContextClosePath(ctx);
}

static void plug_path(CGContextRef ctx)
{
    // powerplug.fill, prongs up, in a PLUG_W x PLUG_H box at the origin
    CGContextBeginPath(ctx);
    CGContextAddRect(ctx, CGRectMake(0.14 * PLUG_W, 0.72 * PLUG_H, 0.22 * PLUG_W, 0.28 * PLUG_H));
    CGContextAddRect(ctx, CGRectMake(0.64 * PLUG_W, 0.72 * PLUG_H, 0.22 * PLUG_W, 0.28 * PLUG_H));
    CGPathRef head = CGPathCreateWithRoundedRect(CGRectMake(0, 0.30 * PLUG_H, PLUG_W, 0.44 * PLUG_H),
                                                 0.9, 0.9, NULL);
    CGContextAddPath(ctx, head);
    CGPathRelease(head);
    CGContextAddRect(ctx, CGRectMake(0.36 * PLUG_W, 0, 0.28 * PLUG_W, 0.34 * PLUG_H));
}

int main(int argc, char **argv)
{
    if (argc != 6) {
        fprintf(stderr, "usage: %s <percent> <fill ARGB> <track ARGB> <power 0|1|2> <out.png>\n", argv[0]);
        return 1;
    }

    int percent = atoi(argv[1]);
    if (percent < 0)   percent = 0;
    if (percent > 100) percent = 100;
    unsigned long fill  = strtoul(argv[2], NULL, 16);
    unsigned long track = strtoul(argv[3], NULL, 16);
    int power = atoi(argv[4]);  // 0 battery, 1 bolt, 2 plug
    CGFloat symbol_w = power == 1 ? BOLT_W : power == 2 ? PLUG_W : 0;
    CGFloat symbol_h = power == 1 ? BOLT_H : PLUG_H;
    const char *out = argv[5];

    size_t width  = (size_t) (CANVAS_W * SCALE + 0.5);
    size_t height = (size_t) (CANVAS_H * SCALE + 0.5);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, 0, space,
                                             kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    CGContextScaleCTM(ctx, SCALE, SCALE);
    CGContextSetShouldSmoothFonts(ctx, false);

    // Body: the track, then the charged part clipped to the rounded body
    CGRect body = CGRectMake(0, 0, BODY_W, BODY_H);
    CGPathRef body_path = CGPathCreateWithRoundedRect(body, BODY_R, BODY_R, NULL);
    set_argb(ctx, track);
    CGContextAddPath(ctx, body_path);
    CGContextFillPath(ctx);

    CGContextSaveGState(ctx);
    CGContextAddPath(ctx, body_path);
    CGContextClip(ctx);
    set_argb(ctx, fill);
    CGContextFillRect(ctx, CGRectMake(0, 0, BODY_W * percent / 100.0, BODY_H));
    CGContextRestoreGState(ctx);

    // Nub: flat against the body, rounded on the outside
    CGFloat nub_x = BODY_W + NUB_GAP, nub_y = (BODY_H - NUB_H) / 2;
    CGMutablePathRef nub_path = CGPathCreateMutable();
    CGPathMoveToPoint(nub_path, NULL, nub_x, nub_y);
    CGPathAddArcToPoint(nub_path, NULL, nub_x + NUB_W, nub_y, nub_x + NUB_W, nub_y + NUB_H / 2, NUB_W);
    CGPathAddArcToPoint(nub_path, NULL, nub_x + NUB_W, nub_y + NUB_H, nub_x, nub_y + NUB_H, NUB_W);
    CGPathAddLineToPoint(nub_path, NULL, nub_x, nub_y + NUB_H);
    CGPathCloseSubpath(nub_path);
    set_argb(ctx, track);
    CGContextAddPath(ctx, nub_path);
    CGContextFillPath(ctx);

    // Digits (and bolt or plug), shrunk until they fit, cut out of the body
    char text[8];
    snprintf(text, sizeof(text), "%d", percent);

    CGFloat size = 10.0;
    CTLineRef line = NULL;
    CGRect ink;
    CGFloat total;
    for (;;) {
        line = digits_line(text, size);
        ink = CTLineGetImageBounds(line, ctx);
        total = ink.size.width + (symbol_w ? BOLT_GAP + symbol_w * size / 10.0 : 0);
        if (total <= TEXT_MAX || size <= 7.0) break;
        CFRelease(line);
        size -= 0.5;
    }

    CGFloat left = (BODY_W - total) / 2;
    CGFloat baseline = (BODY_H - ink.size.height) / 2 - ink.origin.y;

    CGContextSetBlendMode(ctx, kCGBlendModeClear);
    CGContextSetTextPosition(ctx, left - ink.origin.x, baseline);
    CTLineDraw(line, ctx);

    if (symbol_w) {
        CGFloat symbol_scale = size / 10.0;
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, left + ink.size.width + BOLT_GAP, (BODY_H - symbol_h * symbol_scale) / 2);
        CGContextScaleCTM(ctx, symbol_scale, symbol_scale);
        if (power == 1) bolt_path(ctx, 0, 0);
        else            plug_path(ctx);
        CGContextFillPath(ctx);
        CGContextRestoreGState(ctx);
    }

    // Write next to the target, then rename, so sketchybar never reads half a file
    CGImageRef image = CGBitmapContextCreateImage(ctx);
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s.%d.tmp", out, getpid());
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *) tmp, strlen(tmp), false);
    CGImageDestinationRef destination = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL);
    int result = 1;
    if (destination) {
        CGImageDestinationAddImage(destination, image, NULL);
        if (CGImageDestinationFinalize(destination) && rename(tmp, out) == 0) result = 0;
        CFRelease(destination);
    }
    if (result) unlink(tmp);

    CFRelease(url);
    CGImageRelease(image);
    CFRelease(line);
    CGPathRelease(nub_path);
    CGPathRelease(body_path);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return result;
}
