// Included by the isolated Rack test host in testMaps().
{
	using I=Islands;
	std::unique_ptr<VideoNode> node(makePanel("Islands"));
	auto* panel=static_cast<IslandsPanel*>(node.get());
	auto* m=static_cast<I*>(node->module);
	for (bool dark : {false,true}) {
		settings::preferDarkPanels=dark;
		capturePanel(panel,dark ? "Islands-dark" : "Islands-light");
	}
	links.clear();
	TestSource image;
	ctx.format.size={9,5};
	requireTile(image.targets[0].resize({9,5}),"mask allocation");
	links.connect(node->module, I::MASK, &image, 0);
	auto loadMask=[&](int left,int right,bool join) {
		std::vector<float> data(9*5*4);
		for (int y=0;y<5;++y) for (int x=0;x<9;++x) {
			bool lit=(y>=1 && y<=3 && x>=left && x<=right) ||
				(y>=2 && y<=3 && x>=6 && x<=7) || (join && y==2 && x>=right && x<=6) ||
				(x==0 && y==4);
			auto* pixel=&data[4*(9*y+x)];
			pixel[0]=pixel[1]=pixel[2]=lit || (x==8 && y==0) ? 1.f : 0.f;
			pixel[3]=(x==8 && y==0) ? 0.f : 1.f;
		}
		glBindTexture(GL_TEXTURE_2D,image.targets[0].texture.id);
		glTexSubImage2D(GL_TEXTURE_2D,0,0,0,9,5,GL_RGBA,GL_FLOAT,data.data());
		ctx.time++;
	};
	auto sample=[&](int out,int x,int y,int c=0) {
		return readPixels(node->render(ctx,out))[4*(y*9+x)+c];
	};
	auto equal=[](float x,float y){return std::abs(x-y)<.0001f;};
	m->params[I::SIZE_GAIN].setValue(1);
	loadMask(1,3,false);
	float first=sample(I::ID_MAP,2,2), second=sample(I::ID_MAP,6,2);
	requireTile(first && second && first!=second && panel->renderer.analysis.regions.size()==2,"island count");
	requireTile(sample(I::ID_MAP,0,4)==0 && sample(I::ID_MAP,8,0)==0,"minimum and alpha");
	float randomA=sample(I::RANDOM_MAP,2,2), randomB=sample(I::RANDOM_MAP,6,2);
	requireTile(randomA!=randomB && randomA==sample(I::RANDOM_MAP,1,1),"random per region");
	requireTile(equal(sample(I::AREA_MAP,1,2),9.f/45) && equal(sample(I::AREA_MAP,6,2),4.f/45),"area");
	requireTile(equal(sample(I::CENTER_MAP,1,2),2.5f/9) && equal(sample(I::CENTER_MAP,3,1,1),.5f),"centroid");
	requireTile(equal(sample(I::UV_MAP,1,3),1.f/6) && equal(sample(I::UV_MAP,1,3,1),5.f/6),"UV");
	requireTile(equal(sample(I::GRADIENT,3,1),5.f/6),"gradient");
	requireTile(sample(I::EDGE,1,1)==1 && sample(I::EDGE,2,2)==0,"edge");
	auto rgb=readPixels(node->render(ctx,I::COLOR_MAP));
	requireTile(panel->renderer.analysis.next==3,"one analysis per frame");
	loadMask(2,4,false);
	requireTile(first==sample(I::ID_MAP,4,2) && randomA==sample(I::RANDOM_MAP,4,2),"motion");
	loadMask(2,4,true);
	requireTile(first==sample(I::ID_MAP,7,2),"largest overlap wins merge");
	loadMask(2,4,false);
	requireTile(first==sample(I::ID_MAP,2,2) && second!=sample(I::ID_MAP,6,2),"split");
	m->inputs[I::RESET].channels=1;
	m->inputs[I::RESET].setVoltage(0);
	m->process({48000,1.f/48000,0});
	m->inputs[I::RESET].setVoltage(10);
	m->process({48000,1.f/48000,0});
	loadMask(1,3,false);
	requireTile(rgb==readPixels(node->render(ctx,I::COLOR_MAP)),"reset");
		// An increasing video ramp makes the age selected by each island measurable.
	{
		std::unique_ptr<VideoNode> history(makePanel("TimeField"));
		TestSource rampVideo;
		requireTile(rampVideo.targets[0].resize({9,5}),"time source");
		links.connect(history->module, 0, &rampVideo, 0);
		links.connect(history->module, 1, node.get(), I::RANDOM_MAP);
		std::vector<float> delayed;
		for (int frame=0;frame<20;++frame) {
			std::vector<float> red(9*5*4,1);
			for (int p=0;p<45;++p) red[p*4]=frame/20.f;
			glBindTexture(GL_TEXTURE_2D,rampVideo.targets[0].texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,9,5,GL_RGBA,GL_FLOAT,red.data());
			ctx.time+=1./30.;
			delayed=readPixels(history->render(ctx,0));
		}
		float a=delayed[4*(9*2+2)], b=delayed[4*(9*2+6)];
		log << "Time Field values " << a << " " << b << " maps " << randomA << " " << randomB << std::endl;
		requireTile(std::abs(a-b)>.005f && std::abs(a-delayed[4*(9*2+1)])<.002f,"region time offsets");
		links.disconnect(history->module, 0);
		links.disconnect(history->module, 1);
	}

	m->params[I::MIN_AREA].setValue(1);
	m->params[I::DIAGONAL].setValue(1);
	m->params[I::ANGLE].setValue(90);
	m->params[I::SEED].setValue(99);
	m->params[I::WIDTH].setValue(2);
	ctx.time++;
	requireTile(sample(I::ID_MAP,0,4)==first && sample(I::ID_MAP,8,0)==0,"diagonal and alpha");
	requireTile(sample(I::EDGE,2,2)==1 && sample(I::RANDOM_MAP,2,2)!=randomA,"width and seed");
	requireTile(equal(sample(I::GRADIENT,2,1),.125f),"rotate");
	m->params[I::INVERT].setValue(1);
	ctx.time++;
	requireTile(sample(I::ID_MAP,2,2)==0 && sample(I::ID_MAP,8,0)>0,"invert");
	log << "Islands eight maps, tracking, merge, split, reset and diagonal checks passed" << std::endl;
	links.clear();
	std::unique_ptr<VideoNode> growth(makePanel("ReactionDiffusion"));
	links.connect(node->module, I::MASK, growth.get(), 0);
	m->params[I::INVERT].setValue(0);
	m->params[I::MIN_AREA].setValue(12);
	m->params[I::SIZE_GAIN].setValue(75);
	m->params[I::THRESHOLD].setValue(.54f);
	m->params[I::SPREAD].setValue(180);
	m->params[I::WIDTH].setValue(1);
	ctx.format.size={640,360};
	for (int i=0;i<42;++i) {
		ctx.time+=1./24.;
		node->render(ctx,I::COLOR_MAP);
	}
	requireTile(panel->renderer.analysis.regions.size()>2,"growth regions");
	log << panel->renderer.analysis.regions.size() << " growing islands" << std::endl;
	for (int i=0;i<I::OUTPUTS;++i) {
		auto data=readPixels(node->render(ctx,i));
		requireTile(data.size()==640*360*4,"resize");
		std::vector<unsigned char> bytes(data.size());
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
		std::ofstream(asset::user("Island"+std::to_string(i)+".rgba"),std::ios::binary).write((char*)bytes.data(),bytes.size());
	}
}
