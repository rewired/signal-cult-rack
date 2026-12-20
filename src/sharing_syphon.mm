#include "video_sharing.hpp"

#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <OpenGL/glext.h>
#import <Syphon/Syphon.h>

#if !__has_feature(objc_arc)
#error Compile the Syphon adapter with -fobjc-arc
#endif

namespace video::sharing {
namespace {

std::string utf8(NSString* text) {
	const char* value = [text UTF8String];
	return value ? value : "";
}

NSString* label(NSDictionary* server) {
	NSString* name = server[SyphonServerDescriptionNameKey];
	return name.length ? name : server[SyphonServerDescriptionAppNameKey];
}

struct SyphonOutput final : Sender {
	SyphonOpenGLServer* server = nil;

	explicit SyphonOutput(const std::string& name) {
		@autoreleasepool {
			server = [[SyphonOpenGLServer alloc] initWithName:[NSString stringWithUTF8String:name.c_str()]
				context:CGLGetCurrentContext() options:nil];
		}
	}
	~SyphonOutput() override { @autoreleasepool { [server stop]; } }

	bool publish(Texture t, bool flip) override {
		if (!server || !t.id || t.width <= 0 || t.height <= 0 || server.context != CGLGetCurrentContext()) return false;
		@autoreleasepool {
			[server publishFrameTexture:t.id textureTarget:GL_TEXTURE_2D
				imageRegion:NSMakeRect(0, 0, t.width, t.height)
				textureDimensions:NSMakeSize(t.width, t.height) flipped:flip];
		}
		return true;
	}
	std::string name() const override {
		@autoreleasepool { return utf8(server.name); }
	}
};

// Syphon exposes a borrowed rectangle texture. Copy into the caller's
// normalized 2D texture while the SyphonOpenGLImage is alive, without CPU readback.
struct SyphonInput final : Receiver {
	SyphonOpenGLClient* client = nil;
	std::string requested, actual;
	GLuint fbos[2]{};

	explicit SyphonInput(const std::string& name) : requested(name) {}
	~SyphonInput() override {
		@autoreleasepool { [client stop]; }
		if (fbos[0]) glDeleteFramebuffersEXT(2, fbos);
	}
	std::string name() const override { return actual; }

	Result receive(const Allocate& allocate, bool flip) override {
		@autoreleasepool {
			CGLContextObj ctx = CGLGetCurrentContext();
			if (!ctx) return Result::Failed;
			if (!client.isValid) {
				[client stop];
				client = nil;
				actual.clear();
				for (NSDictionary* desc in [SyphonServerDirectory sharedDirectory].servers) {
					std::string candidate = utf8(label(desc));
					if (candidate.empty() || (!requested.empty() && candidate != requested)) continue;
					client = [[SyphonOpenGLClient alloc] initWithServerDescription:desc
						context:ctx options:nil newFrameHandler:nil];
					if (client.isValid) {
						actual = candidate;
						break;
					}
					[client stop];
					client = nil;
				}
			}
			if (!client) return Result::Waiting;
			if (client.context != ctx) return Result::Failed;
			__attribute__((objc_precise_lifetime)) SyphonOpenGLImage* frame = [client newFrameImage];
			if (!frame || !frame.textureName) return Result::Waiting;
			int w = int(frame.textureSize.width), h = int(frame.textureSize.height);
			GLuint dest = allocate(w, h);
			if (!dest) return Result::UnsupportedSize;
			if (!fbos[0]) glGenFramebuffersEXT(2, fbos);
			glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, fbos[0]);
			glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT,
				GL_TEXTURE_RECTANGLE_ARB, frame.textureName, 0);
			glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, fbos[1]);
			glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT,
				GL_TEXTURE_2D, dest, 0);
			bool ready = glCheckFramebufferStatusEXT(GL_READ_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT
				&& glCheckFramebufferStatusEXT(GL_DRAW_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
			if (ready) {
				glDisable(GL_SCISSOR_TEST);
				glBlitFramebufferEXT(0, 0, w, h, 0, flip ? h : 0, w, flip ? 0 : h,
					GL_COLOR_BUFFER_BIT, GL_NEAREST);
			}
			glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT,
				GL_TEXTURE_RECTANGLE_ARB, 0, 0);
			glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT,
				GL_TEXTURE_2D, 0, 0);
			glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
			return ready ? Result::Ready : Result::Failed;
		}
	}
};

} // namespace

const char* protocol() { return "Syphon"; }

std::vector<std::string> sources() {
	std::vector<std::string> result;
	@autoreleasepool {
		for (NSDictionary* desc in [SyphonServerDirectory sharedDirectory].servers) {
			auto name = utf8(label(desc));
			if (!name.empty()) result.push_back(name);
		}
	}
	return result;
}

std::unique_ptr<Sender> makeSender(const std::string& name) {
	if (!CGLGetCurrentContext()) return nullptr;
	return std::make_unique<SyphonOutput>(name);
}

std::unique_ptr<Receiver> makeReceiver(const std::string& name) {
	return std::make_unique<SyphonInput>(name);
}

} // namespace video::sharing
