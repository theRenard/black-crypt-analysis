#import <AppKit/AppKit.h>

int show_intro_window(const char *path) {
    @autoreleasepool {
        NSData *buffer = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:path]];
        const NSUInteger headerSize = sizeof("P6\n320 200\n255\n") - 1;
        if (buffer.length != headerSize + 320 * 200 * 3)
            return 1;

        NSBitmapImageRep *bitmap = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL pixelsWide:320 pixelsHigh:200
            bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO
            colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:960 bitsPerPixel:24];
        if (!bitmap.bitmapData)
            return 1;
        memcpy(bitmap.bitmapData, (const uint8_t *)buffer.bytes + headerSize, 320 * 200 * 3);
        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(320, 200)];
        [image addRepresentation:bitmap];

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        NSRect bounds = NSMakeRect(0, 0, 640, 480);
        NSWindow *window = [[NSWindow alloc] initWithContentRect:bounds
            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
            backing:NSBackingStoreBuffered defer:NO];
        window.title = @"Black Crypt";
        window.releasedWhenClosed = NO;
        NSImageView *view = [[NSImageView alloc] initWithFrame:bounds];
        view.image = image;
        view.imageScaling = NSImageScaleAxesIndependently;
        window.contentView = view;

        id closeObserver = [NSNotificationCenter.defaultCenter
            addObserverForName:NSWindowWillCloseNotification object:window queue:nil
            usingBlock:^(__unused NSNotification *note) { [app terminate:nil]; }];
        [window center];
        [window makeKeyAndOrderFront:nil];
        [app activate];
        [app run];
        [NSNotificationCenter.defaultCenter removeObserver:closeObserver];
        return 0;
    }
}
