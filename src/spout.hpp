#pragma once

// Keep Windows headers after the other Rack modules.
#include "../vendor/spout/SpoutLibrary.h"

namespace video {

struct SpoutRuntime {
	HMODULE library = nullptr;
	using Factory = SPOUTHANDLE (WINAPI*)();
	Factory create = nullptr;

	SpoutRuntime() {
		auto path = std::filesystem::u8path(asset::plugin(pluginInstance, "vendor/spout/SpoutLibrary.dll"));
		library = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (library)
			create = reinterpret_cast<Factory>(reinterpret_cast<void*>(GetProcAddress(library, "GetSpout")));
	}
	~SpoutRuntime() {
		if (library)
			FreeLibrary(library);
	}
};

template<bool sending>
struct SpoutModule : StyledModule {
	std::string name = sending ? "Signal Cult" : "";
	bool flip = false;

	SpoutModule() {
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

using VideoSend = SpoutModule<true>;
using VideoReceive = SpoutModule<false>;

template<bool sending>
struct SpoutPanel : VideoNode {
	SpoutModule<sending>* link;
	SPOUTHANDLE api = nullptr;
	VideoProgram shader;
	std::string selection, connected, status = sending ? "Patch video IN" : "Waiting";
	Frame picture;

	SpoutPanel(SpoutModule<sending>* m)
	: VideoNode(m, 12, sending ? "Video Send" : "Video Receive"), link(m) {
		if (sending) {
			inputSection(1);
			videoIn(0);
		}
		else videoOut();
		controlBank(inset, 156, 0, sending ? "SPOUT  /  SENDER" : "SPOUT  /  SOURCE");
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
			auto* label = createMenuLabel("Sender name · Enter to apply");
			menu->addChild(label);
			auto* field = new DimensionField;
			field->box.size = Vec(220, 22);
			field->setText(link->name);
			field->apply = [=] {
				auto name = string::trim(field->text);
				if (name.empty() || name.size() > 255) {
					label->text = "Enter 1–255 bytes";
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
		int count = api ? api->GetSenderCount() : 0;
		for (int i = 0; i < count; ++i) {
			char name[256]{};
			if (api->GetSender(i, name, sizeof(name))) option(name);
		}
		if (!count) menu->addChild(createMenuLabel("No senders found"));
	}

	void appendContextMenu(ui::Menu* menu) override {
		VideoNode::appendContextMenu(menu);
		menu->addChild(createCheckMenuItem("Flip vertically", "",
			[this] { return link->flip; }, [this] { link->flip = !link->flip; }));
	}

	void disconnect() {
		if (api) {
			if (sending) api->ReleaseSender();
			else api->ReleaseReceiver();
			api->Release();
			api = nullptr;
		}
		connected.clear();
		picture = {};
	}

	void updateStream() {
		if (link->isBypassed() || selection != link->name) disconnect();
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
		if (!api) {
			static SpoutRuntime runtime;
			api = runtime.create ? runtime.create() : nullptr;
			if (!api) { status = "Spout unavailable"; return; }
			selection = link->name;
			if (sending) api->SetSenderName(selection.c_str());
			else api->SetReceiverName(selection.empty() ? nullptr : selection.c_str());
		}
		glActiveTexture(GL_TEXTURE0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		if (sending) {
			auto t = source.texture;
			if (!api->SendTexture(t.id, GL_TEXTURE_2D, t.size.width, t.size.height, !link->flip)) {
				status = "Send failed";
				disconnect();
				return;
			}
			picture = source;
			connected = api->GetName();
			status = "Sending";
			return;
		}

		auto& target = targets[0];
		picture = {};
		connected.clear();
		status = "Waiting for sender";
		// Spout signals a new shared handle before copying any pixels.
		for (int attempt = 0; attempt < 2; ++attempt) {
			bool ok = api->ReceiveTexture(target.texture.id, GL_TEXTURE_2D, !link->flip);
			if (api->IsUpdated()) {
				Size size{int(api->GetSenderWidth()), int(api->GetSenderHeight())};
				if (!target.resize(size, GL_RGBA16F)) {
					status = "Unsupported size";
					disconnect();
					return;
				}
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
				continue;
			}
			if (ok && api->IsConnected() && target.texture.id) {
				picture = {target.texture};
				connected = api->GetSenderName();
				status = "Receiving";
			}
			break;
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
	~SpoutPanel() override { disconnect(); }
};

} // namespace video
