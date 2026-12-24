// Exercise a real take with two OUT consumers and a SEND -> Curves -> RETURN
// insert. The signal cable registers RESET as a sample lane. Drive that lane
// explicitly so a pulse lasting one sample can fall between video frames.
static void checkFeedbackTake(PortWidget* input,RenderContext& ctx,std::ostream& log,bool pattern){
	ChainFixture chain;
	auto* source=chain.add(pattern?"Pattern":"ColorSource");
	auto* mask=chain.add("ColorSource");
	auto* panel=chain.add("Feedback");
	auto* insert=chain.add("Curves");
	auto* second=chain.add("Monitor")->getInput(0);
	auto* send=chain.add("Monitor")->getInput(0);
	auto* pulse=chain.add("VideoToSignal");
	chain.connect(source,panel->getInput(Feedback::IMAGE));
	chain.connect(mask,panel->getInput(Feedback::MASK));
	chain.connect(panel,insert->getInput(Curves::VIDEO),Feedback::SEND);
	chain.connect(insert,panel->getInput(Feedback::RETURN_IN));
	chain.connect(pulse,panel->getInput(Feedback::RESET),VideoToSignal::SYNC);
	chain.connect(panel,input);
	chain.connect(panel,second);
	chain.connect(panel,send,Feedback::SEND);
	auto& feedback=*static_cast<Feedback*>(panel->module);
	auto& curves=*static_cast<Curves*>(insert->module);
	curves.curves[0]={{0.f,{1.f}},{1.f,{0.f}}};
	++curves.revision;
	feedback.params[Feedback::MIX].setValue(.94f);
	const int frames=pattern?240:600;
	constexpr int stride=2000;
	const FrameRate fps{24};
	const auto base=asset::user("feedback-"+std::to_string(rack::random::u64()));
	const performance::fs::path file=base+".sctake",movie=base+".mkv",other=base+"-b.mkv";
	RecordingFormat fmt;
	fmt.size={64,32};
	fmt.bits=10;
	fmt.codec=RecordingCodec::Ffv1;
	ctx.format.master=0;
	ctx.format.size=fmt.size;
	auto pixels=[&](Frame image){
		check(!image.error && image.texture.id && image.texture.size==fmt.size,"feedback frame");
		std::vector<float> data(size_t(fmt.size.width)*fmt.size.height*4);
		glBindTexture(GL_TEXTURE_2D,image.texture.id);
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_FLOAT,data.data());
		check(glGetError()==GL_NO_ERROR,"feedback readback");
		return data;
	};
	std::vector<std::vector<float>> live;
	auto checkSend=[&](Frame image,int frame){
		check(!image.error,"feedback SEND error");
		if(!frame || frame==117 || frame==frames-19)
			check(!image.texture.id,"feedback history survived reset");
		else
			check(pixels(image)==live.at(frame-1),"SEND differs from previous OUT");
	};
	{
		performance::Capture take;
		take.start(static_cast<Monitor*>(input->module),input,file,fps,file.parent_path());
		check(take.rate==48000 && take.graph->inputs.size()==1,"feedback RESET lane");
		for(int frame=0;frame<frames;++frame){
			if(!pattern)source->module->params[ColorSource::RED].setValue((frame%37)/36.f);
			for(int sample=0;sample<stride;++sample){
				Module::ProcessArgs args{48000.f,1.f/48000,frame*stride+sample};
				const bool reset=(frame==116 && sample==713) || (frame==frames-20 && sample==stride-1);
				feedback.inputs[Feedback::RESET].setVoltage(reset?10.f:0.f);
				for(auto* node:{source,mask,panel,insert})node->module->process(args);
				take.push(args,0,0);
				if(sample)continue;
				ctx.time=double(frame)/fps.fps();
				if(frame%2)checkSend(readVideo(send,ctx),frame);
				auto image=readVideo(frame%2?second:input,ctx);
				live.push_back(pixels(image));
				const auto passes=stats.passes;
				auto repeated=readVideo(frame%2?input:second,ctx);
				check(image.texture.id==repeated.texture.id && pixels(repeated)==live.back(),"OUT consumers differ");
				checkSend(readVideo(send,ctx),frame);
				check(stats.passes==passes,"feedback advanced twice");
			}
		}
		// Rack bypass is a structural edit. Preserve the completed prefix only.
		APP->engine->bypassModule(&feedback,true);
		take.push({48000.f,1.f/48000,frames*stride},0,0);
		take.stop();
		take.join();
		check(take.error.load() && std::string(take.error.load())=="Graph changed"
			&& take.state==performance::Capture::State::Saved && take.count==uint64_t(frames*stride),"feedback bypass boundary");
		ctx.time+=1./24.;
		check(readVideo(input,ctx).texture.id==liveNode(source->module->id)->render(ctx,0).texture.id
			&& !readVideo(send,ctx).texture.id,"feedback bypass did not pass through");
		APP->engine->bypassModule(&feedback,false);
		ctx.time+=1./24.;
		check(!readVideo(send,ctx).texture.id,"old history after bypass");
		check(readVideo(input,ctx).texture.id,"feedback resume");
		APP->engine->bypassModule(&feedback,true);
		ctx.time+=1./24.;
		check(!readVideo(send,ctx).texture.id,"SEND during bypass");
		APP->engine->bypassModule(&feedback,false);
		ctx.time+=1./24.;
		check(!readVideo(send,ctx).texture.id,"SEND-only bypass kept stale history");
		check(readVideo(input,ctx).texture.id,"feedback resume after SEND");
		ctx.time+=1.;
		check(!readVideo(send,ctx).texture.id,"expired SEND history");
		APP->scene->rack->clearCablesOnPort(panel->getInput(Feedback::RETURN_IN));
		chain.connect(panel,panel->getInput(Feedback::RETURN_IN),Feedback::OUT);
		ctx.time+=1./24.;
		check(readVideo(input,ctx).texture.id,"feedback loop setup");
		ctx.time+=1./24.;
		check(readVideo(input,ctx).error,"RETURN loop error hidden");
	}
	chain.clear();
	{
		performance::Export a(file,movie,fmt),b(file,other,fmt);
		for(auto* job:{&a,&b}){
			check(job->frames==uint64_t(frames),"feedback take length");
			for(auto& node:job->nodes)
				check(!node.panel || node.module()->model->slug=="Pattern","unexpected feedback replay panel");
		}
		auto step=[&](performance::Export& job){
			auto index=job.frame;
			if(job.next())return true;
			if(job.frame==index){std::this_thread::yield();return false;}
			check(pixels(job.preview)==live.at(index),"feedback live/replay mismatch");
			const double time=double(index)/job.format.rate.fps();
			RenderContext replay{job.shader,time};
			replay.time=time;
			replay.format=job.project;
			replay.offline=&job.links;
			auto* root=job.nodes.front().renderer();
			const auto passes=stats.passes;
			checkSend(root->render(replay,Feedback::SEND),int(index));
			check(root->render(replay,Feedback::OUT).texture.id==job.preview.texture.id
				&& stats.passes==passes,"replay advanced twice");
			return false;
		};
		// Run two playback sessions at different positions in the same take.
		bool doneA=false,doneB=false;
		while(!doneA || !doneB){
			if(!doneA)doneA=step(a);
			if(!doneB && (doneA || a.frame>b.frame+7))doneB=step(b);
		}
		check(a.frame==a.frames && b.frame==b.frames,"incomplete feedback replay");
	}
	for(auto& path:{file,movie,other})performance::fs::remove(path);
	log<<"PASS Feedback "<<(pattern?"Pattern":"Color Source")<<", "<<frames
		<<" frames, two consumers, reset, bypass boundary and two replays"<<std::endl;
}
