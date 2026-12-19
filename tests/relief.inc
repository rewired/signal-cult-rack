// Included by the isolated Rack GPU test host in testMaps().
{
	using M = Relief;
	std::unique_ptr<VideoNode> relief(makePanel("Relief")), growth(makePanel("ReactionDiffusion"));
	auto* m = static_cast<M*>(relief->module);
	for (bool dark : {false,true}) {
		settings::preferDarkPanels = dark;
		capturePanel(static_cast<MapPanel*>(relief.get()), dark ? "Relief-dark" : "Relief-light");
	}
	links.clear();
	ctx.format.size = {4,1};
	auto pass = [&](int id) { return readPixels(relief->render(ctx,id)); };
	auto near = [](float a,float b) { return std::abs(a-b)<.003f; };
	ctx.time++;
	auto flat = pass(M::NORMAL_OUT);
	requireTile(near(flat[0],.5f) && near(flat[1],.5f) && near(flat[2],1),"flat normal");
	links[relief->getInput(M::HEIGHT_MAP)] = {&src,0};
	m->params[M::HEIGHT].setValue(120);
	ctx.time++;
	auto up = pass(M::NORMAL_OUT);
	m->params[M::HEIGHT].setValue(-120);
	ctx.time++;
	auto down = pass(M::NORMAL_OUT);
	requireTile(up[4]<.49f && down[4]>.51f && near(up[4]+down[4],1),"signed height");
	TestSource surface;
	requireTile(surface.targets[0].resize({1,1},GL_RGBA16F),"surface");
	auto upload = [&](float x,float y,float z,float a) {
		float c[] = {x,y,z,a};
		glBindTexture(GL_TEXTURE_2D,surface.targets[0].texture.id);
		glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_FLOAT,c);
		ctx.time++;
	};
	links[relief->getInput(M::NORMAL_MAP)] = {&surface,0};
	upload(1,.5,.5,1);
	m->params[M::AZIMUTH].setValue(0);
	m->params[M::ELEVATION].setValue(0);
	requireTile(near(pass(M::DIFFUSE_OUT)[0],1),"normal override +X");
	m->params[M::AZIMUTH].setValue(180);
	ctx.time++;
	requireTile(near(pass(M::DIFFUSE_OUT)[0],0),"opposite light");
	upload(.5,1,.5,1);
	m->params[M::AZIMUTH].setValue(90);
	requireTile(near(pass(M::DIFFUSE_OUT)[0],1),"positive Y");
	upload(.5,.5,1,1);
	m->params[M::ELEVATION].setValue(60);
	links[relief->getInput(M::ROUGH_MAP)] = {&src,0};
	auto spec = pass(M::SPECULAR_OUT);
	requireTile(spec[12]>spec[0]+.1f,"roughness highlights");
	links.erase(relief->getInput(M::NORMAL_MAP));
	m->params[M::HEIGHT].setValue(0);
	links[relief->getInput(M::COLOR_MAP)] = {&surface,0};
	links[relief->getInput(M::MASK)] = {&src,0};
	upload(.2,.3,.4,.6);
	auto result=pass(M::OUT), diffuse=pass(M::DIFFUSE_OUT), shade=pass(M::SHADE);
	spec=pass(M::SPECULAR_OUT);
	requireTile(near(result[0],.2f) && near(result[3],.6f) && near(result[15],.6f),"mask and alpha");
	requireTile(near(diffuse[12]+.12f,shade[12]) && near(result[12],.2f*shade[12]+spec[12]),"lighting passes");
	links.clear();
	ctx.format.size={640,360};
	links[relief->getInput(M::HEIGHT_MAP)]={growth.get(),0};
	m->params[M::HEIGHT].setValue(18);
	m->params[M::AZIMUTH].setValue(135);
	m->params[M::ELEVATION].setValue(38);
	for (int i=0;i<32;++i) {
		ctx.time += 1./24.;
		relief->render(ctx,0);
	}
	for (int id=0;id<M::OUTPUTS;++id) {
		auto data = pass(id);
		requireTile(data.size()==640*360*4,"resize");
		std::vector<unsigned char> bytes(data.size());
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
		std::ofstream(asset::user("Relief"+std::to_string(id)+".rgba"),std::ios::binary).write((char*)bytes.data(),bytes.size());
	}
	log << "Relief surface, light, roughness, mask, alpha, five passes and growth passed" << std::endl;
}
