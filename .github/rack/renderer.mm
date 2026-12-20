// CI only. Hosted Macs can lack accelerated NSOpenGL pixel formats.
// Keep the original format if supported, then try Apple's software renderer.
#import <AppKit/AppKit.h>
#import <OpenGL/CGLRenderers.h>
#import <objc/runtime.h>

@implementation NSOpenGLPixelFormat (RackTest)
- (id)scInitWithAttributes:(const NSOpenGLPixelFormatAttribute*)attrs {
    // Test the requested attributes on a separate instance. An unsuccessful
    // initializer releases its receiver, so it cannot be retried on self.
    id test = [[NSOpenGLPixelFormat alloc] scInitWithAttributes:attrs];
    if (test) {
        [test release];
        return [self scInitWithAttributes:attrs];
    }
    const NSOpenGLPixelFormatAttribute software[] = {
        NSOpenGLPFARendererID, kCGLRendererGenericFloatID,
        NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24,
        NSOpenGLPFAAlphaSize, 8, NSOpenGLPFAStencilSize, 8, 0
    };
    fprintf(stderr, "CI: requesting Apple software OpenGL renderer\n");
    return [self scInitWithAttributes:software];
}
@end

void toggleSoftwareFallback() {
    Class cls = [NSOpenGLPixelFormat class];
    method_exchangeImplementations(class_getInstanceMethod(cls, @selector(initWithAttributes:)),
                                   class_getInstanceMethod(cls, @selector(scInitWithAttributes:)));
}
