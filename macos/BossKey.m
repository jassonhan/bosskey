// ============================================================================
//  BossKey.m - macOS 老板键 v2
//  功能：全局热键 → 隐藏/杀死指定应用 → LaunchAgent 自启动 → 配置界面
//  编译：clang -framework Cocoa -framework Carbon -O2 -o BossKey BossKey.m -fobjc-arc
//  打包：./make-app.sh → BossKey.app
// ============================================================================

#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>

// ============================ 配置模型 ======================================

@interface BossKeyConfig : NSObject
@property UInt32 minMod,  minKey,  killMod,  killKey,  uiMod,  uiKey;
@property NSInteger showUIThreshold;
@property NSTimeInterval showUITimeWindow;
@property BOOL autoStart;
@property (copy) NSMutableArray<NSString*>* processNames;
+(instancetype)shared;
-(void)load;
-(void)save;
-(NSString*)hotkeyStringForMod:(UInt32)mod key:(UInt32)key;
-(void)parseHotkeyString:(NSString*)s mod:(UInt32*)mod key:(UInt32*)key;
@end

@implementation BossKeyConfig
+(instancetype)shared {
    static BossKeyConfig* i; static dispatch_once_t t;
    dispatch_once(&t, ^{ i = [self new]; [i resetDefaults]; });
    return i;
}
-(void)resetDefaults {
    _minMod = controlKey | optionKey; _minKey = kVK_ANSI_M;
    _killMod = controlKey | optionKey; _killKey = kVK_ANSI_K;
    _uiMod = controlKey | optionKey;   _uiKey = kVK_ANSI_H;
    _showUIThreshold = 5; _showUITimeWindow = 3.0;
    _autoStart = YES;
    _processNames = [@[@"Safari",@"Google Chrome",@"Slack",@"WeChat"] mutableCopy];
}
-(NSString*)configPath {
    NSString* d = [[NSSearchPathForDirectoriesInDomains(
        NSApplicationSupportDirectory, NSUserDomainMask, YES) firstObject]
        stringByAppendingPathComponent:@"BossKey"];
    [[NSFileManager defaultManager] createDirectoryAtPath:d
        withIntermediateDirectories:YES attributes:nil error:nil];
    return [d stringByAppendingPathComponent:@"config.plist"];
}
-(void)load {
    NSDictionary* d = [NSDictionary dictionaryWithContentsOfFile:[self configPath]];
    if (!d) return;
    if (d[@"minMod"])  _minMod  = [d[@"minMod"] unsignedIntValue];
    if (d[@"minKey"])  _minKey  = [d[@"minKey"] unsignedIntValue];
    if (d[@"killMod"]) _killMod = [d[@"killMod"] unsignedIntValue];
    if (d[@"killKey"]) _killKey = [d[@"killKey"] unsignedIntValue];
    if (d[@"uiMod"])   _uiMod   = [d[@"uiMod"] unsignedIntValue];
    if (d[@"uiKey"])   _uiKey   = [d[@"uiKey"] unsignedIntValue];
    if (d[@"showUIThreshold"])  _showUIThreshold  = [d[@"showUIThreshold"] integerValue];
    if (d[@"showUITimeWindow"]) _showUITimeWindow = [d[@"showUITimeWindow"] doubleValue];
    if (d[@"autoStart"])        _autoStart         = [d[@"autoStart"] boolValue];
    if (d[@"processNames"])     _processNames      = [d[@"processNames"] mutableCopy];
    if (!_processNames) _processNames = [NSMutableArray array];
}
-(void)save {
    NSMutableDictionary* d = [NSMutableDictionary dictionary];
    for (NSString* k in @[@"minMod",@"minKey",@"killMod",@"killKey",@"uiMod",@"uiKey"])
        d[k] = @([self valueForKey:k]);
    d[@"showUIThreshold"]  = @(_showUIThreshold);
    d[@"showUITimeWindow"] = @(_showUITimeWindow);
    d[@"autoStart"]  = @(_autoStart);
    d[@"processNames"] = _processNames;
    [d writeToFile:[self configPath] atomically:YES];
}
-(NSString*)hotkeyStringForMod:(UInt32)mod key:(UInt32)key {
    NSMutableString* s = [NSMutableString string];
    if (mod & controlKey) [s appendString:@"Ctrl+"];
    if (mod & optionKey)  [s appendString:@"Opt+"];
    if (mod & cmdKey)     [s appendString:@"Cmd+"];
    if (mod & shiftKey)   [s appendString:@"Shift+"];
    if (key >= 'A' && key <= 'Z') [s appendFormat:@"%c", key];
    else if (key >= kVK_F1 && key <= kVK_F12) [s appendFormat:@"F%d", key - kVK_F1 + 1];
    else [s appendString:@"?"];
    return s;
}
-(void)parseHotkeyString:(NSString*)s mod:(UInt32*)mod key:(UInt32*)key {
    *mod = 0; *key = 0;
    NSArray* parts = [s componentsSeparatedByString:@"+"];
    for (NSString* p in parts) {
        NSString* t = [p stringByTrimmingCharactersInSet:
            [NSCharacterSet whitespaceCharacterSet]];
        if ([t caseInsensitiveCompare:@"Ctrl"] == NSOrderedSame) *mod |= controlKey;
        else if ([t caseInsensitiveCompare:@"Opt"] == NSOrderedSame || [t caseInsensitiveCompare:@"Alt"] == NSOrderedSame) *mod |= optionKey;
        else if ([t caseInsensitiveCompare:@"Cmd"] == NSOrderedSame) *mod |= cmdKey;
        else if ([t caseInsensitiveCompare:@"Shift"] == NSOrderedSame) *mod |= shiftKey;
        else if (t.length == 1) *key = toupper([t characterAtIndex:0]);
        else if ([[t lowercaseString] hasPrefix:@"f"]) *key = kVK_F1 + [[t substringFromIndex:1] intValue] - 1;
    }
}
@end

// ============================ 热键管理器 ====================================

@interface HotKeyManager : NSObject
-(void)registerAll;
-(void)unregisterAll;
@end

@implementation HotKeyManager {
    EventHandlerRef _handler;
    NSMutableArray<NSValue*>* _refs;
}
-(instancetype)init {
    if (self = [super init]) { _refs = [NSMutableArray array]; }
    return self;
}
-(void)registerAll {
    BossKeyConfig* c = [BossKeyConfig shared];
    [self reg:c.minMod key:c.minKey id:1 sig:'BMIN'];
    [self reg:c.killMod key:c.killKey id:2 sig:'BKIL'];
    [self reg:c.uiMod key:c.uiKey id:3 sig:'BUI_'];
    if (!_handler) {
        EventTypeSpec e[] = {{kEventClassKeyboard, kEventHotKeyPressed}};
        InstallApplicationEventHandler(&HotKeyHandler, 1, e, NULL, &_handler);
    }
}
-(void)reg:(UInt32)mod key:(UInt32)key id:(UInt32)id sig:(OSType)sig {
    EventHotKeyRef ref;
    if (RegisterEventHotKey(key, mod, (EventHotKeyID){sig,id},
            GetApplicationEventTarget(), 0, &ref) == noErr)
        [_refs addObject:[NSValue valueWithPointer:ref]];
}
-(void)unregisterAll {
    for (NSValue* v in _refs) UnregisterEventHotKey((EventHotKeyRef)v.pointerValue);
    [_refs removeAllObjects];
}
static OSStatus HotKeyHandler(EventHandlerCallRef, EventRef e, void*) {
    EventHotKeyID hk;
    GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID,
                      NULL, sizeof(hk), NULL, &hk);
    dispatch_async(dispatch_get_main_queue(), ^{
        [(AppDelegate*)NSApp.delegate handleHotKey:hk.id];
    });
    return noErr;
}
@end

// ============================ 进程管理器 ====================================

@interface ProcessManager : NSObject
+(void)hideTargets;
+(void)killTargets;
@end

@implementation ProcessManager
+(NSArray<NSRunningApplication*>*)matchedApps {
    NSArray* targets = [BossKeyConfig shared].processNames;
    NSMutableArray* r = [NSMutableArray array];
    for (NSRunningApplication* a in [NSWorkspace sharedWorkspace].runningApplications) {
        if (a.activationPolicy != NSApplicationActivationPolicyRegular) continue;
        for (NSString* t in targets) {
            if (t.length && [a.localizedName rangeOfString:t
                options:NSCaseInsensitiveSearch].location != NSNotFound) {
                [r addObject:a]; break;
            }
        }
    }
    return r;
}
+(void)hideTargets { for (NSRunningApplication* a in [self matchedApps]) [a hide]; }
+(void)killTargets { for (NSRunningApplication* a in [self matchedApps]) [a forceTerminate]; }
@end

// ============================ 开机自启动 ====================================

@interface LaunchAgentManager : NSObject
+(void)setAutoStart:(BOOL)on;
+(BOOL)isEnabled;
@end

@implementation LaunchAgentManager
+(NSString*)plistPath {
    return [NSHomeDirectory() stringByAppendingPathComponent:
            @"Library/LaunchAgents/com.bosskey.plist"];
}
+(void)setAutoStart:(BOOL)on {
    NSString* p = [self plistPath];
    if (!on) { [[NSFileManager defaultManager] removeItemAtPath:p error:nil]; return; }
    NSDictionary* d = @{
        @"Label": @"com.bosskey",
        @"ProgramArguments": @[NSBundle.mainBundle.executablePath ?: NSProcessInfo.processInfo.arguments[0]],
        @"RunAtLoad": @YES,
        @"KeepAlive": @NO
    };
    [d writeToFile:p atomically:YES];
    // 确保 launchd 加载
    system("launchctl unload ~/Library/LaunchAgents/com.bosskey.plist 2>/dev/null");
    system("launchctl load ~/Library/LaunchAgents/com.bosskey.plist 2>/dev/null");
}
+(BOOL)isEnabled {
    return [[NSFileManager defaultManager] fileExistsAtPath:[self plistPath]];
}
@end

// ============================ 配置窗口 ======================================

@interface ConfigWC : NSWindowController <NSTableViewDataSource>
@end

@implementation ConfigWC {
    NSButton *_ctrlBoxes[12];
    NSPopUpButton *_keyBtns[3];
    NSTextField *_thresholdField, *_timeField;
    NSButton *_autoStartCb;
    NSTextField *_procInput;
    NSTableView *_procTable;
    NSMutableArray<NSString*>* _procNames;
}
-(instancetype)init {
    NSWindow* w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,620,500)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    w.title = @"BossKey - 配置面板"; [w center];
    if (self = [super initWithWindow:w]) {
        BossKeyConfig* c = [BossKeyConfig shared];
        _procNames = [c.processNames mutableCopy];
    }
    return self;
}

-(void)windowDidLoad {
    [super windowDidLoad];
    NSView* v = self.window.contentView;
    BossKeyConfig* c = [BossKeyConfig shared];
    int y = 460;

    // --- 热键编辑 ---
    [v addSubview:[self label:@"快捷键设置（修改后点保存生效）" r:NSMakeRect(15,y,300,18)]];
    y -= 24;

    UInt32 mods[] = {c.minMod, c.killMod, c.uiMod};
    UInt32 keys[] = {c.minKey, c.killKey, c.uiKey};
    NSString* labels[] = {@"最小化进程:", @"强制退出:", @"显示配置:"};

    for (int i = 0; i < 3; i++) {
        [v addSubview:[self label:labels[i] r:NSMakeRect(15, y+2, 80, 20)]];
        int bx = 100;
        for (int b = 0; b < 4; b++) {
            UInt32 flag = (UInt32[]){controlKey, optionKey, cmdKey, shiftKey}[b];
            NSString* title = (NSString*[]){@"Ctrl",@"Opt",@"Cmd",@"Shift"}[b];
            NSButton* cb = [NSButton checkboxWithTitle:title target:nil action:nil];
            cb.frame = NSMakeRect(bx, y, 60, 22);
            cb.state = (mods[i] & flag) ? NSControlStateValueOn : NSControlStateValueOff;
            cb.tag = i*4 + b;
            _ctrlBoxes[i*4+b] = cb;
            [v addSubview:cb];
            bx += 63;
        }
        NSPopUpButton* kb = [self keyPopUp:NSMakeRect(bx, y-2, 80, 24) selKey:keys[i]];
        _keyBtns[i] = kb;
        [v addSubview:kb];
        y -= 26;
    }
    // ShowUI 连按次数
    [v addSubview:[self label:@"连按" r:NSMakeRect(355, y+28, 35, 20)]];
    _thresholdField = [[NSTextField alloc] initWithFrame:NSMakeRect(395, y+26, 45, 24)];
    _thresholdField.stringValue = [@(c.showUIThreshold) stringValue];
    _thresholdField.bezelStyle = NSTextFieldRoundedBezel;
    [v addSubview:_thresholdField];
    [v addSubview:[self label:@"次呼出" r:NSMakeRect(445, y+28, 50, 20)]];
    y -= 8;

    // 分割线
    [v addSubview:[self separator:y]];
    y -= 14;

    // --- 进程列表 ---
    [v addSubview:[self label:@"进程名 (部分匹配, 如 Safari):" r:NSMakeRect(15, y, 250, 18)]];
    y -= 22;
    _procInput = [[NSTextField alloc] initWithFrame:NSMakeRect(15, y, 310, 24)];
    _procInput.bezelStyle = NSTextFieldRoundedBezel;
    [v addSubview:_procInput];

    NSButton* addB = [NSButton buttonWithTitle:@"+ 添加" target:self action:@selector(addProc:)];
    addB.frame = NSMakeRect(335, y-1, 80, 26);
    addB.bezelStyle = NSBezelStyleRounded;
    [v addSubview:addB];
    y -= 32;

    NSScrollView* sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(15, y-120, 430, 120)];
    _procTable = [[NSTableView alloc] initWithFrame:NSMakeRect(0,0,426,120)];
    _procTable.headerView = nil;
    NSTableColumn* col = [[NSTableColumn alloc] initWithIdentifier:@"n"];
    col.width = 422;
    [_procTable addTableColumn:col];
    _procTable.dataSource = self;
    [_procTable reloadData];
    sv.documentView = _procTable;
    sv.hasVerticalScroller = YES;
    [v addSubview:sv];

    NSButton* delB = [NSButton buttonWithTitle:@"删除选中" target:self action:@selector(delProc:)];
    delB.frame = NSMakeRect(455, y-80, 90, 28);
    delB.bezelStyle = NSBezelStyleRounded;
    [v addSubview:delB];
    y -= 128;

    // 分割线
    [v addSubview:[self separator:y]];
    y -= 14;

    // --- 高级设置 ---
    [v addSubview:[self label:@"连按时间窗口 (秒):" r:NSMakeRect(15, y, 130, 22)]];
    _timeField = [[NSTextField alloc] initWithFrame:NSMakeRect(150, y-1, 55, 24)];
    _timeField.stringValue = [NSString stringWithFormat:@"%.0f", c.showUITimeWindow];
    _timeField.bezelStyle = NSTextFieldRoundedBezel;
    [v addSubview:_timeField];
    [v addSubview:[self label:@"(在此期间连按才算)" r:NSMakeRect(210, y, 170, 22)]];
    y -= 28;

    _autoStartCb = [NSButton checkboxWithTitle:@"开机自启动" target:nil action:nil];
    _autoStartCb.frame = NSMakeRect(15, y, 160, 22);
    _autoStartCb.state = c.autoStart ? NSControlStateValueOn : NSControlStateValueOff;
    [v addSubview:_autoStartCb];
    y -= 28;

    // --- 按钮 ---
    NSButton* saveB = [NSButton buttonWithTitle:@"保存配置" target:self action:@selector(save:)];
    saveB.frame = NSMakeRect(320, y, 90, 32);
    saveB.bezelStyle = NSBezelStyleRounded; saveB.keyEquivalent = @"\r";
    [v addSubview:saveB];

    NSButton* rstB = [NSButton buttonWithTitle:@"重置" target:self action:@selector(reset:)];
    rstB.frame = NSMakeRect(420, y, 70, 32);
    rstB.bezelStyle = NSBezelStyleRounded;
    [v addSubview:rstB];

    NSButton* clsB = [NSButton buttonWithTitle:@"关闭" target:self action:@selector(closeWin:)];
    clsB.frame = NSMakeRect(500, y, 65, 32);
    clsB.bezelStyle = NSBezelStyleRounded;
    [v addSubview:clsB];
}

// 读回 modifier
-(UInt32)readModForRow:(int)i {
    UInt32 m = 0;
    for (int b = 0; b < 4; b++) {
        if (_ctrlBoxes[i*4+b] && _ctrlBoxes[i*4+b].state == NSControlStateValueOn) {
            UInt32 flags[] = {controlKey, optionKey, cmdKey, shiftKey};
            m |= flags[b];
        }
    }
    return m;
}
-(UInt32)readKeyBtn:(NSPopUpButton*)b {
    NSInteger idx = b.indexOfSelectedItem;
    if (idx < 26) return (UInt32)('A' + idx);
    return (UInt32)(kVK_F1 + idx - 26);
}

-(NSTextField*)label:(NSString*)s r:(NSRect)r {
    NSTextField* t = [NSTextField labelWithString:s];
    t.frame = r; return t;
}
-(NSBox*)separator:(CGFloat)y {
    NSBox* b = [NSBox new]; b.boxType = NSBoxSeparator;
    b.frame = NSMakeRect(15, y, 585, 1); return b;
}
-(NSPopUpButton*)keyPopUp:(NSRect)r selKey:(UInt32)k {
    NSPopUpButton* b = [[NSPopUpButton alloc] initWithFrame:r pullsDown:NO];
    for (int c='A'; c<='Z'; c++) [b addItemWithTitle:[NSString stringWithFormat:@"%c",c]];
    for (int i=1; i<=12; i++) [b addItemWithTitle:[NSString stringWithFormat:@"F%d",i]];
    NSInteger idx = (k>='A'&&k<='Z') ? (k-'A') : (26+k-kVK_F1);
    [b selectItemAtIndex:idx];
    return b;
}

-(NSInteger)numberOfRowsInTableView:(NSTableView*)tv { return _procNames.count; }
-(id)tableView:(NSTableView*)tv objectValueForTableColumn:(NSTableColumn*)c row:(NSInteger)r {
    return _procNames[r];
}
-(void)addProc:(id)s {
    NSString* s2 = _procInput.stringValue;
    if (s2.length) { [_procNames addObject:s2]; [_procTable reloadData]; _procInput.stringValue = @""; }
}
-(void)delProc:(id)s {
    NSInteger r = _procTable.selectedRow;
    if (r >= 0) { [_procNames removeObjectAtIndex:r]; [_procTable reloadData]; }
}

-(void)save:(id)s {
    BossKeyConfig* c = [BossKeyConfig shared];
    c.minMod = [self readModForRow:0]; c.minKey = [self readKeyBtn:_keyBtns[0]];
    c.killMod = [self readModForRow:1]; c.killKey = [self readKeyBtn:_keyBtns[1]];
    c.uiMod = [self readModForRow:2]; c.uiKey = [self readKeyBtn:_keyBtns[2]];
    c.showUIThreshold = _thresholdField.integerValue;
    c.showUITimeWindow = _timeField.doubleValue;
    c.autoStart = (_autoStartCb.state == NSControlStateValueOn);
    c.processNames = _procNames;
    [c save];
    [LaunchAgentManager setAutoStart:c.autoStart];
    [NSApp.delegate performSelector:@selector(reloadHotkeys)];

    NSAlert* a = [NSAlert new];
    a.messageText = @"配置已保存并生效！"; [a runModal];
}
-(void)reset:(id)s {
    [[BossKeyConfig shared] load];
    [self close];
}
-(void)closeWin:(id)s { [self close]; }
@end

// ============================ AppDelegate ===================================

@interface AppDelegate : NSObject <NSApplicationDelegate>
-(void)handleHotKey:(UInt32)idx;
-(void)reloadHotkeys;
@end

@implementation AppDelegate {
    HotKeyManager* _hkMgr;
    NSUInteger _uiCount;
    NSDate* _lastUITime;
    ConfigWC* _configWin;
}
-(void)applicationDidFinishLaunching:(NSNotification*)n {
    // 单实例
    NSString* me = NSProcessInfo.processInfo.processName;
    for (NSRunningApplication* a in [NSWorkspace sharedWorkspace].runningApplications)
        if (![a isEqual:NSRunningApplication.currentApplication] &&
            [a.processName isEqualToString:me]) { [NSApp terminate:nil]; return; }

    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [[BossKeyConfig shared] load];
    if ([BossKeyConfig shared].autoStart) [LaunchAgentManager setAutoStart:YES];

    _hkMgr = [HotKeyManager new];
    [_hkMgr registerAll];
}
-(void)handleHotKey:(UInt32)idx {
    if (idx == 1) [ProcessManager hideTargets];
    else if (idx == 2) [ProcessManager killTargets];
    else if (idx == 3) {
        BossKeyConfig* c = [BossKeyConfig shared];
        if (_lastUITime && [[NSDate date] timeIntervalSinceDate:_lastUITime] > c.showUITimeWindow)
            _uiCount = 0;
        _uiCount++;
        _lastUITime = [NSDate date];
        if (_uiCount >= (NSUInteger)c.showUIThreshold) {
            _uiCount = 0;
            if (!_configWin) _configWin = [ConfigWC new];
            [_configWin showWindow:nil];
            [NSApp activateIgnoringOtherApps:YES];
        }
    }
}
-(void)reloadHotkeys { [_hkMgr unregisterAll]; [_hkMgr registerAll]; }
-(BOOL)applicationShouldHandleReopen:(NSApplication*)s hasVisibleWindows:(BOOL)f {
    if (!_configWin) _configWin = [ConfigWC new];
    [_configWin showWindow:nil]; [NSApp activateIgnoringOtherApps:YES];
    return YES;
}
@end

int main() { @autoreleasepool { NSApp.delegate = [AppDelegate new]; [NSApp run]; } return 0; }
