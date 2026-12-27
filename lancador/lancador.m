// Janela do lancador: escolhe a ROM, confirma-a, corre construir.sh e abre o jogo.
// O trabalho esta todo em construir.sh, que diz o que esta a fazer com linhas que comecam por @.
#import <Cocoa/Cocoa.h>
#import <CommonCrypto/CommonDigest.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <signal.h>

#define ROM_SIZE (8 * 1024 * 1024)
static NSString *const ROM_SHA1 = @"9bef1128717f958171a4afac3ed78ee2bb4e86ce";

@interface DropView : NSView
@property(copy) void (^dropped)(NSURL *url);
@end

@implementation DropView
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    return self.dropped != nil ? NSDragOperationCopy : NSDragOperationNone;
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    NSURL *url = [sender.draggingPasteboard readObjectsForClasses:@[ NSURL.class ] options:@{ NSPasteboardURLReadingFileURLsOnlyKey : @YES }].firstObject;
    if (url != nil && self.dropped != nil) self.dropped(url);
    return url != nil;
}
@end

@interface Launcher : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end

@implementation Launcher {
    NSWindow *_window;
    NSTextField *_romLabel, *_status;
    NSButton *_chooseButton, *_textures, *_models, *_cleanUp, *_mainButton, *_playButton, *_logButton;
    NSProgressIndicator *_progress;
    NSData *_rom; // Confirmada e na ordem .z64
    NSTask *_task;
    NSMutableData *_pending;
    NSFileHandle *_log;
    NSString *_error;
    NSString *_romCopy;
    NSTimer *_toolsTimer;
    id<NSObject> _activity;
    BOOL _cancelled, _waitingForTools;
}

static NSString *app_path(void) {
    NSString *apps = NSProcessInfo.processInfo.environment[@"L64_APPS"] ?: [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"];
    return [apps stringByAppendingPathComponent:@"Eight Reds.app"];
}

static NSString *log_path(void) {
    return [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/Eight Reds Launcher.log"];
}

static NSTextField *label(NSString *text, CGFloat size, NSFontWeight weight, NSColor *color) {
    NSTextField *t = [NSTextField wrappingLabelWithString:text];
    t.font = [NSFont systemFontOfSize:size weight:weight];
    t.textColor = color;
    t.selectable = NO;
    return t;
}

- (NSButton *)button:(NSString *)title action:(SEL)action {
    return [NSButton buttonWithTitle:title target:self action:action];
}

- (NSButton *)option:(NSString *)title {
    NSButton *b = [NSButton checkboxWithTitle:title target:nil action:nil];
    b.state = NSControlStateValueOn;
    return b;
}

static NSStackView *row(NSArray<NSView *> *views) {
    NSStackView *s = [NSStackView stackViewWithViews:views];
    s.spacing = 10;
    return s;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    NSMenu *bar = [NSMenu new], *menu = [NSMenu new], *edit = [NSMenu new];
    [bar addItem:[NSMenuItem new]];
    [bar addItem:[NSMenuItem new]];
    [menu addItemWithTitle:@"Créditos e licenças" action:@selector(showCredits:) keyEquivalent:@""].target = self;
    [menu addItem:NSMenuItem.separatorItem];
    [menu addItemWithTitle:@"Sair do Eight Reds Launcher" action:@selector(terminate:) keyEquivalent:@"q"];
    [edit addItemWithTitle:@"Copiar" action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:@"Fechar janela" action:@selector(performClose:) keyEquivalent:@"w"];
    edit.title = @"Edição";
    bar.itemArray[0].submenu = menu;
    bar.itemArray[1].submenu = edit;
    NSApp.mainMenu = bar;

    NSColor *soft = NSColor.secondaryLabelColor;
    _romLabel = label(@"Nenhuma ROM escolhida. Também a podes arrastar para esta janela.", 13, NSFontWeightRegular, soft);
    _chooseButton = [self button:@"Escolher ROM…" action:@selector(chooseRom:)];
    _textures = [self option:@"Texturas realistas (440 MB, Poly Haven e SM64 Reloaded)"];
    _models = [self option:@"Personagens em HD (64 MB, Render96)"];
    _cleanUp = [self option:@"Apagar os ficheiros temporários no fim"];
    _progress = [NSProgressIndicator new];
    _progress.indeterminate = NO;
    _progress.maxValue = 1;
    _status = label(@"", 13, NSFontWeightRegular, NSColor.labelColor);
    _mainButton = [self button:@"Compilar" action:@selector(start:)];
    _playButton = [self button:@"Jogar" action:@selector(play:)];
    _logButton = [self button:@"Ver registo" action:@selector(showLog:)];
    NSButton *credits = [self button:@"Créditos e licenças" action:@selector(showCredits:)];
    NSView *space = [NSView new];
    [space setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSStackView *buttons = row(@[ credits, _logButton, space, _playButton, _mainButton ]);

    NSStackView *all = [NSStackView stackViewWithViews:@[
        label(@"Eight Reds Launcher", 24, NSFontWeightBold, NSColor.labelColor),
        label(@"Compila o jogo neste Mac, a partir da tua cópia. Não traz a ROM nem nada tirado dela.", 13, NSFontWeightRegular, soft),
        label(@"1. A tua ROM", 14, NSFontWeightSemibold, NSColor.labelColor),
        label(@"Versão US, em .z64, .v64 ou .n64. Fica no teu Mac e não é enviada para lado nenhum.", 12, NSFontWeightRegular, soft),
        row(@[ _chooseButton, _romLabel ]),
        label(@"2. O que instalar", 14, NSFontWeightSemibold, NSColor.labelColor),
        _textures, _models, _cleanUp,
        label(@"As texturas e as personagens são descarregadas dos sítios dos autores. As do SM64 Reloaded e do Render96 não têm licença indicada: são só para uso pessoal.", 12, NSFontWeightRegular, soft),
        label(@"3. Compilar", 14, NSFontWeightSemibold, NSColor.labelColor),
        _progress, _status, buttons,
        label(@"Projeto de fãs, gratuito. Não é afiliado, patrocinado nem aprovado pela Nintendo. Precisas de uma cópia legal do jogo original.", 11, NSFontWeightRegular, soft),
    ]];
    all.orientation = NSUserInterfaceLayoutOrientationVertical;
    all.alignment = NSLayoutAttributeLeading;
    all.spacing = 8;
    all.edgeInsets = NSEdgeInsetsMake(22, 26, 20, 26);
    for (NSUInteger i = 1; i < all.views.count; i++) {
        NSView *above = all.views[i - 1], *view = all.views[i];
        if ([view isKindOfClass:NSTextField.class] && ((NSTextField *) view).font.pointSize == 14) [all setCustomSpacing:20 afterView:above];
    }
    [all setCustomSpacing:18 afterView:buttons];

    DropView *content = [DropView new];
    [content registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    __weak Launcher *weakSelf = self;
    content.dropped = ^(NSURL *url) { [weakSelf useRom:url]; };
    [content addSubview:all];
    all.translatesAutoresizingMaskIntoConstraints = NO;
    [NSLayoutConstraint activateConstraints:@[
        [all.topAnchor constraintEqualToAnchor:content.topAnchor], [all.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
        [all.leadingAnchor constraintEqualToAnchor:content.leadingAnchor], [all.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
        [content.widthAnchor constraintEqualToConstant:600],
        [_progress.widthAnchor constraintEqualToConstant:548], [buttons.widthAnchor constraintEqualToConstant:548],
        [_status.heightAnchor constraintGreaterThanOrEqualToConstant:34],
    ]];
    for (NSView *v in all.views) {
        if ([v isKindOfClass:NSTextField.class]) {
            [v.widthAnchor constraintLessThanOrEqualToConstant:548].active = YES;
            ((NSTextField *) v).preferredMaxLayoutWidth = 548;
        }
    }
    _romLabel.preferredMaxLayoutWidth = 400;

    _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 600, 600)
                                          styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
                                            backing:NSBackingStoreBuffered defer:NO];
    _window.title = @"Eight Reds Launcher";
    _window.contentView = content;
    _window.delegate = self;
    _window.releasedWhenClosed = NO;
    [_window setContentSize:content.fittingSize];
    [_window center];
    [_window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self refresh];
    if ([NSFileManager.defaultManager fileExistsAtPath:app_path()]) [self say:@"O jogo já está instalado neste Mac. Podes jogar ou compilar outra vez." bad:NO];
}

- (BOOL)busy {
    return _task != nil || _waitingForTools;
}

- (void)refresh {
    BOOL busy = self.busy, installed = [NSFileManager.defaultManager fileExistsAtPath:app_path()];
    for (NSButton *b in @[ _chooseButton, _textures, _models, _cleanUp ]) b.enabled = !busy;
    _mainButton.title = busy ? @"Cancelar" : installed ? @"Compilar outra vez" : @"Compilar";
    _mainButton.enabled = busy || _rom != nil;
    _mainButton.keyEquivalent = installed || busy ? @"" : @"\r";
    _playButton.hidden = !installed;
    _playButton.enabled = !busy;
    _playButton.keyEquivalent = installed ? @"\r" : @"";
    _logButton.hidden = ![NSFileManager.defaultManager fileExistsAtPath:log_path()];
}

- (void)say:(NSString *)text bad:(BOOL)bad {
    _status.stringValue = text;
    _status.textColor = bad ? NSColor.systemRedColor : NSColor.labelColor;
}

// --- ROM

- (void)chooseRom:(id)sender {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.message = @"Escolhe a tua ROM (versão US)";
    panel.prompt = @"Escolher";
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    for (NSString *e in @[ @"z64", @"v64", @"n64", @"rom", @"bin" ]) {
        UTType *t = [UTType typeWithFilenameExtension:e];
        if (t != nil) [types addObject:t];
    }
    panel.allowedContentTypes = types;
    [panel beginSheetModalForWindow:_window completionHandler:^(NSModalResponse r) {
        if (r == NSModalResponseOK) [self useRom:panel.URL];
    }];
}

// As copias de cartuchos existem em tres ordens de bytes. Passa qualquer uma para a do .z64.
static NSData *in_z64_order(NSData *data) {
    if (data.length != ROM_SIZE) return data;
    NSMutableData *out = [data mutableCopy];
    uint8_t *b = out.mutableBytes;
    int swap = b[0] == 0x37 && b[1] == 0x80 ? 2 : b[0] == 0x40 && b[1] == 0x12 ? 4 : 0;
    for (NSUInteger i = 0; swap != 0 && i < out.length; i += swap) {
        for (int k = 0; k < swap / 2; k++) {
            uint8_t t = b[i + k];
            b[i + k] = b[i + swap - 1 - k];
            b[i + swap - 1 - k] = t;
        }
    }
    return out;
}

static NSString *sha1(NSData *data) {
    uint8_t digest[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1(data.bytes, (CC_LONG) data.length, digest);
    NSMutableString *text = [NSMutableString string];
    for (int i = 0; i < CC_SHA1_DIGEST_LENGTH; i++) [text appendFormat:@"%02x", digest[i]];
    return text;
}

- (void)useRom:(NSURL *)url {
    if (self.busy) return;
    NSNumber *size = nil;
    [url getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
    // Um ficheiro enorme escolhido por engano nem chega a ser lido
    NSData *data = size.unsignedLongLongValue == ROM_SIZE ? in_z64_order([NSData dataWithContentsOfURL:url]) : nil;
    BOOL good = data != nil && [sha1(data) isEqual:ROM_SHA1];
    _rom = good ? data : nil;
    if (good) {
        _romLabel.stringValue = [NSString stringWithFormat:@"✓ %@ é a versão US certa.", url.lastPathComponent];
        _romLabel.textColor = NSColor.systemGreenColor;
        if (![NSFileManager.defaultManager fileExistsAtPath:app_path()]) [self say:@"Tudo pronto para compilar." bad:NO];
    } else {
        _romLabel.stringValue = [NSString stringWithFormat:@"✗ %@ não é a versão US original (o código SHA-1 não corresponde).", url.lastPathComponent];
        _romLabel.textColor = NSColor.systemRedColor;
        [self say:@"" bad:NO];
    }
    [self refresh];
}

// --- Compilar

static BOOL has_tools(void) {
    NSTask *t = [NSTask new];
    t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/xcode-select"];
    t.arguments = @[ @"-p" ];
    t.standardOutput = t.standardError = NSFileHandle.fileHandleWithNullDevice;
    if (![t launchAndReturnError:nil]) return NO;
    [t waitUntilExit];
    return t.terminationStatus == 0;
}

- (void)start:(id)sender {
    if (self.busy) {
        [self cancel];
        return;
    }
    if (_rom == nil) return;
    if (has_tools()) {
        [self build];
        return;
    }
    // A janela da Apple trata da instalacao; aqui so se espera que acabe
    [NSTask launchedTaskWithExecutableURL:[NSURL fileURLWithPath:@"/usr/bin/xcode-select"] arguments:@[ @"--install" ] error:nil terminationHandler:nil];
    _waitingForTools = YES;
    _progress.indeterminate = YES;
    [_progress startAnimation:nil];
    [self say:@"Faltam as ferramentas de programação da Apple. Carrega em \"Instalar\" na janela que apareceu. A compilação começa sozinha quando acabar." bad:NO];
    [self refresh];
    _toolsTimer = [NSTimer scheduledTimerWithTimeInterval:4 repeats:YES block:^(__unused NSTimer *timer) {
        if (has_tools()) {
            [self stopWaiting];
            [self build];
        }
    }];
}

- (void)stopWaiting {
    [_toolsTimer invalidate];
    _toolsTimer = nil;
    _waitingForTools = NO;
    [_progress stopAnimation:nil];
    _progress.indeterminate = NO;
}

- (void)build {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSString *folder = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    [fm createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:@{ NSFilePosixPermissions : @0700 } error:nil];
    _romCopy = [folder stringByAppendingPathComponent:@"rom.z64"];
    [fm createDirectoryAtPath:log_path().stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createFileAtPath:log_path() contents:nil attributes:nil];
    _log = [NSFileHandle fileHandleForWritingAtPath:log_path()];
    _error = nil;
    _cancelled = NO;
    _pending = [NSMutableData data];
    _progress.doubleValue = 0;

    NSMutableArray<NSString *> *arguments = [NSMutableArray arrayWithObjects:[NSBundle.mainBundle pathForResource:@"construir" ofType:@"sh"], _romCopy, nil];
    if (_textures.state != NSControlStateValueOn) [arguments addObject:@"--sem-texturas"];
    if (_models.state != NSControlStateValueOn) [arguments addObject:@"--sem-modelos"];
    if (_cleanUp.state != NSControlStateValueOn) [arguments addObject:@"--guardar"];
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:@"/bin/bash"];
    task.arguments = arguments;
    task.standardInput = NSFileHandle.fileHandleWithNullDevice;
    NSPipe *pipe = [NSPipe pipe];
    task.standardOutput = task.standardError = pipe;
    NSError *error = nil;
    if (![_rom writeToFile:_romCopy options:0 error:&error] || ![task launchAndReturnError:&error]) {
        [fm removeItemAtPath:folder error:nil];
        [self say:[NSString stringWithFormat:@"Não foi possível começar: %@", error.localizedDescription] bad:YES];
        return;
    }
    _task = task;
    _activity = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiated | NSActivityIdleSystemSleepDisabled reason:@"A compilar o jogo"];
    [self say:@"A começar…" bad:NO];
    [self refresh];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        for (NSData *d; (d = pipe.fileHandleForReading.availableData).length > 0;) {
            dispatch_async(dispatch_get_main_queue(), ^{ [self received:d]; });
        }
        [task waitUntilExit];
        dispatch_async(dispatch_get_main_queue(), ^{ [self finished:task.terminationStatus]; });
    });
}

- (void)received:(NSData *)data {
    [_pending appendData:data];
    const char *bytes = _pending.bytes;
    NSUInteger from = 0;
    for (NSUInteger i = 0; i < _pending.length; i++) {
        if (bytes[i] != '\n') continue;
        NSData *line = [_pending subdataWithRange:NSMakeRange(from, i - from)];
        from = i + 1;
        NSString *text = [[NSString alloc] initWithData:line encoding:NSUTF8StringEncoding] ?: @"";
        if ([text hasPrefix:@"@parte "]) {
            _progress.doubleValue = [text substringFromIndex:7].doubleValue;
            continue; // Sao muitas, e nao interessam no registo
        }
        [_log writeData:line error:nil];
        [_log writeData:[NSData dataWithBytes:"\n" length:1] error:nil];
        if ([text hasPrefix:@"@etapa "] && !_cancelled) {
            _progress.doubleValue = 0;
            [self say:[[text substringFromIndex:7] stringByAppendingString:@"…"] bad:NO];
        } else if ([text hasPrefix:@"@erro "]) {
            _error = [text substringFromIndex:6];
        }
    }
    [_pending replaceBytesInRange:NSMakeRange(0, from) withBytes:NULL length:0];
}

- (void)finished:(int)status {
    [NSFileManager.defaultManager removeItemAtPath:_romCopy.stringByDeletingLastPathComponent error:nil];
    [_log closeFile];
    _log = nil;
    _task = nil;
    if (_activity != nil) [NSProcessInfo.processInfo endActivity:_activity];
    _activity = nil;
    if (_cancelled) {
        _progress.doubleValue = 0;
        [self say:@"Cancelado. O que já foi descarregado fica guardado para a próxima vez." bad:NO];
    } else if (status == 0) {
        _progress.doubleValue = 1;
        [self say:[NSString stringWithFormat:@"Pronto. O jogo está em %@.", app_path().stringByAbbreviatingWithTildeInPath] bad:NO];
        [NSApp requestUserAttention:NSInformationalRequest];
    } else {
        [self say:_error ?: @"Algo correu mal. Vê o registo." bad:YES];
    }
    [self refresh];
}

- (void)cancel {
    if (_waitingForTools) {
        [self stopWaiting];
        [self say:@"Cancelado." bad:NO];
        [self refresh];
        return;
    }
    _cancelled = YES;
    [self say:@"A cancelar…" bad:NO];
    // O script e tudo o que ele abriu
    pid_t pid = _task.processIdentifier;
    if (getpgid(pid) == pid) kill(-pid, SIGTERM);
    else [_task terminate];
}

// --- Resto

- (void)play:(id)sender {
    [NSWorkspace.sharedWorkspace openApplicationAtURL:[NSURL fileURLWithPath:app_path()] configuration:[NSWorkspaceOpenConfiguration configuration]
                                    completionHandler:^(__unused NSRunningApplication *app, NSError *error) {
        if (error != nil) dispatch_async(dispatch_get_main_queue(), ^{ [self say:error.localizedDescription bad:YES]; });
    }];
}

static void open_text(NSString *path) {
    [NSWorkspace.sharedWorkspace openURLs:@[ [NSURL fileURLWithPath:path] ]
                     withApplicationAtURL:[NSURL fileURLWithPath:@"/System/Applications/TextEdit.app"]
                            configuration:[NSWorkspaceOpenConfiguration configuration] completionHandler:nil];
}

- (void)showLog:(id)sender {
    open_text(log_path());
}

- (void)showCredits:(id)sender {
    open_text([NSBundle.mainBundle pathForResource:@"CREDITOS" ofType:@"txt"]);
}

- (BOOL)confirmStop {
    if (_task == nil) return YES;
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"Parar a compilação?";
    alert.informativeText = @"O que já foi descarregado fica guardado para a próxima vez.";
    [alert addButtonWithTitle:@"Continuar a compilar"];
    [alert addButtonWithTitle:@"Parar e sair"];
    if ([alert runModal] == NSAlertFirstButtonReturn) return NO;
    if (_task != nil) {
        [self cancel];
        [_task waitUntilExit];
        [NSFileManager.defaultManager removeItemAtPath:_romCopy.stringByDeletingLastPathComponent error:nil];
        _task = nil;
    }
    return YES;
}

- (BOOL)windowShouldClose:(NSWindow *)window {
    [NSApp terminate:nil];
    return NO;
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app {
    return [self confirmStop] ? NSTerminateNow : NSTerminateCancel;
}
@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        app.activationPolicy = NSApplicationActivationPolicyRegular;
        Launcher *launcher = [Launcher new];
        app.delegate = launcher;
        [app run];
    }
    return 0;
}
