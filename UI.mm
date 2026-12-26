#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include <os/log.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "MachVM.h"
#include "MemScanner.h"
#include "UI.h"

namespace {
constexpr float kScanEpsilon = 0.05f;               // float tolerance for a "still matches" value
constexpr size_t kMaxScannableRegionBytes = 64u * 1024u * 1024u;  // skip huge regions to keep a scan fast

// Forward declaration: defined further down with the rest of the panel-building helpers, but
// BTScannerPanel (right below) needs to call it.
UILabel* MakeLabel(NSString* text, CGFloat size, UIColor* color);
}  // namespace

@interface BTOverlayView : UIView
- (void)setSelfTestVisible:(BOOL)visible;
@end

@implementation BTOverlayView {
    CAShapeLayer* _shapes;
    BOOL _selfTest;
}

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.userInteractionEnabled = NO;
        self.backgroundColor = UIColor.clearColor;
        self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        _shapes = [CAShapeLayer layer];
        _shapes.fillColor = nil;
        _shapes.strokeColor = UIColor.greenColor.CGColor;
        _shapes.lineWidth = 2.0;
        [self.layer addSublayer:_shapes];
    }
    return self;
}

- (void)setSelfTestVisible:(BOOL)visible {
    _selfTest = visible;
    [self setNeedsLayout];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    _shapes.frame = self.bounds;
    if (!_selfTest) {
        _shapes.path = nil;
        return;
    }
    const CGFloat cx = CGRectGetMidX(self.bounds);
    const CGFloat cy = CGRectGetMidY(self.bounds);
    UIBezierPath* path = [UIBezierPath bezierPathWithRect:CGRectMake(cx - 100, cy - 60, 200, 120)];
    [path moveToPoint:CGPointMake(cx - 100, cy - 60)];
    [path addLineToPoint:CGPointMake(cx + 100, cy + 60)];
    [path moveToPoint:CGPointMake(cx + 100, cy - 60)];
    [path addLineToPoint:CGPointMake(cx - 100, cy + 60)];
    _shapes.path = path.CGPath;
}

@end

@interface BTScannerPanel : UIView
@end

@implementation BTScannerPanel {
    UITextField* _xField;
    UITextField* _yField;
    UITextField* _zField;
    UITextField* _addressField;
    UILabel* _countLabel;
    UIButton* _narrowButton;
    UIButton* _copyButton;
    UISwitch* _holdSwitch;
    std::vector<uintptr_t> _candidates;
    CADisplayLink* _holdLink;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        self.backgroundColor = UIColor.clearColor;
        [self bedrockToolBuildUI];
    }
    return self;
}

- (UITextField*)bedrockToolMakeFieldWithPlaceholder:(NSString*)placeholder {
    UITextField* field = [[UITextField alloc] init];
    field.placeholder = placeholder;
    field.font = [UIFont systemFontOfSize:12];
    field.keyboardType = UIKeyboardTypeNumbersAndPunctuation;
    field.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.1];
    field.textColor = UIColor.whiteColor;
    field.borderStyle = UITextBorderStyleRoundedRect;
    return field;
}

- (void)bedrockToolBuildUI {
    _xField = [self bedrockToolMakeFieldWithPlaceholder:@"X"];
    _yField = [self bedrockToolMakeFieldWithPlaceholder:@"Y"];
    _zField = [self bedrockToolMakeFieldWithPlaceholder:@"Z"];
    UIStackView* xyzRow = [[UIStackView alloc] initWithArrangedSubviews:@[ _xField, _yField, _zField ]];
    xyzRow.axis = UILayoutConstraintAxisHorizontal;
    xyzRow.spacing = 6;
    xyzRow.distribution = UIStackViewDistributionFillEqually;

    UIButton* scanButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [scanButton setTitle:@"Scan" forState:UIControlStateNormal];
    [scanButton addTarget:self action:@selector(bedrockToolScanTapped) forControlEvents:UIControlEventTouchUpInside];

    _narrowButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [_narrowButton setTitle:@"Narrow" forState:UIControlStateNormal];
    [_narrowButton addTarget:self action:@selector(bedrockToolNarrowTapped) forControlEvents:UIControlEventTouchUpInside];
    _narrowButton.enabled = NO;

    UIButton* clearButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [clearButton setTitle:@"Clear" forState:UIControlStateNormal];
    [clearButton addTarget:self action:@selector(bedrockToolClearTapped) forControlEvents:UIControlEventTouchUpInside];

    UIStackView* buttonRow = [[UIStackView alloc] initWithArrangedSubviews:@[ scanButton, _narrowButton, clearButton ]];
    buttonRow.axis = UILayoutConstraintAxisHorizontal;
    buttonRow.spacing = 10;
    buttonRow.distribution = UIStackViewDistributionEqualSpacing;

    _countLabel = [[UILabel alloc] init];
    _countLabel.text = @"0 candidate(s)";
    _countLabel.font = [UIFont systemFontOfSize:11];
    _countLabel.textColor = [UIColor colorWithWhite:0.75 alpha:1.0];

    _copyButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [_copyButton setTitle:@"Copy addresses" forState:UIControlStateNormal];
    _copyButton.titleLabel.font = [UIFont systemFontOfSize:11];
    [_copyButton addTarget:self action:@selector(bedrockToolCopyTapped) forControlEvents:UIControlEventTouchUpInside];
    _copyButton.enabled = NO;

    UIStackView* countRow = [[UIStackView alloc] initWithArrangedSubviews:@[ _countLabel, _copyButton ]];
    countRow.axis = UILayoutConstraintAxisHorizontal;
    countRow.distribution = UIStackViewDistributionEqualSpacing;

    _addressField = [self bedrockToolMakeFieldWithPlaceholder:@"0xHEX address to hold"];

    UILabel* holdTextLabel = MakeLabel(@"Hold X/Y/Z at that address", 11, UIColor.whiteColor);
    _holdSwitch = [[UISwitch alloc] init];
    [_holdSwitch addTarget:self action:@selector(bedrockToolHoldToggled) forControlEvents:UIControlEventValueChanged];
    UIStackView* holdRow = [[UIStackView alloc] initWithArrangedSubviews:@[ holdTextLabel, _holdSwitch ]];
    holdRow.axis = UILayoutConstraintAxisHorizontal;
    holdRow.distribution = UIStackViewDistributionEqualSpacing;

    UIStackView* stack = [[UIStackView alloc] initWithArrangedSubviews:@[
        MakeLabel(@"Memory scanner (value scan, in-process)", 12, UIColor.whiteColor),
        xyzRow, buttonRow, countRow, _addressField, holdRow
    ]];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 6;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [self addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.topAnchor constraintEqualToAnchor:self.topAnchor],
        [stack.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [stack.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [stack.trailingAnchor constraintEqualToAnchor:self.trailingAnchor],
    ]];
}

- (void)bedrockToolUpdateCountLabel {
    _countLabel.text = [NSString stringWithFormat:@"%zu candidate(s)", _candidates.size()];
}

- (void)bedrockToolScanTapped {
    const float x = _xField.text.floatValue;
    const float y = _yField.text.floatValue;
    const float z = _zField.text.floatValue;
    _countLabel.text = @"Scanning…";
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        std::vector<memscan::Snapshot> snapshots;
        for (const auto& region : machvm::EnumerateRegions()) {
            if (!region.readable || !region.writable) continue;
            if (region.size == 0 || region.size > kMaxScannableRegionBytes) continue;
            std::vector<uint8_t> bytes;
            if (machvm::ReadMemory(region.base, region.size, bytes)) {
                snapshots.push_back({region.base, std::move(bytes)});
            }
        }
        auto hits = memscan::FindVec3(snapshots, x, y, z, kScanEpsilon);
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_candidates = hits;
            [self bedrockToolUpdateCountLabel];
            self->_narrowButton.enabled = !hits.empty();
            self->_copyButton.enabled = !hits.empty();
        });
    });
}

- (void)bedrockToolNarrowTapped {
    const float x = _xField.text.floatValue;
    const float y = _yField.text.floatValue;
    const float z = _zField.text.floatValue;
    std::vector<uintptr_t> candidatesCopy = _candidates;
    _narrowButton.enabled = NO;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        auto narrowed = memscan::Narrow(candidatesCopy, x, y, z, kScanEpsilon,
            [](uintptr_t address, std::array<uint8_t, 12>& out) {
                std::vector<uint8_t> buffer;
                if (!machvm::ReadMemory(address, 12, buffer)) return false;
                std::copy(buffer.begin(), buffer.end(), out.begin());
                return true;
            });
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_candidates = narrowed;
            [self bedrockToolUpdateCountLabel];
            self->_narrowButton.enabled = !narrowed.empty();
            self->_copyButton.enabled = !narrowed.empty();
        });
    });
}

- (void)bedrockToolClearTapped {
    _candidates.clear();
    [self bedrockToolUpdateCountLabel];
    _narrowButton.enabled = NO;
    _copyButton.enabled = NO;
}

- (void)bedrockToolCopyTapped {
    NSMutableArray<NSString*>* lines = [NSMutableArray array];
    for (uintptr_t address : _candidates) {
        [lines addObject:[NSString stringWithFormat:@"0x%llx", (unsigned long long)address]];
    }
    UIPasteboard.generalPasteboard.string = [lines componentsJoinedByString:@"\n"];
}

- (void)bedrockToolHoldToggled {
    [_holdLink invalidate];
    _holdLink = nil;
    if (_holdSwitch.isOn) {
        _holdLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(bedrockToolHoldTick)];
        [_holdLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
}

- (void)bedrockToolHoldTick {
    const uintptr_t address = static_cast<uintptr_t>(strtoull(_addressField.text.UTF8String ?: "", nullptr, 16));
    if (address == 0) return;
    const float values[3] = {_xField.text.floatValue, _yField.text.floatValue, _zField.text.floatValue};
    std::vector<uint8_t> bytes(12);
    std::memcpy(bytes.data(), values, 12);
    machvm::WriteMemory(address, bytes);
}

- (void)dealloc {
    [_holdLink invalidate];
}

@end

namespace {

struct Feature {
    const char* name;
    const char* needs;
};

// Nothing below is implemented yet; "needs" lists the game data that has to be measured first.
constexpr Feature kFeatures[] = {
    {"ESP", "entity list, entity position and size, view matrix"},
    {"ESP block", "a way to look up blocks around the player, view matrix"},
    {"Free cam", "camera position and rotation fields, plus a per-frame point to write them"},
    {"Free look", "view angles separated from the player's rotation"},
    {"Fly", "local player and its movement or ability fields"},
};

bool g_installed = false;

UIWindow* FindGameWindow() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    UIApplication* application = UIApplication.sharedApplication;
    for (UIWindow* window in application.windows) {
        if (window.isKeyWindow) return window;
    }
    return application.windows.firstObject;
#pragma clang diagnostic pop
}

UILabel* MakeLabel(NSString* text, CGFloat size, UIColor* color) {
    UILabel* label = [[UILabel alloc] init];
    label.text = text;
    label.numberOfLines = 0;
    label.font = [UIFont systemFontOfSize:size];
    label.textColor = color;
    return label;
}

UIView* BuildPanel(NSString* status, BTOverlayView* overlay) {
    NSMutableArray<UIView*>* rows = [NSMutableArray array];
    [rows addObject:MakeLabel(@"BedrockTool", 15, UIColor.whiteColor)];
    [rows addObject:MakeLabel(status, 11, [UIColor colorWithWhite:0.75 alpha:1.0])];

    UILabel* selfTestLabel = MakeLabel(@"Overlay self-test", 13, UIColor.whiteColor);
    UISwitch* selfTestSwitch = [[UISwitch alloc] init];
    __weak UISwitch* weakSwitch = selfTestSwitch;
    [selfTestSwitch addAction:[UIAction actionWithHandler:^(__kindof UIAction* action) {
                        [overlay setSelfTestVisible:weakSwitch.isOn];
                    }]
             forControlEvents:UIControlEventValueChanged];
    UIStackView* selfTestRow = [[UIStackView alloc] initWithArrangedSubviews:@[ selfTestLabel, selfTestSwitch ]];
    selfTestRow.axis = UILayoutConstraintAxisHorizontal;
    selfTestRow.distribution = UIStackViewDistributionEqualSpacing;
    [rows addObject:selfTestRow];

    for (const Feature& feature : kFeatures) {
        NSString* text = [NSString stringWithFormat:@"%s: not implemented. Needs %s.", feature.name, feature.needs];
        [rows addObject:MakeLabel(text, 11, [UIColor colorWithWhite:0.6 alpha:1.0])];
    }
    [rows addObject:MakeLabel(@"A found address only confirms the field; it moves every relaunch.",
                              10, [UIColor colorWithWhite:0.5 alpha:1.0])];
    [rows addObject:[[BTScannerPanel alloc] init]];

    UIView* panel = [[UIView alloc] init];
    panel.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.8];
    panel.layer.cornerRadius = 10;
    panel.translatesAutoresizingMaskIntoConstraints = NO;
    panel.hidden = YES;

    UIStackView* stack = [[UIStackView alloc] initWithArrangedSubviews:rows];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 6;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [panel addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.topAnchor constraintEqualToAnchor:panel.topAnchor constant:10],
        [stack.bottomAnchor constraintEqualToAnchor:panel.bottomAnchor constant:-10],
        [stack.leadingAnchor constraintEqualToAnchor:panel.leadingAnchor constant:10],
        [stack.trailingAnchor constraintEqualToAnchor:panel.trailingAnchor constant:-10],
    ]];
    return panel;
}

void Install(UIWindow* window, NSString* status) {
    BTOverlayView* overlay = [[BTOverlayView alloc] initWithFrame:window.bounds];
    [window addSubview:overlay];

    UIView* panel = BuildPanel(status, overlay);
    [window addSubview:panel];

    UIButton* button = [UIButton buttonWithType:UIButtonTypeSystem];
    [button setTitle:@"BT" forState:UIControlStateNormal];
    button.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.6];
    button.layer.cornerRadius = 22;
    button.translatesAutoresizingMaskIntoConstraints = NO;
    __weak UIView* weakPanel = panel;
    [button addAction:[UIAction actionWithHandler:^(__kindof UIAction* action) {
                weakPanel.hidden = !weakPanel.hidden;
            }]
        forControlEvents:UIControlEventTouchUpInside];
    [window addSubview:button];

    UILayoutGuide* safe = window.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [button.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:16],
        [button.topAnchor constraintEqualToAnchor:safe.topAnchor constant:12],
        [button.widthAnchor constraintEqualToConstant:44],
        [button.heightAnchor constraintEqualToConstant:44],
        [panel.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:16],
        [panel.topAnchor constraintEqualToAnchor:button.bottomAnchor constant:8],
        [panel.widthAnchor constraintEqualToConstant:320],
    ]];
}

void TryInstall(NSString* status, int attempt) {
    UIWindow* window = FindGameWindow();
    if (!window) {
        if (attempt >= 40) {
            os_log_error(OS_LOG_DEFAULT, "BedrockTool: the game has no window after 40 attempts, UI not installed");
            return;
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            TryInstall(status, attempt + 1);
        });
        return;
    }
    Install(window, status);
}

}  // namespace

namespace ui {

void Start(const std::string& statusLine) {
    if (g_installed) return;
    g_installed = true;
    TryInstall([NSString stringWithUTF8String:statusLine.c_str()], 0);
}

}  // namespace ui
