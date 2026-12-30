// Capture an external lane, a forced native route and a nested decoder.
// Start mid-scan, remove the entire patch, then verify the detached movie.
static void checkAnalogTakes(std::ostream& log) {
	for (int test=0;test<3;++test) {
		ChainFixture chain;
		auto* recorder=chain.add("Recorder");
		auto* input=recorder->getInput(Recorder::IMAGE);
		auto* jack=input;
		if (test==2) {
			auto* effect=chain.add("Warp");
			chain.connect(effect,input);
			jack=effect->getInput(0);
		}
		if (test==1) {
			chain.connect(chain.add("Pattern"),jack);
			dynamic_cast<VideoPorts*>(jack->module)->wire(jack->portId,false,true)->settings=luma::Mono|(3<<6);
		} else chain.connect(chain.add("LumaProbe"),jack,LumaProbe::AUDIO);
		auto base=asset::user("analog-"+std::to_string(rack::random::u64()));
		const performance::fs::path file=base+".sctake", movie=base+".mkv";
		{
			performance::Capture take;
			take.start(dynamic_cast<Recorder*>(recorder->module),input,file,{24},file.parent_path());
			check(take.graph->hasAnalog && json_array_size(take.graph->nodes)==size_t(test==2?2:1),"analog boundary");
			auto& port=jack->module->inputs[jack->portId];
			for (int i=0;i<8000;++i) {
				const int t=i+711;
				port.channels=test==0 ? 16 : 1;
				float v=luma::phaseIndex(t,test==1?4:1)%48<24 ? -4.f : 4.f;
				for(int j=0;j<port.channels;++j) port.setVoltage(j?0.f:v,j);
				take.push({48000.f,1.f/48000,t},0,0);
			}
			take.stop();
			take.join();
			check(take.state==performance::Capture::State::Saved,"analog capture");
		}
		chain.clear();
		{
			RecordingFormat fmt;
			fmt.size={96,54};
			fmt.bits=10;
			fmt.codec=RecordingCodec::Ffv1;
			performance::Export replay(file,movie,fmt);
			while(!replay.next()) std::this_thread::yield();
			check(replay.frame==4 && replay.phase.voltages[0]==711,"analog clock");
			if(test==1) {
				glBindTexture(GL_TEXTURE_2D,replay.preview.texture.id);
				std::vector<float> p(96*54);
				glGetTexImage(GL_TEXTURE_2D,0,GL_RED,GL_FLOAT,p.data());
				check(p[12]<.12f && p[84]>.88f,"analog raster alignment");
			}
			log<<"Analog take "<<test<<" frames "<<replay.frame<<std::endl;
		}
		performance::fs::remove(file);
		performance::fs::remove(movie);
	}
}

// Exercise real engine cables and external DSP in the isolated QA profile.
static void checkRackTakes(std::ostream& log) {
	auto* engine=APP->engine;
	int failures=0;
	for(int test=0;test<4;++test) try {
		ChainFixture chain;
		auto* panel=chain.add("Recorder");
		auto* recorder=dynamic_cast<Recorder*>(panel->module);
		auto* input=panel->getInput(Recorder::IMAGE);
		auto* source=test==1 || test==2 ? chain.add("VCO","Fundamental") : chain.add("Pattern");
		auto* dest=input;
		if(test==0) {
			auto* mod=chain.add("Pattern");
			chain.connect(mod,input);
			dest=mod->getInput(Pattern::FREQ_CV);
		} else if(test==1 || test==3) {
			auto* drive=chain.add("LumaDrive");
			drive->module->params[LumaDrive::MODE].setValue(test==1?luma::Adaptive:luma::Distributed);
			chain.connect(drive,input);
			dest=drive->getInput(LumaDrive::SIGNAL);
		} else {
			auto* filter=chain.add("VCF","Fundamental");
			filter->module->params[0].setValue(.925f);
			chain.connect(filter,input);
			dest=filter->getInput(3);
		}
		chain.connect(source,dest);
		auto base=asset::user("live-"+std::to_string(rack::random::u64()));
		const performance::fs::path file=base+".sctake", movie=base+".mkv";
		{
			for(int n=0;n<6;++n) {
				engine->stepBlock(luma::count);
				source->getOutput(0)->step();
				glFinish();
			}
			engine->stepBlock(luma::count+711-luma::phaseIndex(engine->getFrame()));
			auto& take=recorder->take;
			take.start(recorder,input,file,{24},file.parent_path());
			float peak=0.f;
			for(int n=0;n<80;++n) {
				engine->stepBlock(100);
				peak=std::max(peak,std::abs(dest->module->inputs[dest->portId].getVoltage()));
			}
			take.stop();
			take.join();
			log<<"Rack take "<<test<<" peak "<<peak<<" samples "<<take.count.load()<<std::endl;
			check(peak>.001f && take.count==8000 && take.state==performance::Capture::State::Saved,"live cable capture");
		}
		chain.clear();
		{
			RecordingFormat fmt;
			fmt.size={96,54};
			fmt.bits=10;
			fmt.codec=RecordingCodec::Ffv1;
			performance::Export replay(file,movie,fmt);
			while(!replay.next()) std::this_thread::yield();
			check(replay.frame==4,"live take length");
			if(test) check(replay.phase.voltages[0]==711,"live take phase");
			glBindTexture(GL_TEXTURE_2D,replay.preview.texture.id);
			std::vector<float> p(96*54);
			glGetTexImage(GL_TEXTURE_2D,0,GL_RED,GL_FLOAT,p.data());
			check(*std::max_element(p.begin(),p.end())>.01f,"black live take");
			log<<"PASS Rack take "<<test<<std::endl;
		}
		performance::fs::remove(file);
		performance::fs::remove(movie);
	} catch(const std::exception& e) {
		++failures;
		log<<"FAIL Rack take "<<test<<" "<<e.what()<<std::endl;
	}
	check(!failures,"Rack take regression");
}

// Patch both analog stages before any renderer asks for an image. Replug
// between UI steps and ensure the previous source cannot finish a scan.
static void checkPortLifecycle(std::ostream& log) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* a=chain.add("Warp");
	auto* b=chain.add("Monitor");
	auto* filter=chain.add("VCF","Fundamental");
	auto* vco=chain.add("VCO","Fundamental");
	chain.connect(source,filter->getInput(3));
	chain.connect(filter,a->getInput(0));
	chain.connect(vco,b->getInput(0));
	auto* engine=APP->engine;
	source->getOutput(0)->step();
	a->getInput(0)->step();
	b->getInput(0)->step();
	auto lane=[](ModuleWidget* w,bool out) {return dynamic_cast<VideoPorts*>(w->module)->wire(0,out);};
	auto* first=static_cast<AnalogReceiver*>(lane(a,false));
	auto* last=static_cast<AnalogReceiver*>(lane(b,false));
	auto* sender=static_cast<AnalogSender*>(lane(source,true));
	check(first && last && sender && first->enabled && last->enabled && sender->attached,"early analog activation");
	engine->stepBlock(500);
	check(first->selected && last->selected && last->filled==500,"parallel analog startup");
	auto revision=last->generation.load();
	vco->disconnect();
	chain.connect(vco,b->getInput(0));
	check(!last->selected && last->generation.load()!=revision && !last->filled,"repatch history");
	b->getInput(0)->step();
	engine->stepBlock(100);
	check(last->filled==100,"receiver restart");
	source->disconnect();
	check(!sender->attached && !sender->current,"sender disconnect");
	engine->stepBlock(100);
	chain.connect(source,filter->getInput(3));
	source->getOutput(0)->step();
	check(sender->attached,"sender reconnect");
	log<<"PASS parallel startup, reconnect and disconnect"<<std::endl;
}

// Run via SC_TEST_LUMA in the isolated combined QA host.
static void checkLuma(std::ostream& log) {
	VideoProgram shader;
	RenderContext ctx(shader, APP->window->getFrameTime());
	ctx.format.master = -1;
	auto drive = std::make_unique<LumaDrive>();
	auto state = std::make_unique<LumaDriveState>();
	state->module = drive.get();
	auto& input = drive->inputs[LumaDrive::SIGNAL];
	auto render = [&](int w, int h) {
		auto result = state->renderNode(ctx, 0);
		check(result.texture.id && result.texture.size == Size{w,h}, "Luma texture dimensions");
		glBindFramebuffer(GL_FRAMEBUFFER, state->targets[0].fbo);
		std::vector<float> pixels(w*h);
		glReadPixels(0,0,w,h,GL_RED,GL_FLOAT,pixels.data());
		check(glGetError()==GL_NO_ERROR,"Luma GL error");
		return pixels;
	};
	for (int route=0; route<6; ++route) {
		auto probe = std::make_unique<LumaProbe>();
		int mode = route==0 ? luma::Mono : route==1 || route==5 ? luma::Raw : luma::Distributed;
		bool poly = route==1 || route==2;
		probe->params[LumaProbe::MODE].setValue(mode);
		drive->params[LumaDrive::MODE].setValue(mode);
		drive->params[LumaDrive::ANALOG_RANGE].setValue(route==5 ? 2 : 0);
		drive->params[LumaDrive::SYNC_DELAY].setValue(route);
		auto& out = probe->outputs[LumaProbe::AUDIO];
		out.channels=1;
		input.channels=poly ? 16 : 1;
		auto& pic = probe->pictures->writing();
		pic.mode=mode;
		for(int i=0;i<luma::count;++i) {
			luma::Block block;
			for(int c=0;c<16;++c) block[c]=(i%9)-4+(c-7.5f)*.1f;
			if(mode==luma::Mono) block[0]=i%9-4;
			pic.blocks[i]=mode==luma::Distributed ? luma::codec.encode(block) : block;
		}
		probe->pictures->publishWritten();
		for(int i=0;i<luma::count;++i) {
			probe->process({48000,1.f/48000,i});
			float sum=0;
			for(int c=0;c<out.channels;++c) {
				check(std::abs(out.getVoltage(c))<=5.00001f,"Luma voltage");
				sum+=out.getVoltage(c);
				if(poly) input.setVoltage(out.getVoltage(c),c);
			}
			if(!poly) input.setVoltage(route>=4 ? sum : out.getVoltage());
			drive->process({48000,1.f/48000,i+1+route});
		}
		auto image=render(poly?192:48,poly?108:27);
		for(int i=0;i<luma::count;++i) for(int c=0;c<input.channels;++c) {
			float actual=image[poly?luma::offset(i,c):textureIndex({48,27},i)];
			float expected=.5f+.1f*(i%9-4+(poly?(c-7.5f)*.1f:0.f));
			check(std::abs(actual-expected)<.0001f,"Luma pixel mismatch");
		}
		log<<"PASS route "<<route<<std::endl;
	}
	drive->params[LumaDrive::ANALOG_RANGE].setValue(0);
	drive->params[LumaDrive::RESOLUTION].setValue(freeMode);
	drive->params[LumaDrive::FREE_WIDTH].setValue(3840);
	drive->params[LumaDrive::FREE_HEIGHT].setValue(2160);
	for(int k=0;k<6;++k) {
		int mode=k<4 ? luma::Adaptive : k==4 ? luma::Waveform : luma::Phase;
		drive->params[LumaDrive::MODE].setValue(mode);
		for(int i=0;i<4096;++i) {
			float t=i*2.f*M_PI/48000;
			float s=std::sin(1000*t);
			if(k==1) s=s>=0?1:-1;
			if(k==2) s=.5f*(s+std::sin(3375*t));
			if(k==3) s=std::sin(2200*t+3*std::sin(360*t));
			input.setVoltage(5*s);
			drive->process({48000,1.f/48000,i});
		}
		auto image=render(3840,2160);
		auto mm=std::minmax_element(image.begin(),image.end());
		log<<"UHD "<<state->status<<" "<<*mm.first<<" to "<<*mm.second<<std::endl;
		check(*mm.second-*mm.first>.6f,"Luma contrast");
	}
	checkAnalogTakes(log);
	checkRackTakes(log);
	checkPortLifecycle(log);
	log<<"PASS Luma analog"<<std::endl;
}
