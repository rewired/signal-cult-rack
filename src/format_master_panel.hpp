#pragma once
#include "digital_cables.hpp"
#include "project_storage.hpp"

namespace video {

struct FormatMasterPanel : Panel {
	std::shared_ptr<DigitalCableLayer::Owner> cableOwner;

	void step() override {
		Panel::step();
		if (module) projectStorage().refresh();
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
		using M=FormatMaster;
		auto out=[master]{return master?master->outputSettings():ExportSettings{};};
		addChild(new Caption(Vec(135,85),"PREVIEW"));
		selectionButton(*this,{12,94},{147,24},[master]{
			auto size=master?master->resolution():presets[0].size;
			return string::f("%d × %d",size.width,size.height);
		},[master]{if(master) openResolutions(master);});
		selectionButton(*this,{165,94},{93,24},[master]{
			return projectRateLabels[master?master->rateIndex():defaultProjectRate];
		},[master]{if(master) parameterMenu(master,M::RATE,projectRateLabels);});
		addChild(new Caption(Vec(135,130),"OUTPUT"));
		selectionButton(*this,{12,139},{147,24},[out]{return out().size==2?"4K UHD":"1080p";},
			[master]{if(master) parameterMenu(master,M::OUTPUT_SIZE,{"1080p","4K UHD"});});
		selectionButton(*this,{165,139},{93,24},[out]{return RecorderPanel::fpsNumber(out().rate)+" fps";},
			[master]{if(master) parameterMenu(master,M::OUTPUT_RATE,projectRateLabels);});
		selectionButton(*this,{12,168},{174,24},[out]{return ExportSettings::codecs[out().codec];},
			[master]{if(master) parameterMenu(master,M::CODEC,ExportSettings::codecs);});
		selectionButton(*this,{192,168},{66,24},[out]{return std::to_string(out().displayBits())+" bit";},
			[master,out]{if(master && !out().fixed()) parameterMenu(master,M::DEPTH,{"10 bit","12 bit"});});
		selectionButton(*this,{12,197},{147,24},[out]{return out().automatic?"Save and render":"Save take only";},
			[master]{if(master) parameterMenu(master,M::AUTO_RENDER,{"Save take only","Save and render"});});
		selectionButton(*this,{165,197},{93,24},[out]{return out().gate?"RUN gate":"Manual";},
			[master]{if(master) parameterMenu(master,M::GATE,{"Manual / trigger","Arm for RUN gate"});});
		selectionButton(*this,{12,226},{246,24},[master]{return "Media · "+mediaFits[master?master->fitIndex():0];},
			[master]{if(master) parameterMenu(master,M::MEDIA_FIT,mediaFits);});
		selectionButton(*this, Vec(inset+22, 49), Vec(width-22, choiceHeight), [master] {
			return std::string(master && projectStorage().ready ? "Project folder" : "Set project folder…");
		}, [this] {
			if (!module) return;
			if (!projectStorage().ready) projectStorage().choose();
			else projectMenu(createMenu());
		});
		addChild(new Section({Vec(inset, lowerChoiceY), Vec(width, 24.f)}, Section::Glass));
		inputSection(2);
		signalIn(FormatMaster::CLOCK, 0, "CLOCK");
		signalIn(FormatMaster::RESET, 1, "RESET");
	}

	void projectMenu(ui::Menu* menu) {
		auto& storage = projectStorage();
		auto dirs = storage.layout();
		menu->addChild(createMenuLabel(storage.root.empty() ? "No project folder" : dirs.project.u8string()));
		menu->addChild(createMenuItem("Set project folder…", "", [] { projectStorage().choose(); }));
		if (!storage.ready) return;
		menu->addChild(createMenuItem("Open project folder", "", [dirs] { system::openDirectory(dirs.project.u8string()); }));
		int index = 0;
		for (auto* widget : APP->scene->rack->getModules()) {
			auto* panel = dynamic_cast<RecorderPanel*>(widget);
			if (!panel || !panel->recorder) continue;
			auto label = "Recorder " + std::to_string(++index);
			if (panel->offlineBusy()) continue;
			menu->addChild(createMenuItem("Select take…", label, [dirs,panel] {
				auto* filters = osdialog_filters_parse("Signal Cult Take:sctake");
				char* file = osdialog_file(OSDIALOG_OPEN, dirs.takes.u8string().c_str(), nullptr, filters);
				osdialog_filters_free(filters);
				if (!file) return;
				panel->recorder->lastTake = file;
				std::free(file);
				panel->takeProject = dirs.project.u8string();
				panel->selectedRate = performance::takeRate(std::filesystem::u8path(panel->recorder->lastTake));
				panel->prompt = panel->selectedRate.numerator ? "Take selected" : "Check take file";
			}));
			if (panel->takeProject == dirs.project.u8string())
				menu->addChild(createMenuLabel(system::getFilename(panel->recorder->lastTake)));
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		if (module) projectMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		auto* master = static_cast<FormatMaster*>(module);
		if (master)
			menu->addChild(createCheckMenuItem("Show render on connected monitors","",
				[master]{return master->outputSettings().monitor;},
				[master]{master->getParamQuantity(FormatMaster::SHOW_RENDER)->setValue(!master->outputSettings().monitor);}));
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

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		auto* vg = args.vg;
		nvgBeginPath(vg);
		nvgCircle(vg, inset+9.f, 61.f, 5.f);
		nvgFillColor(vg, module && projectStorage().ready ? nvgRGB(31,215,101) : nvgRGB(244,49,65));
		nvgFill(vg);
		nvgStrokeWidth(vg, 1.5f);
		nvgStrokeColor(vg, nvgRGB(50,50,50));
		nvgStroke(vg);
		const auto format = currentProjectFormat();
		const char* status = !module ? "Project format and video clock"
			: module->isBypassed() ? "Format Master bypassed"
			: format.master == module->id ? "Active in this patch" : "Another Format Master is active";
		drawText(args.vg, Vec(box.size.x / 2.f, lowerChoiceY + 12.f), status, 11.f, NVG_ALIGN_CENTER,
			brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video
