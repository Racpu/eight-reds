// Desenha o icone do launcher: um cubo.  uso: icone PASTA.iconset
#import <Cocoa/Cocoa.h>

static void face(CGFloat s, const CGFloat p[4][2], NSColor *color) {
    NSBezierPath *b = [NSBezierPath bezierPath];
    for (int i = 0; i < 4; i++) {
        NSPoint q = NSMakePoint(p[i][0] * s, p[i][1] * s);
        if (i == 0) [b moveToPoint:q];
        else [b lineToPoint:q];
    }
    [b closePath];
    b.lineJoinStyle = NSLineJoinStyleRound;
    b.lineWidth = 0.02 * s;
    [color set];
    [b fill];
    [b stroke];
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 2) return 1;
        [NSFileManager.defaultManager createDirectoryAtPath:@(argv[1]) withIntermediateDirectories:YES attributes:nil error:nil];
        for (int points = 16; points <= 512; points *= 2) {
            for (int scale = 1; scale <= 2; scale++) {
                int s = points * scale;
                NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:s pixelsHigh:s bitsPerSample:8 samplesPerPixel:4
                                                                                hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
                NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:r];
                NSBezierPath *back = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(0.1 * s, 0.1 * s, 0.8 * s, 0.8 * s) xRadius:0.18 * s yRadius:0.18 * s];
                [[[NSGradient alloc] initWithStartingColor:[NSColor colorWithSRGBRed:0.10 green:0.16 blue:0.30 alpha:1]
                                               endingColor:[NSColor colorWithSRGBRed:0.24 green:0.38 blue:0.62 alpha:1]] drawInBezierPath:back angle:90];
                face(s, (CGFloat[4][2]) { { .5, .74 }, { .7, .625 }, { .5, .51 }, { .3, .625 } }, [NSColor colorWithSRGBRed:0.98 green:0.86 blue:0.52 alpha:1]);
                face(s, (CGFloat[4][2]) { { .3, .60 }, { .485, .49 }, { .485, .265 }, { .3, .375 } }, [NSColor colorWithSRGBRed:0.92 green:0.66 blue:0.28 alpha:1]);
                face(s, (CGFloat[4][2]) { { .7, .60 }, { .515, .49 }, { .515, .265 }, { .7, .375 } }, [NSColor colorWithSRGBRed:0.74 green:0.44 blue:0.18 alpha:1]);
                [NSGraphicsContext.currentContext flushGraphics];
                NSString *name = [NSString stringWithFormat:@"icon_%dx%d%@.png", points, points, scale == 2 ? @"@2x" : @""];
                [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[@(argv[1]) stringByAppendingPathComponent:name] atomically:YES];
            }
        }
    }
    return 0;
}
