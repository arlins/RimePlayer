#import "MacUtils.h"

@implementation MacUtils

+ (void)resizeMainWindow:(int)w height:(int)h center:(BOOL)center {
    NSWindow *mainWindow = [[NSApplication sharedApplication] mainWindow];
    
    if (mainWindow) {
        CGFloat targetWidth = w;
        CGFloat targetHeight = h;
        
        NSRect windowRect = mainWindow.frame;
        
        if (center) {
            NSRect screenRect = [mainWindow.screen visibleFrame];
            windowRect.origin.x = NSMinX(screenRect) + (NSWidth(screenRect) - targetWidth) / 2.0;
            windowRect.origin.y = NSMinY(screenRect) + (NSHeight(screenRect) - targetHeight) / 2.0;
        } else {
            windowRect.origin.y += (windowRect.size.height - targetHeight);
        }
        
        windowRect.size.width = targetWidth;
        windowRect.size.height = targetHeight;
        
        [mainWindow setFrame:windowRect display:YES animate:NO];
        
        if (mainWindow.contentView) {
            mainWindow.contentView.frame = NSMakeRect(0, 0, targetWidth, targetHeight);
            mainWindow.contentView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            if (mainWindow.contentView.layer) {
                mainWindow.contentView.layer.backgroundColor = [NSColor blackColor].CGColor;
            }
        }
        
        [mainWindow layoutIfNeeded];
    }
}

@end
