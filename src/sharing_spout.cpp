#include "video_sharing.hpp"
#include "../vendor/spout/gl/Spout.h"

namespace video::sharing {
namespace {

struct SpoutOutput final : Sender {
	Spout api;
	std::string actual;

	explicit SpoutOutput(const std::string& name) { api.SetSenderName(name.c_str()); }
	~SpoutOutput() override { api.ReleaseSender(); }

	bool publish(Texture t, bool flip) override {
		if (!api.SendTexture(t.id, GL_TEXTURE_2D, t.width, t.height, !flip))
			return false;
		actual = api.GetName();
		return true;
	}
	std::string name() const override { return actual; }
};

struct SpoutInput final : Receiver {
	Spout api;
	std::string actual;
	unsigned target = 0;

	explicit SpoutInput(const std::string& name) {
		api.SetReceiverName(name.empty() ? nullptr : name.c_str());
	}
	~SpoutInput() override { api.ReleaseReceiver(); }

	Result receive(const Allocate& allocate, bool flip) override {
		// IsUpdated consumes a handle change. Allocate before requesting pixels.
		for (int attempt = 0; attempt < 2; ++attempt) {
			bool ok = api.ReceiveTexture(target, GL_TEXTURE_2D, !flip);
			if (api.IsUpdated()) {
				target = allocate(api.GetSenderWidth(), api.GetSenderHeight());
				if (!target)
					return Result::UnsupportedSize;
				continue;
			}
			if (ok && target && api.IsConnected()) {
				actual = api.GetSenderName();
				return Result::Ready;
			}
			break;
		}
		return Result::Waiting;
	}
	std::string name() const override { return actual; }
};

} // namespace

const char* protocol() { return "SPOUT"; }

std::vector<std::string> sources() {
	Spout api;
	std::vector<std::string> result;
	const int count = api.GetSenderCount();
	for (int i = 0; i < count; ++i) {
		char name[256]{};
		if (api.GetSender(i, name, sizeof(name)))
			result.emplace_back(name);
	}
	return result;
}

std::unique_ptr<Sender> makeSender(const std::string& name) {
	return std::make_unique<SpoutOutput>(name);
}

std::unique_ptr<Receiver> makeReceiver(const std::string& name) {
	return std::make_unique<SpoutInput>(name);
}

} // namespace video::sharing
