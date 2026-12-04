#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreVideo/CoreVideo.h>

NS_ASSUME_NONNULL_BEGIN

@interface VideoDisplayLayer : NSObject

@property (nonatomic, readonly, nullable) CALayer *layer;

// Render GPU frame ofCVPixelBufferRef
- (void)renderPixelBuffer:(CVPixelBufferRef)pixelBuffer
                    ptsUs:(int64_t)ptsUs
               durationUs:(int64_t)durationUs;

// Render CPU frame of BGRA32
- (void)renderBGRA32Buffer:(const uint8_t *)bgraData
                     width:(NSInteger)width
                    height:(NSInteger)height
               bytesPerRow:(NSInteger)bytesPerRow
                     ptsUs:(int64_t)ptsUs
                durationUs:(int64_t)durationUs;

- (void)flush;

@end

NS_ASSUME_NONNULL_END
