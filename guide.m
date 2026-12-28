// Panel que acompaña a Ajustes del Sistema: el icono de la app se arrastra a la lista de permisos.
// Blood no sabe arrastrar archivos fuera de su ventana; todo lo demás de la app está en Blood.
// Solo desde el hilo principal.
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

enum { HIDDEN = 0, SHOWN = 1, DROPPED = 2, CLOSED = 3 };
static const CGFloat W = 400, H = 148;

@interface AkanameTile : NSView <NSDraggingSource>
@property BOOL dragging;
@end

@interface AkanameGuide : NSObject
@property NSPanel *panel;
@property AkanameTile *tile;
@property NSTimer *timer;
@property NSRect settings;
@property BOOL seen;
@property int state;
@property int ticks;
@property NSTextField *title, *why;
@property NSImageView *arrow, *ghost, *hand;
@property CAGradientLayer *led;
@end

static AkanameGuide *guide;

static NSString *appName(void) { return [NSFileManager.defaultManager displayNameAtPath:NSBundle.mainBundle.bundlePath].stringByDeletingPathExtension; }

@interface AkanameGuide (Steps)
- (void)dropped;
- (void)live;
@end

static BOOL still(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

/// Bucle suave que no estorba: `values` a lo largo de `seconds`.
static CAKeyframeAnimation *loop(NSString *key, NSArray *values, NSArray *times, CFTimeInterval seconds) {
    CAKeyframeAnimation *a = [CAKeyframeAnimation animationWithKeyPath:key];
    a.values = values;
    a.keyTimes = times;
    a.duration = seconds;
    a.repeatCount = HUGE_VALF;
    a.calculationMode = kCAAnimationCubic;
    return a;
}

@implementation AkanameTile
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)resetCursorRects { [self addCursorRect:self.bounds cursor:NSCursor.openHandCursor]; }
- (void)mouseDown:(NSEvent *)event {}
- (void)mouseDragged:(NSEvent *)event {
    if (self.dragging) return;
    self.dragging = YES;
    NSDraggingItem *item = [[NSDraggingItem alloc] initWithPasteboardWriter:NSBundle.mainBundle.bundleURL];
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    [item setDraggingFrame:NSMakeRect(p.x - 32, p.y - 32, 64, 64) contents:[NSWorkspace.sharedWorkspace iconForFile:NSBundle.mainBundle.bundlePath]];
    [self beginDraggingSessionWithItems:@[item] event:event source:self].animatesToStartingPositionsOnCancelOrFail = YES;
    self.alphaValue = 0.4;
    guide.ghost.hidden = YES;
}
// Nunca «mover»: soltarla en el Finder no debe sacar la app de su carpeta.
- (NSDragOperation)draggingSession:(NSDraggingSession *)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    return NSDragOperationCopy | NSDragOperationLink | NSDragOperationGeneric;
}
- (BOOL)ignoreModifierKeysForDraggingSession:(NSDraggingSession *)session { return YES; }
- (void)draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)point operation:(NSDragOperation)operation {
    self.dragging = NO;
    self.alphaValue = 1;
    guide.ghost.hidden = guide.state == DROPPED;
    // Solo cuenta si cayó dentro de Ajustes.
    if (operation != NSDragOperationNone && NSPointInRect(point, guide.settings)) [guide dropped];
}
- (BOOL)isAccessibilityElement { return YES; }
- (NSAccessibilityRole)accessibilityRole { return NSAccessibilityImageRole; }
- (NSString *)accessibilityLabel { return [NSString stringWithFormat:@"%@, arrástralo a la lista de Ajustes o usa el botón de añadir", appName()]; }
@end

/// La ventana principal de Ajustes en coordenadas de AppKit; vacía si no se ve. No necesita permisos.
static NSRect settingsFrame(void) {
    NSRunningApplication *app = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.systempreferences"].firstObject;
    if (!app || app.hidden) return NSZeroRect;
    NSArray *all = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    for (NSDictionary *w in all) {
        if ([w[(id)kCGWindowOwnerPID] intValue] != app.processIdentifier || [w[(id)kCGWindowLayer] intValue] != 0) continue;
        CGRect r;
        if (!CGRectMakeWithDictionaryRepresentation((CFDictionaryRef)w[(id)kCGWindowBounds], &r) || r.size.width < 500 || r.size.height < 300) continue;
        r.origin.y = NSScreen.screens.firstObject.frame.size.height - CGRectGetMaxY(r);
        return r;
    }
    return NSZeroRect;
}

static NSTextField *label(NSString *text, CGFloat size, NSFontWeight weight, NSColor *color, NSRect at) {
    NSTextField *l = [NSTextField labelWithString:text];
    l.font = [NSFont systemFontOfSize:size weight:weight];
    l.textColor = color;
    l.frame = at;
    l.lineBreakMode = NSLineBreakByTruncatingTail;
    return l;
}

@implementation AkanameGuide
- (void)build {
    NSPanel *p = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, W, H) styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    p.releasedWhenClosed = NO;
    p.level = NSFloatingWindowLevel;
    p.hidesOnDeactivate = NO;
    p.opaque = NO;
    p.backgroundColor = NSColor.clearColor;
    p.hasShadow = YES;
    p.movableByWindowBackground = YES;
    p.collectionBehavior = NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorFullScreenAuxiliary;
    p.title = [NSString stringWithFormat:@"Dar permiso a %@", appName()];
    // Siempre oscuro, como el personaje.
    p.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];

    NSView *back = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
    back.wantsLayer = YES;
    back.layer.backgroundColor = [NSColor colorWithSRGBRed:0.055 green:0.055 blue:0.06 alpha:1].CGColor;
    back.layer.cornerRadius = 16;
    back.layer.cornerCurve = kCACornerCurveContinuous;
    back.layer.borderWidth = 1;
    back.layer.borderColor = [NSColor colorWithWhite:1 alpha:0.14].CGColor;
    back.layer.masksToBounds = YES;
    p.contentView = back;

    NSImageView *arrow = [NSImageView imageViewWithImage:[[NSImage imageWithSystemSymbolName:@"arrow.up" accessibilityDescription:nil] imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:15 weight:NSFontWeightSemibold]]];
    arrow.contentTintColor = NSColor.whiteColor;
    arrow.frame = NSMakeRect(18, H - 43, 20, 20);
    arrow.wantsLayer = YES;
    self.arrow = arrow;
    [back addSubview:arrow];
    self.title = label(@"", 14, NSFontWeightSemibold, NSColor.whiteColor, NSMakeRect(46, H - 34, W - 90, 19));
    self.why = label(@"", 11.5, NSFontWeightRegular, [NSColor colorWithWhite:1 alpha:0.62], NSMakeRect(46, H - 52, W - 62, 16));
    [back addSubview:self.title];
    [back addSubview:self.why];

    NSButton *close = [NSButton buttonWithImage:[NSImage imageWithSystemSymbolName:@"xmark" accessibilityDescription:@"Cerrar"] target:self action:@selector(dismiss)];
    close.bordered = NO;
    close.contentTintColor = [NSColor colorWithWhite:1 alpha:0.6];
    close.frame = NSMakeRect(W - 38, H - 38, 28, 28);
    [back addSubview:close];

    AkanameTile *t = [[AkanameTile alloc] initWithFrame:NSMakeRect(16, 18, W - 32, 60)];
    t.wantsLayer = YES;
    t.layer.backgroundColor = [NSColor colorWithWhite:1 alpha:0.07].CGColor;
    t.layer.cornerRadius = 10;
    t.layer.borderWidth = 1;
    t.layer.borderColor = [NSColor colorWithWhite:1 alpha:0.1].CGColor;
    NSImageView *icon = [NSImageView imageViewWithImage:[NSWorkspace.sharedWorkspace iconForFile:NSBundle.mainBundle.bundlePath]];
    icon.frame = NSMakeRect(10, 8, 44, 44);
    [icon unregisterDraggedTypes];
    [t addSubview:icon];
    [t addSubview:label(appName(), 14, NSFontWeightMedium, NSColor.whiteColor, NSMakeRect(64, 21, 200, 19))];
    NSImageView *hand = [NSImageView imageViewWithImage:[[NSImage imageWithSystemSymbolName:@"hand.draw" accessibilityDescription:nil] imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:17 weight:NSFontWeightRegular]]];
    hand.contentTintColor = [NSColor colorWithWhite:1 alpha:0.6];
    hand.frame = NSMakeRect(W - 32 - 42, 17, 26, 26);
    self.hand = hand;
    [t addSubview:hand];
    [back addSubview:t];
    // Copia del icono que sube hacia la lista: enseña el gesto sin explicarlo.
    NSImageView *ghost = [NSImageView imageViewWithImage:icon.image];
    ghost.frame = NSMakeRect(26, 26, 44, 44);
    ghost.wantsLayer = YES;
    ghost.layer.opacity = 0;
    ghost.accessibilityElement = NO;
    [ghost unregisterDraggedTypes];
    self.ghost = ghost;

    // La misma tira RGB de la barra de análisis.
    CAGradientLayer *led = [CAGradientLayer layer];
    led.frame = CGRectMake(0, 0, W, 3);
    led.startPoint = CGPointMake(0, 0.5);
    led.endPoint = CGPointMake(1, 0.5);
    NSMutableArray *colors = [NSMutableArray array];
    for (NSNumber *n in @[@0xff4d6d, @0xffa531, @0x3ddc84, @0x22c8e6, @0x4d7dff, @0xb45cff]) {
        int c = n.intValue;
        [colors addObject:(id)[NSColor colorWithSRGBRed:(c >> 16) / 255.0 green:(c >> 8 & 255) / 255.0 blue:(c & 255) / 255.0 alpha:1].CGColor];
    }
    led.colors = colors;
    [back.layer addSublayer:led];
    self.led = led;
    [back addSubview:ghost positioned:NSWindowBelow relativeTo:t];
    self.panel = p;
    self.tile = t;
}

/// Paso 1: arrastrar.
- (void)ask {
    self.title.stringValue = [NSString stringWithFormat:@"Arrastra %@ a la lista", appName()];
    self.why.stringValue = @"Suéltalo sobre las otras apps.";
    self.arrow.image = [[NSImage imageWithSystemSymbolName:@"arrow.up" accessibilityDescription:nil] imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:15 weight:NSFontWeightSemibold]];
    self.arrow.contentTintColor = NSColor.whiteColor;
    self.ghost.hidden = NO;
    self.hand.hidden = NO;
}

/// Paso 2: activar el interruptor. macOS suele pedir la huella y ofrecer reabrir la app.
- (void)dropped {
    self.state = DROPPED;
    self.title.stringValue = @"Ahora activa su interruptor";
    self.why.stringValue = @"Si macOS te lo pide, elige «Salir y volver a abrir».";
    self.arrow.image = [[NSImage imageWithSystemSymbolName:@"checkmark.circle.fill" accessibilityDescription:nil] imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:16 weight:NSFontWeightSemibold]];
    self.arrow.contentTintColor = [NSColor colorWithSRGBRed:0.24 green:0.86 blue:0.52 alpha:1];
    [self.arrow.layer removeAllAnimations];
    self.ghost.hidden = YES;
    self.hand.hidden = YES;
    NSAccessibilityPostNotificationWithUserInfo(self.panel, NSAccessibilityAnnouncementRequestedNotification, @{ NSAccessibilityAnnouncementKey: self.title.stringValue });
    if (still()) return;
    CASpringAnimation *pop = [[CASpringAnimation alloc] initWithPerceptualDuration:0.45 bounce:0.3];
    pop.keyPath = @"transform.translation.y";
    pop.fromValue = @(-10);
    pop.toValue = @0;
    pop.duration = pop.settlingDuration;
    [self.arrow.layer addAnimation:pop forKey:@"llega"];
}

/// El panel entra subiendo, y mientras espera la flecha empuja, el icono enseña el camino y la tira corre.
- (void)live {
    self.panel.alphaValue = 1;
    if (still()) return;
    CALayer *root = self.panel.contentView.layer;
    CASpringAnimation *rise = [[CASpringAnimation alloc] initWithPerceptualDuration:0.5 bounce:0.18];
    rise.keyPath = @"transform.translation.y";
    rise.fromValue = @(-H * 0.5);
    rise.toValue = @0;
    rise.duration = rise.settlingDuration;
    [root addAnimation:rise forKey:@"sube"];
    CABasicAnimation *fade = [CABasicAnimation animationWithKeyPath:@"opacity"];
    fade.fromValue = @0;
    fade.toValue = @1;
    fade.duration = 0.2;
    [root addAnimation:fade forKey:@"aparece"];

    // El degradado se repite y corre medio ciclo por segundo.
    NSArray *colors = self.led.colors;
    NSMutableArray *turns = [NSMutableArray array], *times = [NSMutableArray array];
    NSUInteger n = colors.count;
    for (NSUInteger k = 0; k <= n; k++) {
        NSMutableArray *turn = [NSMutableArray array];
        for (NSUInteger i = 0; i < n; i++) [turn addObject:colors[(i + n - k % n) % n]];
        [turns addObject:turn];
        [times addObject:@((double)k / n)];
    }
    CAKeyframeAnimation *run = loop(@"colors", turns, times, 4);
    run.calculationMode = kCAAnimationLinear;
    [self.led addAnimation:run forKey:@"corre"];
    if (self.state == DROPPED) return;
    [self.arrow.layer addAnimation:loop(@"transform.translation.y", @[@0, @4, @0, @0], @[@0, @0.25, @0.5, @1], 1.4) forKey:@"empuja"];
    [self.ghost.layer addAnimation:loop(@"transform.translation.y", @[@0, @0, @78, @78], @[@0, @0.15, @0.6, @1], 2.4) forKey:@"viaja"];
    [self.ghost.layer addAnimation:loop(@"opacity", @[@0, @0.0, @0.55, @0, @0], @[@0, @0.15, @0.35, @0.6, @1], 2.4) forKey:@"asoma"];
}

- (void)dismiss { self.state = CLOSED; [self stop]; }

- (void)stop {
    [self.timer invalidate];
    self.timer = nil;
    [self.panel orderOut:nil];
}

- (void)follow {
    if (self.tile.dragging) return;
    NSRect now = settingsFrame();
    if (NSIsEmptyRect(now)) {
        [self.panel orderOut:nil];
        // Ajustes tarda en abrir; pero si ya se vio y se cerró, el panel sobra.
        BOOL running = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.systempreferences"].count > 0;
        if ((self.seen && !running) || (!self.seen && ++self.ticks > 100)) [self dismiss];
        return;
    }
    // Con otra app delante no estorba.
    NSString *front = NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier;
    if (![front isEqual:@"com.apple.systempreferences"] && !NSApp.active) { [self.panel orderOut:nil]; return; }
    if (!NSEqualRects(now, self.settings)) {
        self.settings = now;
        NSScreen *screen = NSScreen.mainScreen;
        for (NSScreen *s in NSScreen.screens) if (NSPointInRect(NSMakePoint(NSMidX(now), NSMidY(now)), s.frame)) screen = s;
        NSRect area = screen.visibleFrame;
        // Bajo la lista, que ocupa la parte derecha de Ajustes. Si debajo no cabe, dentro y pegado al borde.
        CGFloat side = 230, y = NSMinY(now) - H - 12;
        if (y < NSMinY(area)) y = MAX(NSMinY(now) + 20, NSMinY(area) + 12);
        CGFloat x = NSMinX(now) + side + (now.size.width - side - W) / 2;
        x = MIN(MAX(x, NSMinX(area) + 8), NSMaxX(area) - W - 8);
        [self.panel setFrameOrigin:NSMakePoint(round(x), round(y))];
    }
    self.seen = YES;
    if (!self.panel.visible) { [self.panel orderFrontRegardless]; [self live]; }
}
@end

void akaname_guide_show(void) {
    if (!guide) { guide = [AkanameGuide new]; [guide build]; }
    [guide stop];
    [guide ask];
    guide.state = SHOWN;
    guide.seen = NO;
    guide.ticks = 0;
    guide.settings = NSZeroRect;
    guide.timer = [NSTimer timerWithTimeInterval:0.15 target:guide selector:@selector(follow) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:guide.timer forMode:NSRunLoopCommonModes];
}

void akaname_guide_hide(void) { [guide stop]; guide.state = HIDDEN; }

int akaname_guide_state(void) { return guide ? guide.state : HIDDEN; }
