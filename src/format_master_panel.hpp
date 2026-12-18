#pragma once
#include "digital_cables.hpp"

namespace video {

struct FormatMasterPanel : Panel {
	std::shared_ptr<DigitalCableLayer::Owner> cableOwner;

	void step() override {
		Panel::step();
		auto* master = static_cast<FormatMaster*>(module);
		if (!master || !master->digitalCables.load() || master->isBypassed()
				|| master->id < 0 || currentProjectFormat().master != master->id) {
			cableOwner.reset();
			return;
		}
		if (!cableOwner) {
			auto* rack = APP->scene->rack;
			cableOwner = std::make_shared<DigitalCableLayer::Owner>();
			rack->addChildAbove(new DigitalCableLayer(cableOwner), rack->getCableContainer());
		}
	}

	explicit FormatMasterPanel(FormatMaster* master) : Panel(master, 18, "Format Master") {
		const float width = box.size.x - 2.f * inset;
		setting(0, width, "RESOLUTION", [master] {
			const int mode = master ? master->resolutionMode() : 0;
			const Size size = master ? master->resolution() : presets[0].size;
			return std::string(mode == freeMode ? "Free" : presets[mode].ratio) + "   " + sizeLabel(size);
		}, [master] { if (master) openResolutions(master); });
		setting(1, width, "FRAME RATE", [master] {
			return projectRateLabels[master ? master->rateIndex() : defaultProjectRate];
		}, [master] { if (master) parameterMenu(master, FormatMaster::RATE, projectRateLabels); });
		setting(2, width, "MEDIA SIZING", [master] {
			return mediaFits[master ? master->fitIndex() : 0];
		}, [master] { if (master) parameterMenu(master, FormatMaster::MEDIA_FIT, mediaFits); });
		addChild(new Section({Vec(inset, lowerChoiceY - 5.f), Vec(width, 24.f)}, Section::Glass));
		inputSection(2);
		signalIn(FormatMaster::CLOCK, 0, "CLOCK");
		signalIn(FormatMaster::RESET, 1, "RESET");
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		auto* master = static_cast<FormatMaster*>(module);
		if (master)
			menu->addChild(createCheckMenuItem("Digital video cables", "",
				[master] { return master->digitalCables.load(); },
				[master] { master->digitalCables.store(!master->digitalCables.load()); }));
		menu->addChild(createCheckMenuItem("GPU profiling", "",[]{return profileGpu;},[]{profileGpu=!profileGpu;}));
		if(!profileGpu)return;
		menu->addChild(createMenuLabel("GPU time including upstream work"));
		for(auto* w:APP->scene->rack->getModules()){
			auto* node=dynamic_cast<VideoNode*>(w);
			if(!node||node->meter.ms<0||APP->window->getFrameTime()-node->meter.last>1.)continue;
			menu->addChild(createMenuLabel(node->module->model->name+string::f("   %.2f ms",node->meter.ms)));
		}
	}

	void setting(int row, float width, const char* heading, std::function<std::string()> label, std::function<void()> action) {
		const float top = bodyTop + 64.f * row;
		addChild(new Caption(Vec(box.size.x / 2.f, top - 9.f), heading));
		selectionButton(*this, Vec(inset, top), Vec(width, choiceHeight), std::move(label), std::move(action));
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		const auto format = currentProjectFormat();
		const char* status = !module ? "Project format and video clock"
			: module->isBypassed() ? "Format Master bypassed"
			: format.master == module->id ? "Active in this patch" : "Another Format Master is active";
		drawText(args.vg, Vec(box.size.x / 2.f, lowerChoiceY + 7.f), status, 11.f, NVG_ALIGN_CENTER,
			brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video
