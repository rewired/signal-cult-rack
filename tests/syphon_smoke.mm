#import <Cocoa/Cocoa.h>
#import <IOSurface/IOSurface.h>
#import <OpenGL/CGLIOSurface.h>
#import <OpenGL/gl.h>
#include <unistd.h>
#import <OpenGL/glext.h>
#include "../src/video_sharing.hpp"
#include <algorithm>
#include <cstdio>
#include <vector>

// Virtual Macs may expose a software renderer with IOSurface support.
// Check the same texture binding Syphon uses before testing discovery.
static bool canImportSurface() {
	NSDictionary* props = @{
		(__bridge NSString*)kIOSurfaceWidth: @128,
		(__bridge NSString*)kIOSurfaceHeight: @96,
		(__bridge NSString*)kIOSurfaceBytesPerElement: @4,
		(__bridge NSString*)kIOSurfacePixelFormat: @(0x42475241)
	};
	IOSurfaceRef surface = IOSurfaceCreate((__bridge CFDictionaryRef)props);
	if (!surface) return false;
	GLuint tex = 0;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex);
	auto error = CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE_ARB,
		GL_RGBA8, 128, 96, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, surface, 0);
	glDeleteTextures(1, &tex);
	CFRelease(surface);
	if (error != kCGLNoError) fprintf(stderr, "IOSurface import failed: %s\n", CGLErrorString(error));
	return error == kCGLNoError;
}

// Run in a logged-in macOS graphics session.
int main() {
	@autoreleasepool {
		alarm(90);
		[NSApplication sharedApplication];
		NSOpenGLPixelFormatAttribute attrs[] = {NSOpenGLPFAAccelerated, NSOpenGLPFAColorSize, 24, 0};
		NSOpenGLPixelFormat* pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
		if (!pf) pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs + 1];
		if (!pf) return 2;
		NSOpenGLContext* ctx = [[NSOpenGLContext alloc] initWithFormat:pf shareContext:nil];
		if (!ctx) return 3;
		[ctx makeCurrentContext];
		fprintf(stderr, "Syphon test renderer: %s\n", glGetString(GL_RENDERER));
		if (!canImportSurface()) return 2;
		using namespace video::sharing;
		std::string name = "Signal Cult QA " + std::to_string([NSProcessInfo processInfo].processIdentifier);
		auto sender = makeSender(name);
		auto receiver = makeReceiver(name);
		if (!sender || !receiver) return 4;
		GLuint ids[2]{};
		glGenTextures(2, ids);
		for (GLuint id : ids) {
			glBindTexture(GL_TEXTURE_2D, id);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		}
		int lastW = 0, lastH = 0;
		auto allocate = [&](int w, int h) -> unsigned {
			if (lastW != w || lastH != h) {
				glBindTexture(GL_TEXTURE_2D, ids[1]);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F_ARB, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
				lastW = w;
				lastH = h;
			}
			return ids[1];
		};
		for (int stage = 0; stage < 5; ++stage) {
			if (stage == 4) {
				sender.reset();
				bool waiting = false;
				for (int n = 0; n < 250 && !waiting; ++n) {
					[[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
					waiting = receiver->receive(allocate, false) == Result::Waiting;
				}
				if (!waiting) return 8;
				sender = makeSender(name);
				if (!sender) return 9;
			}
			int w = stage ? 256 : 128, h = 96;
			std::vector<unsigned char> data(w*h*4), result(data.size());
			for (int i = 0; i < w*h; ++i) {
				data[i*4] = i%w;
				data[i*4+1] = i/w;
				data[i*4+2] = 45 + 40*stage;
				data[i*4+3] = 255;
			}
			glBindTexture(GL_TEXTURE_2D, ids[0]);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F_ARB, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
			bool match = false;
			for (int frame = 0; frame < 250 && !match; ++frame) {
				@autoreleasepool {
					if (!sender->publish({ids[0], w, h}, stage == 3)) return 5;
					glFlush();
					[[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
					if (receiver->receive(allocate, stage == 2) != Result::Ready) continue;
					if (lastW != w || lastH != h || receiver->name() != name) continue;
					glBindTexture(GL_TEXTURE_2D, ids[1]);
					glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
					match = true;
					for (int y = 0; y < h; ++y) {
						auto row = data.begin()+4*w*y;
						match &= std::equal(row, row+4*w, result.begin()+4*w*((stage == 2 || stage == 3) ? h-1-y : y));
					}
				}
			}
			if (!match) { fprintf(stderr, "Syphon stage %d failed\n", stage); return 6; }
		}
		auto names = sources();
		if (std::find(names.begin(), names.end(), name) == names.end()) return 7;
		receiver.reset();
		sender.reset();
		glDeleteTextures(2, ids);
		[NSOpenGLContext clearCurrentContext];
		puts("Syphon discovery, RGBA, resize, reconnect and both flip controls passed");
	}
}
