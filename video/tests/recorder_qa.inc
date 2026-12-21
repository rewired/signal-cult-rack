// Compiled only in the isolated integration-test plugin.
{
	static int phase=0;
	const auto fixture=asset::user("fixture.sctake");
	static double started=0.;
	if(phase<8 && std::getenv("SC_RECORDER_QA") && system::exists(fixture) && glfwGetCurrentContext()) {
		auto finish=[&](const std::string& result) {
			std::ofstream(std::filesystem::u8path(asset::user("recorder-result.txt"))) << result << std::endl;
			phase=8;
			APP->window->close();
		};
		if(phase==0) {
			auto* master=activeFormatMaster();
			if(!master) {finish("FAIL no master");return;}
			master->params[FormatMaster::CODEC].setValue(float(RecordingCodec::HevcNvenc));
			master->params[FormatMaster::OUTPUT_SIZE].setValue(std::string(std::getenv("SC_RECORDER_QA"))=="4k"?1:0);
			master->params[FormatMaster::OUTPUT_RATE].setValue(3);
			master->params[FormatMaster::RATE].setValue(1);
			master->params[FormatMaster::AUTO_RENDER].setValue(1);
			master->params[FormatMaster::SHOW_RENDER].setValue(1);
			auto& storage=projectStorage();
			toggleRecord();
			if(storage.ready || recorder->take.busy() || prompt!="Set project in Master") {
				finish("FAIL missing root"); return;
			}
			storage.root=asset::user("Projekte Ü");
			std::filesystem::create_directory(std::filesystem::u8path(storage.root));
			if(!storage.prepare()) {finish("FAIL folders"); return;}
			if(!storage.save()) {finish("FAIL save");return;}
			ProjectStorage restored;
			restored.refresh();
			if(!restored.ready || restored.root!=storage.root) {finish("FAIL restore");return;}
			restored.root+="-missing";
			restored.nextCheck=0;
			restored.refresh();
			if(restored.ready) {finish("FAIL missing drive");return;}
			// Drive a private recorder from a RUN gate. An external random CV
			// changes on every audio sample. Keep the original values for comparison.
			Recorder probe;
			probe.gateMode=true;
			auto dirs=storage.layout();
			auto test=dirs.takes/"gate.sctake";
			probe.take.start(recorder,getInput(Recorder::IMAGE),test,FrameRate{24},dirs.temp,true);
			engine::Input cv;
			cv.channels=1;
			probe.take.graph->inputs.at(0)=&cv;
			auto& gate=probe.inputs[Recorder::RECORD_CV];
			gate.channels=1;
			std::ofstream original(std::filesystem::u8path(asset::user("random.cv")),std::ios::binary);
			for(int i=0;i<24002;++i) {
				gate.setVoltage(i>=1 && i<=24000?10.f:0.f);
				float sample=random::uniform()*10.f;
				cv.setVoltage(sample);
				if(i>=1 && i<=24000) original.write(reinterpret_cast<const char*>(&sample),4);
				probe.process({48000.f,1.f/48000,i});
			}
			if(probe.take.state==TakeState::Armed || probe.take.state==TakeState::Recording) {
				finish("FAIL gate edges");return;
			}
			probe.take.join();
			if(probe.take.count!=24000 || performance::takeRate(test).numerator!=24) {
				finish("FAIL gate samples");return;
			}
			recorder->lastTake=fixture;
			takeProject=storage.layout().project.u8string();
			renderTake();
			phase=1;
		} else if(phase==1 && exporting && exporting->frame>=3) {
			cancelExport();
			pendingTake=fixture;
			phase=2;
		} else if(phase==2 && !exporting && pendingTake.empty()) {
			if(exportedFile.empty()) finish("FAIL "+prompt);
			else {
				pendingTake=asset::user("broken.sctake");
				phase=3;
			}
		} else if(phase==3 && !exporting && pendingTake.empty()) {
			if(prompt!="Unsupported take file") {finish("FAIL "+prompt);return;}
			activeFormatMaster()->params[FormatMaster::OUTPUT_SIZE].setValue(0);
			toggleRecord();
			started=glfwGetTime();
			phase=4;
		} else if(phase==4) {
			if(!recorder->take.busy()) {finish("FAIL capture "+prompt);return;}
			// Exercise unpredictable external parameter changes while recording.
			for(auto& item:recorder->take.graph->ids) {
				auto* m=item.first->module;
				if(m->model->slug=="ColorSource" || m->model->slug=="Blend")
					m->getParamQuantity(0)->setScaledValue(random::uniform());
			}
			if(glfwGetTime()-started>1.2) {
				toggleRecord();
				phase=5;
			}
		} else if(phase==5 && !offlineBusy() && recorder->take.state==lastState) {
			auto dirs=projectStorage().layout();
			if(!std::filesystem::exists(recorder->take.path) || recorder->take.path.parent_path()!=dirs.takes ||
				exportedFile.empty() || !std::filesystem::exists(std::filesystem::u8path(exportedFile))) {
				finish("FAIL auto "+prompt);return;
			}
			activeFormatMaster()->params[FormatMaster::OUTPUT_RATE].setValue(6);
			renderTake();
			phase=6;
		} else if(phase==6 && !offlineBusy()) {
			if(exportedFile.empty() || !std::filesystem::is_empty(projectStorage().layout().temp)) {
				finish("FAIL repeat "+prompt);return;
			}
			activeFormatMaster()->params[FormatMaster::GATE].setValue(1);
			activeFormatMaster()->params[FormatMaster::AUTO_RENDER].setValue(0);
			toggleRecord(true);
			if(recorder->take.state!=TakeState::Armed) {finish("FAIL arm");return;}
			toggleRecord(true);
			phase=7;
		} else if(phase==7 && !offlineBusy()) {
			finish(recorder->take.state==TakeState::Idle && std::filesystem::is_empty(projectStorage().layout().temp)
				?"PASS "+exportedFile:"FAIL disarm");
		} else if(phase==1 && !exporting && pendingTake.empty()) finish("FAIL "+prompt);
	}
}
