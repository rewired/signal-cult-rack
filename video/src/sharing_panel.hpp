#pragma once
#include "video_sharing.hpp"

#if !defined(_WIN32) && !defined(SC_SYPHON) && !defined(SC_PIPEWIRE)
// Preserve patch model IDs and settings on builds without a transport.
namespace video::sharing {
const char* protocol() { return "Video"; }
std::vector<std::string> sources() { return {}; }
std::unique_ptr<Sender> makeSender(const std::string&) { return {}; }
std::unique_ptr<Receiver> makeReceiver(const std::string&) { return {}; }
}
#endif

namespace video {

template<bool sending>
struct SharingModule : StyledModule {
	std::string name = sending ? "Signal Cult" : "";
	bool flip = false;

	SharingModule() {
		config(0, sending, !sending, 0);
		if (sending) configInput(0, "Video");
		else configOutput(0, "Video");
	}

	json_t* dataToJson() override {
		auto* root = StyledModule::dataToJson();
		json_object_set_new(root, "sender", json_string(name.c_str()));
		json_object_set_new(root, "flip", json_boolean(flip));
		return root;
	}
	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		auto* value = json_string_value(json_object_get(root, "sender"));
		if (value && (!sending || *value) && std::strlen(value) < 256)
			name = value;
		flip = json_is_true(json_object_get(root, "flip"));
	}
};

using VideoSend = SharingModule<true>;
using VideoReceive = SharingModule<false>;

template<bool sending>
struct SharingPanel : VideoNode {
	SharingModule<sending>* link;
	std::unique_ptr<sharing::Sender> sender;
	std::unique_ptr<sharing::Receiver> receiver;
	VideoProgram shader;
	std::string selection, connected, status = sending ? "Patch video IN" : "Waiting";
	Frame picture;

	SharingPanel(SharingModule<sending>* m)
	: VideoNode(m, 12, sending ? "Video Send" : "Video Receive"), link(m) {
		if (sending) {
			inputSection(1);
			videoIn(0);
		}
		else videoOut();
		auto title = std::string(sharing::protocol()) + (sending ? "  /  SENDER" : "  /  SOURCE");
		controlBank(inset, 156, 0, title.c_str());
		auto* choice = new Choice;
		choice->box = math::Rect(Vec(inset, bodyTop), Vec(156, choiceHeight));
		choice->label = [this]() -> std::string {
			if (!link) return sending ? "Signal Cult" : "Active sender";
			return link->name.empty() ? "Active sender" : link->name;
		};
		choice->open = [this] { if (link) selectSource(); };
		addChild(choice);
		addChild(new Section({Vec(inset, 96), Vec(156, 158)}, Section::Glass));
		auto* preview = new Preview;
		preview->box = math::Rect(Vec(16, 100), Vec(148, 83));
		preview->source = [this](const RenderContext&) { return picture; };
		addChild(preview);
	}

	void selectSource() {
		auto* menu = createMenu();
		if (sending) {
			auto* label = createMenuLabel("Sender name Â· Enter to apply");
			menu->addChild(label);
			auto* field = new DimensionField;
			field->box.size = Vec(220, 22);
			field->setText(link->name);
			field->apply = [=] {
				auto name = string::trim(field->text);
				if (name.empty() || name.size() > 255) {
					label->text = "Enter 1â€“255 bytes";
					return false;
				}
				link->name = name;
				return true;
			};
			menu->addChild(field);
			field->selectAll();
			APP->event->setSelectedWidget(field);
			return;
		}
		auto option = [this, menu](std::string name) {
			menu->addChild(createCheckMenuItem(name.empty() ? "Active sender" : name, "",
				[this,name] { return link->name == name; }, [this,name] { link->name = name; }));
		};
		option("");
		auto names = sharing::sources();
		for (const auto& name : names) option(name);
		if (names.empty()) menu->addChild(createMenuLabel("No senders found"));
	}

	void appendContextMenu(ui::Menu* menu) override {
		VideoNode::appendContextMenu(menu);
		menu->addChild(createCheckMenuItem("Flip vertically", "",
			[this] { return link->flip; }, [this] { link->flip = !link->flip; }));
	}

	void disconnect() {
		sender.reset();
		receiver.reset();
		connected.clear();
		picture = {};
	}

	static std::string streamStatus(const char* action, const char* mode) {
		if (!*mode) return action;
		if (std::strcmp(mode, "SHM") && std::strcmp(mode, "DMA-BUF")) return mode;
		return std::string(action) + " " + mode;
	}

	void updateStream() {
		if (link->isBypassed() || selection != link->name) disconnect();
#if !defined(_WIN32) && !defined(SC_SYPHON) && !defined(SC_PIPEWIRE)
		status = "Sharing unavailable";
		return;
#endif
		if (link->isBypassed()) { status = "Bypassed"; return; }
		Frame source;
		if (sending) {
			if (!shader.initialize()) { status = "Shader error"; disconnect(); return; }
			source = readVideo(getInput(0), RenderContext(shader, APP->window->getFrameTime()));
			if (!source.texture.id) {
				disconnect();
				status = source.error ? source.error : "Patch video IN";
				return;
			}
		}
		selection = link->name;
		glActiveTexture(GL_TEXTURE0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		if constexpr (sending) {
			if (!sender) sender = sharing::makeSender(selection);
			const auto& t = source.texture;
			if (!sender || !sender->publish({t.id, t.size.width, t.size.height}, link->flip)) {
				status = "Send failed";
				disconnect();
				return;
			}
			picture = source;
			connected = sender->name();
			status = streamStatus("Sending", sender->mode());
		}
		else {
			picture = {};
			connected.clear();
			if (!receiver) receiver = sharing::makeReceiver(selection);
			if (!receiver) { status = "Receive failed"; return; }
			auto& target = targets[0];
			auto allocate = [&](int width, int height) -> unsigned {
				bool ok = target.resize({width, height}, GL_RGBA16F);
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
				return ok ? target.texture.id : 0;
			};
			switch (receiver->receive(allocate, link->flip)) {
				case sharing::Result::Ready:
					picture = {target.texture};
					connected = receiver->name();
					status = streamStatus("Receiving", receiver->mode());
					break;
				case sharing::Result::Waiting:
					status = *receiver->mode() ? receiver->mode() : "Waiting for sender";
					break;
				case sharing::Result::UnsupportedSize:
					status = "Unsupported size";
					break;
				case sharing::Result::Failed:
					status = "Receive failed";
					disconnect();
					break;
			}
		}
	}

	// Rack steps even off-screen widgets. Keep GPU work off the audio thread.
	void step() override {
		VideoNode::step();
		if (link && glfwGetCurrentContext()) {
			ScopedGlState state;
			updateStream();
		}
	}
	Frame renderNode(const RenderContext&, int) override { return picture; }

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto* vg = args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg, 16, 184, 148, 69);
		auto line = [&](int row, const std::string& value) {
			drawText(vg, Vec(90, 197 + row * 20), value, 11, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
		};
		line(0, status);
		line(1, connected);
		if (picture.texture.id) line(2, sizeLabel(picture.texture.size));
		nvgRestore(vg);
	}
	void onContextDestroy(const ContextDestroyEvent& event) override {
		disconnect();
		shader.release();
		VideoNode::onContextDestroy(event);
	}
	~SharingPanel() override { disconnect(); }
};

} // namespace video
