#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace video::sharing {

// UI thread with the render context current. The caller owns both GL_TEXTURE_2D
// textures and restores GL state. A receive target stays valid until the next
// allocation or disconnection. A published texture is borrowed for one call.
struct Texture {
	unsigned id;
	int width, height;
};
using Allocate = std::function<unsigned(int width, int height)>;
enum class Result { Ready, Waiting, UnsupportedSize, Failed };

struct Sender {
	virtual ~Sender() = default;
	virtual bool publish(Texture texture, bool flip) = 0;
	virtual std::string name() const = 0;
	virtual const char* mode() const { return ""; }
};
struct Receiver {
	virtual ~Receiver() = default;
	virtual Result receive(const Allocate& allocate, bool flip) = 0;
	virtual std::string name() const = 0;
	virtual const char* mode() const { return ""; }
};

const char* protocol();
std::vector<std::string> sources();
std::unique_ptr<Sender> makeSender(const std::string& name);
// An empty name follows the active sender.
std::unique_ptr<Receiver> makeReceiver(const std::string& name);

} // namespace video::sharing
