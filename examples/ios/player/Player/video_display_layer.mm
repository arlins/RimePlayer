#import "video_display_layer.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import "mp_defs.h"

@interface VideoDisplayLayer ()

@property (nonatomic, strong) AVSampleBufferDisplayLayer *videoLayer;

@end

@implementation VideoDisplayLayer

#pragma mark - Lifecycle

- (instancetype)init {
    self = [super init];
    if (self) {
        _videoLayer = [[AVSampleBufferDisplayLayer alloc] init];
        _videoLayer.videoGravity = AVLayerVideoGravityResizeAspect;
        _videoLayer.opaque = YES;
    }
    return self;
}

- (void)dealloc {
    if (_videoLayer) {
        [_videoLayer flushAndRemoveImage];
        _videoLayer = nil;
    }
}

#pragma mark - Public Properties

- (CALayer *)layer {
    return self.videoLayer;
}

#pragma mark - Public Methods

- (void)renderPixelBuffer:(CVPixelBufferRef)pixelBuffer
                    ptsUs:(int64_t)ptsUs
               durationUs:(int64_t)durationUs {
    if (!pixelBuffer || !self.videoLayer) {
        return;
    }
    [self enqueuePixelBuffer:pixelBuffer ptsUs:ptsUs durationUs:durationUs];
}

- (void)renderBGRA32Buffer:(const uint8_t *)bgraData
                     width:(NSInteger)width
                    height:(NSInteger)height
               bytesPerRow:(NSInteger)bytesPerRow
                     ptsUs:(int64_t)ptsUs
                durationUs:(int64_t)durationUs {
    if (!bgraData || width <= 0 || height <= 0 || !self.videoLayer) {
        return;
    }

    CVPixelBufferRef pixelBuffer = NULL;
    NSDictionary *options = @{
        (id)kCVPixelBufferCGImageCompatibilityKey : @YES,
        (id)kCVPixelBufferCGBitmapContextCompatibilityKey : @YES,
        (__bridge id)kCVPixelBufferIOSurfacePropertiesKey : @{}
    };

    CVReturn status = CVPixelBufferCreate(kCFAllocatorDefault,
                                          (size_t)width,
                                          (size_t)height,
                                          kCVPixelFormatType_32BGRA,
                                          (__bridge CFDictionaryRef)options,
                                          &pixelBuffer);

    if (status != kCVReturnSuccess || !pixelBuffer) {
        return;
    }

    CVPixelBufferLockBaseAddress(pixelBuffer, 0);
    void *destBase = CVPixelBufferGetBaseAddress(pixelBuffer);
    size_t destBytesPerRow = CVPixelBufferGetBytesPerRow(pixelBuffer);

    if (destBytesPerRow == (size_t)bytesPerRow) {
        memcpy(destBase, bgraData, (size_t)(bytesPerRow * height));
    } else {
        const uint8_t *srcPtr = bgraData;
        uint8_t *destPtr = (uint8_t *)destBase;
        size_t copyBytes = (size_t)width * 4;
        
        if (copyBytes > destBytesPerRow) {
            copyBytes = destBytesPerRow;
        }
        if (copyBytes > (size_t)bytesPerRow) {
            copyBytes = (size_t)bytesPerRow;
        }

        for (NSInteger h = 0; h < height; ++h) {
            memcpy(destPtr, srcPtr, copyBytes);
            srcPtr += bytesPerRow;
            destPtr += destBytesPerRow;
        }
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer, 0);

    [self enqueuePixelBuffer:pixelBuffer ptsUs:ptsUs durationUs:durationUs];
    CFRelease(pixelBuffer);
}

- (void)flush {
    MP_LOG("[VLAYER] Flush layer");
    if (self.videoLayer) {
        [self.videoLayer flushAndRemoveImage];
    }
}

#pragma mark - Private Helpers

- (void)enqueuePixelBuffer:(CVPixelBufferRef)pixelBuffer
                     ptsUs:(int64_t)ptsUs
                durationUs:(int64_t)durationUs {
    if (!self.videoLayer || !pixelBuffer) {
        return;
    }
    
    if (self.videoLayer.status == AVQueuedSampleBufferRenderingStatusFailed) {
        MP_LOG(@"[VLAYER] Video layer status is Failed, flush the layer");
        [self flush];
    }

    CMTime presentationTime = CMTimeMake(ptsUs, 1000000);
    CMTime duration = CMTimeMake(durationUs > 0 ? durationUs : 0, 1000000);

    CMSampleTimingInfo timingInfo = {
        .presentationTimeStamp = presentationTime,
        .duration = duration,
        .decodeTimeStamp = kCMTimeInvalid
    };

    CMVideoFormatDescriptionRef formatDesc = NULL;
    OSStatus status = CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault,
                                                                   pixelBuffer,
                                                                   &formatDesc);
    if (status != noErr || !formatDesc) {
        return;
    }

    CMSampleBufferRef sampleBuffer = NULL;
    status = CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault,
                                                pixelBuffer,
                                                true,
                                                NULL,
                                                NULL,
                                                formatDesc,
                                                &timingInfo,
                                                &sampleBuffer);
    CFRelease(formatDesc);

    if (status == noErr && sampleBuffer) {
        if ([self.videoLayer isReadyForMoreMediaData]) {
            [self.videoLayer enqueueSampleBuffer:sampleBuffer];
        }
        CFRelease(sampleBuffer);
    }
}

@end
