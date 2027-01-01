#pragma once
#include "digital_cables.hpp"
#include "project_storage.hpp"

namespace video {

struct FormatMasterPanel : Panel {
	std::shared_ptr<DigitalCableLayer::Owner> cableOwner;

	void step() override {
		Panel::step();
#ifdef SC_PERF_TEST
		extern void runPerformanceTests();
		if(module && glfwGetCurrentContext())runPerformanceTests();
#endif
		if (module) projectStorage().refresh();
		auto* master = static_cast<FormatMaster*>(module);
		if (!master || master->cableStyle.load() == FormatMaster::Native || master->isBypassed()
				|| master->id < 0 || currentProjectFormat().master != master->id) {
			cableOwner.reset();
			return;
		}
		if (!cableOwner) {
			auto* rack = APP->scene->rack;
			cableOwner = std::make_shared<DigitalCableLayer::Owner>();
			rack->addChildAbove(new DigitalCableLayer(cableOwner), rack->getCableContainer());
		}
		cableOwner->spiral = master->cableStyle.load() == FormatMaster::Spiral;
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
			[master]{if(master) parameterMenu(master,M::MEDIA_FIT,mediaFits);})->symbol("fit_screen");
		auto* project = selectionButton(*this, Vec(inset+22, 49), Vec(width-22, choiceHeight), [master] {
			return std::string(master && projectStorage().ready ? "Project folder" : "Set project folder…");
		}, [this] {
			if (!module) return;
			if (!projectStorage().ready) projectStorage().choose();
			else projectMenu(createMenu());
		});
		project->symbol("folder_open");
		project->showMenu = [master] { return master && projectStorage().ready; };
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
			const int64_t recId = panel->recorder->id;
			menu->addChild(createMenuItem("Select take…", label, [dirs, recId] {
				auto* filters = osdialog_filters_parse("Signal Cult Take:sctake");
				char* file = osdialog_file(OSDIALOG_OPEN, dirs.takes.u8string().c_str(), nullptr, filters);
				osdialog_filters_free(filters);
				if (!file) return;
				std::string chosen(file);
				std::free(file);
				auto* widget = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(recId) : nullptr;
				auto* target = dynamic_cast<RecorderPanel*>(widget);
				if (!target || !target->recorder) return;
				target->recorder->lastTake = std::move(chosen);
				target->takeProject = dirs.project.u8string();
				target->selectedRate = performance::takeRate(std::filesystem::u8path(target->recorder->lastTake));
				target->prompt = target->selectedRate.numerator ? "Take selected" : "Check take file";
			}));
			if (panel->takeProject == dirs.project.u8string())
				menu->addChild(createMenuLabel(system::getFilename(panel->recorder->lastTake)));
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		if (module) projectMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		if (auto* master = static_cast<FormatMaster*>(module)) {
			const int64_t id = master->id;
			menu->addChild(createCheckMenuItem("Show render on connected monitors", "",
				[id] { auto* m = sc::findModule<FormatMaster>(id); return m && m->outputSettings().monitor; },
				[id] {
					if (auto* m = sc::findModule<FormatMaster>(id))
						m->getParamQuantity(FormatMaster::SHOW_RENDER)->setValue(!m->outputSettings().monitor);
				}));
			menu->addChild(createSubmenuItem("Video cable appearance", "", [id](ui::Menu* list) {
				auto choice = [list, id](const char* label, int style) {
					list->addChild(createCheckMenuItem(label, "", [id, style] {
						auto* m = sc::findModule<FormatMaster>(id);
						return m && m->cableStyle.load() == style;
					}, [id, style] {
						if (auto* m = sc::findModule<FormatMaster>(id)) {
							int before = m->cableStyle.exchange(style);
							if (before != style)
								sc::pushPropertyAction<FormatMaster, int>(m, "change video cable appearance", before, style,
									[](FormatMaster* fm, int v) { fm->cableStyle.store(v); });
						}
					}));
				};
				choice("Native Rack", FormatMaster::Native);
				choice("Signal markers", FormatMaster::Markers);
				choice("Digital spiral", FormatMaster::Spiral);
			}));
			menu->addChild(createCheckMenuItem("Half-size live canvas", "",
				[id] { auto* m = sc::findModule<FormatMaster>(id); return m && m->halfPreview; },
				[id] {
					if (auto* m = sc::findModule<FormatMaster>(id))
						m->halfPreview = !m->halfPreview;
				}));
		}
		menu->addChild(createCheckMenuItem("Specialize Preview, Blend and Grade", "",
			[]{return specialize;},[]{specialize=!specialize;}));
		menu->addChild(createCheckMenuItem("Paired FM scan", "",
			[]{return pairedScan;},[]{pairedScan=!pairedScan;}));
		menu->addChild(createCheckMenuItem("GPU profiling", "",[]{return profileGpu;},[]{profileGpu=!profileGpu;frameStats={};}));
		if(!profileGpu)return;
		auto snapshot=frameStats.intervals;
		auto n=std::min(snapshot.size(),frameStats.count);
		if(n){
			std::sort(snapshot.begin(),snapshot.begin()+n);
			double mean=0;
			for(size_t i=0;i<n;++i)mean+=snapshot[i]/n;
			menu->addChild(createMenuLabel(string::f("Live graph %.1f fps · %.2f ms mean",1000./mean,mean)));
			menu->addChild(createMenuLabel(string::f("Frame p95 %.2f · p99 %.2f ms",snapshot[(95*n-1)/100],snapshot[(99*n-1)/100])));
		}
		menu->addChild(createMenuLabel(string::f("CPU %.2f ms · %d node renders · %d shader passes",frameStats.previousCpu,int(frameStats.previousNodes),int(frameStats.previousPasses))));
		menu->addChild(createMenuLabel(string::f("Targets %.1f MiB · %d allocations",stats.bytes/1048576.,int(stats.allocations))));
		menu->addChild(createMenuLabel(string::f("Shader links %d · %.1f ms",int(stats.links),stats.linkMs)));
		menu->addChild(createMenuLabel(string::f("Readbacks %d · %.1f ms CPU copy",int(stats.reads),stats.readMs)));
		menu->addChild(createMenuLabel(string::f("Decode · %llu mapped · %llu pooled · %llu misses",
			(unsigned long long)decoderMapped.load(),(unsigned long long)decoderHits.load(),(unsigned long long)decoderMisses.load())));
		menu->addChild(createMenuLabel(string::f("Reused static passes %d",int(stats.reused))));
		for(auto* w:APP->scene->rack->getModules()){
			if(auto* panel=dynamic_cast<MediaPanel*>(w)){
				auto& m=panel->renderer.meter;
				auto frame=panel->renderer.uploaded;
				const char* path=!frame?"idle":frame->format==MediaPixels::P010?"P010":frame->planar()?"420":"RGB";
				menu->addChild(createMenuLabel(string::f("Media #%lld %s · %.1f decoded · %.1f uploaded fps",
					(long long)panel->module->id,path,m.decodedFps,m.uploadFps)));
				menu->addChild(createMenuLabel(string::f("Skipped %.1f/s · pipe %.2f ms/frame",m.skipRate,m.readMs)));
			}
			auto* rec=dynamic_cast<RecorderPanel*>(w);
			if(!rec || !rec->exporting)continue;
			auto& job=*rec->exporting;
			auto elapsed=millisSince(job.start);
			menu->addChild(createMenuLabel(string::f("Export %.1f fps · %d / 3 queued",elapsed>0?1000.*job.frame/elapsed:0.,job.queue.depth())));
		}
		menu->addChild(createMenuLabel("GPU ms · self / including inputs · targets"));
		for(auto* w:APP->scene->rack->getModules()){
			auto* node=dynamic_cast<VideoNode*>(w);
			if(!node||node->meter.ms<0||APP->window->getFrameTime()-node->meter.last>1.)continue;
			menu->addChild(createMenuLabel(node->module->model->name+string::f("   %.2f / %.2f · %.1f MiB",node->meter.self,node->meter.ms,node->targetBytes/1048576.)));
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
