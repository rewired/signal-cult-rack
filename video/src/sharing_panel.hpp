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
struct SharingState : EvaluationState {
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return sending && port == 0; }
	std::unique_ptr<sharing::Sender> sender;
	std::unique_ptr<sharing::Receiver> receiver;
	VideoProgram shader;
	std::string selection, connected, status = sending ? "Patch video IN" : "Waiting";
	Frame picture;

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

	void updateStream(SharingModule<sending>* link, double time) {
		if (link->isBypassed() || selection != link->name) disconnect();
#if !defined(_WIN32) && !defined(SC_SYPHON) && !defined(SC_PIPEWIRE)
		status = "Sharing unavailable";
		return;
#endif
		if (link->isBypassed()) { status = "Bypassed"; return; }
		Frame source;
		if (sending) {
			if (!shader.initialize()) { status = "Shader error"; disconnect(); return; }
			source = readVideo(GraphInput{link->graphId(), 0}, RenderContext(shader, time));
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

	Frame renderNode(const RenderContext& context, int) override {
		if (context.offline) return {{}, "Video Receive needs a live sender"};
		return picture;
	}
	void releaseState() override {
		disconnect();
		shader.release();
	}
	~SharingState() override { disconnect(); }
};

#if defined(ARCH_MAC) && !defined(SC_SYPHON)
struct SyphonManualButton : ui::Button {
	bool sending;
	explicit SyphonManualButton(bool send) : sending(send) {}

	void onAction(const ActionEvent&) override {
		system::openBrowser(sending
			? "https://docs.signal-cult.works/video/#VideoSend"
			: "https://docs.signal-cult.works/video/#VideoReceive");
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const float x = box.size.x / 2.f;
		nvgBeginPath(vg);
		nvgCircle(vg, x, 48, 17);
		nvgFillColor(vg, brandRed());
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x - 11, 45, 22, 6, 1);
		nvgFillColor(vg, rgb(0xffffff));
		nvgFill(vg);
		drawText(vg, Vec(x, 84), "Syphon off", 12, NVG_ALIGN_CENTER, rgb(0xffffff));
		drawText(vg, Vec(x, 110), "Open manual", 11, NVG_ALIGN_CENTER, brandRed(true));
		nvgBeginPath(vg);
		nvgRect(vg, x - 34, 118, 68, 1);
		nvgFillColor(vg, brandRed(true));
		nvgFill(vg);
	}
};
#endif

template<bool sending>
struct SharingPanel : EvaluationPanel<VideoNode, SharingState<sending>> {
	using Adapter = EvaluationPanel<VideoNode, SharingState<sending>>;
	SharingModule<sending>* link;
	SharingPanel(SharingModule<sending>* m)
	: Adapter(m, 12, sending ? "Video Send" : "Video Receive"), link(m) {
		if (sending) {
			this->inputSection(1);
			this->videoIn(0);
		}
		else this->videoOut();
		auto title = std::string(sharing::protocol()) + (sending ? "  /  SENDER" : "  /  SOURCE");
		this->controlBank(this->inset, 156, 0, title.c_str());
		auto* choice = new Choice;
		choice->box = math::Rect(Vec(this->inset, this->bodyTop), Vec(156, this->choiceHeight));
		choice->label = [this]() -> std::string {
			if (!link) return sending ? "Signal Cult" : "Active sender";
			return link->name.empty() ? "Active sender" : link->name;
		};
		choice->open = [this] { if (link) selectSource(); };
		if (sending) {
			choice->symbol("edit");
			choice->menuIndicator = false;
		}
		this->addChild(choice);
		this->addChild(new Section({Vec(this->inset, 96), Vec(156, 158)}, Section::Glass));
#if defined(ARCH_MAC) && !defined(SC_SYPHON)
		auto* help = new SyphonManualButton(sending);
		help->box = math::Rect(Vec(this->inset, 96), Vec(156, 158));
		this->addChild(help);
#else
		auto* preview = new Preview;
		preview->box = math::Rect(Vec(16, 100), Vec(148, 83));
		preview->source = [this](const RenderContext&) { return this->renderer.picture; };
		this->addChild(preview);
#endif
	}

	void selectSource() {
		auto* menu = createMenu();
		if (sending) {
			auto* label = createMenuLabel("Sender name · Enter to apply");
			menu->addChild(label);
			auto* field = new DimensionField;
			field->box.size = Vec(220, 22);
			field->setText(link->name);
			const int64_t id = link->id;
			field->apply = [id, field, label] {
				auto* target = sc::findModule<SharingModule<sending>>(id);
				if (!target)
					return true;
				auto name = string::trim(field->text);
				if (name.empty() || name.size() > 255) {
					label->text = "Enter 1–255 bytes";
					return false;
				}
				target->name = name;
				return true;
			};
			menu->addChild(field);
			field->selectAll();
			APP->event->setSelectedWidget(field);
			return;
		}
		const int64_t id = link->id;
		auto option = [id, menu](std::string name) {
			menu->addChild(createCheckMenuItem(name.empty() ? "Active sender" : name, "",
				[id, name] {
					auto* target = sc::findModule<SharingModule<sending>>(id);
					return target && target->name == name;
				},
				[id, name] {
					if (auto* target = sc::findModule<SharingModule<sending>>(id))
						target->name = name;
				}));
		};
		option("");
		auto names = sharing::sources();
		for (const auto& name : names) option(name);
		if (names.empty()) menu->addChild(createMenuLabel("No senders found"));
	}

	void appendContextMenu(ui::Menu* menu) override {
		VideoNode::appendContextMenu(menu);
		if (!link)
			return;
		const int64_t id = link->id;
		menu->addChild(createCheckMenuItem("Flip vertically", "",
			[id] {
				auto* target = sc::findModule<SharingModule<sending>>(id);
				return target && target->flip;
			},
			[id] {
				if (auto* target = sc::findModule<SharingModule<sending>>(id))
					target->flip = !target->flip;
			}));
	}

#if !defined(ARCH_MAC) || defined(SC_SYPHON)
	// Rack steps even off-screen widgets. Keep GPU work off the audio thread.
	void step() override {
		VideoNode::step();
		if (link && glfwGetCurrentContext()) {
			ScopedGlState state;
			this->renderer.updateStream(link, APP->window->getFrameTime());
		}
	}
	void draw(const widget::Widget::DrawArgs& args) override {
		VideoNode::draw(args);
		auto* vg = args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg, 16, 184, 148, 69);
		auto line = [&](int row, const std::string& value) {
			drawText(vg, Vec(90, 197 + row * 20), value, 11, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
		};
		line(0, this->renderer.status);
		line(1, this->renderer.connected);
		if (this->renderer.picture.texture.id) line(2, sizeLabel(this->renderer.picture.texture.size));
		nvgRestore(vg);
	}
#endif
};

} // namespace video
