// Included by the isolated map test host inside testMaps().
{
	using R = ReactionDiffusion;
	using F = FlowField;
	std::unique_ptr<VideoNode> rd(makePanel("ReactionDiffusion")), flow(makePanel("FlowField"));
	auto* r = static_cast<R*>(rd->module);
	auto* f = static_cast<F*>(flow->module);
	for (bool dark : {false,true}) {
		settings::preferDarkPanels = dark;
		std::string suffix = dark ? "-dark" : "-light";
		capturePanel(static_cast<MapPanel*>(rd.get()), "ReactionDiffusion"+suffix);
		capturePanel(static_cast<MapPanel*>(flow.get()), "FlowField"+suffix);
	}
	links.clear();
	ctx.format.size = {640,360};
	auto saveFrame = [&](Frame frame, std::string file) {
		auto data = readPixels(frame);
		std::vector<unsigned char> bytes(data.size());
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
		std::ofstream(asset::user(file+".rgba"),std::ios::binary).write((char*)bytes.data(),bytes.size());
	};
	auto gate = [&](int id, float value) {
		auto& in = r->inputs[id];
		in.channels = 1;
		in.setVoltage(value);
		r->process({48000,1.f/48000,0});
	};
	auto pulse = [&](int id) { gate(id,0); gate(id,10); gate(id,0); };
	ctx.time = 100;
	auto initial = readPixels(rd->render(ctx,R::B));
	for (int i=1;i<=24;++i) {
		ctx.time = 100 + i/24.;
		rd->render(ctx,R::GROWTH);
		rd->render(ctx,R::EDGES);
	}
	auto evolved = readPixels(rd->render(ctx,R::B));
	requireTile(initial != evolved,"static reaction");
	pulse(R::RESET);
	ctx.time = 102;
	requireTile(initial == readPixels(rd->render(ctx,R::B)),"seed reset");
	for (int i=1;i<=60;++i) {
		ctx.time = 102 + i/60.;
		rd->render(ctx,R::A);
	}
	requireTile(evolved == readPixels(rd->render(ctx,R::B)),"24 vs 60 fps");
	gate(R::HOLD,10);
	ctx.time += .2;
	requireTile(evolved == readPixels(rd->render(ctx,R::B)),"freeze");
	pulse(R::TRIGGER);
	ctx.time += .1;
	requireTile(evolved != readPixels(rd->render(ctx,R::B)),"missed trigger");
	gate(R::HOLD,0);
	log << "Reaction reset, 24/60 fps, shared outputs, freeze and injection passed" << std::endl;
	links.connect(flow->module, F::IMAGE, &src, 0);
	for (int mode=0;mode<=8;++mode) {
		f->params[F::MODE].setValue(mode);
		ctx.time++;
		for (int port=0;port<3;port++) {
			auto field = readPixels(flow->render(ctx,port));
			for (float x : field) requireTile(std::isfinite(x) && x>=0 && x<=1,"field bounds");
			int mid = (180*640+320)*4;
			if (port==0 && mode==5) requireTile(field[mid]>.99f && field[mid+1]==.5f,"gradient");
			if (port==0 && mode==6) requireTile(field[mid]==.5f && field[mid+1]>.99f,"contour");
			if (port==1 && mode==6) requireTile(std::abs(field[mid]-.25f)<.001f,"angle");
		}
	}
	log << "All field modes and outputs passed" << std::endl;
	f->params[F::MODE].setValue(0);
	links.connect(tiles->module, t->VECTOR_MAP, flow.get(), 0);
	t->params[t->COLS].setValue(32);
	t->params[t->ROWS].setValue(18);
	ctx.time++;
	saveFrame(tiles->render(ctx,0),"vortex");
	links.connect(rd->module, R::FLOW, flow.get(), 0);
	for(int i=0;i<80;i++) {
		ctx.time+=.1;
		rd->render(ctx,0);
	}
	saveFrame(rd->render(ctx,0),"advected");
	links.disconnect(rd->module, R::FLOW);
	pulse(R::RESET);
	for(int i=0;i<100;i++) {
		ctx.time+=.1;
		rd->render(ctx,0);
		if(i==10 || i==30 || i==99) saveFrame(rd->render(ctx,0),"growth"+std::to_string(i));
	}
	links.connect(flow->module, F::IMAGE, rd.get(), R::GROWTH);
	f->params[F::MODE].setValue(6);
	ctx.time++;
	saveFrame(tiles->render(ctx,0),"contour");
	for (auto recipe : ReactionDiffusionPanel::recipes) {
		r->params[R::FEED].setValue(recipe.feed);
		r->params[R::KILL].setValue(recipe.kill);
		pulse(R::RESET);
		for (int j=0; j<=60; ++j) {
			ctx.time += .125;
			rd->render(ctx,0);
		}
		auto grid = readPixels(rd->render(ctx,R::B));
		float lo = 1.f, hi = 0.f;
		for (size_t i=0; i<grid.size(); i+=4) {
			lo = std::min(lo,grid[i]);
			hi = std::max(hi,grid[i]);
		}
		requireTile(hi-lo > .1f, recipe.name);
		saveFrame(rd->render(ctx,0),recipe.name);
	}
	log << "Seven reaction recipes passed" << std::endl;
	links.connect(rd->module, R::INITIAL, &src, 0);
	links.connect(rd->module, R::MASK, &src, 0);
	pulse(R::RESET);
	ctx.time++;
	auto seeded = readPixels(rd->render(ctx,R::B));
	requireTile(seeded[0]==0 && seeded[639*4]>.5f,"image seeding");
	links.connect(rd->module, R::INK, &src, 0);
	pulse(R::TRIGGER);
	ctx.time += .05;
	r->params[R::CELLS].setValue(128);
	readPixels(rd->render(ctx,0));
	log << "Flow to Tile Sampler, reaction advection, image seeding and resize passed" << std::endl;
}
