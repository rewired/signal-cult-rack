// Called from the isolated Rack test host, after offscreen processing has warmed up.
void checkShaderRite(app::RackWidget* rack, std::ostream& log) {
	auto* panel = dynamic_cast<ShaderRitePanel*>(rack->getModule(1));
	requireVector(panel, "Shader Rite panel");
	auto* host = static_cast<ShaderRite*>(panel->module);
	log << "frames " << panel->renderer.frameCounter << " banks " << host->expanderBanks.load()
		<< " CV31 " << host->cvOutputValues[31].load() << std::endl;
	requireVector(host->expanderBanks.load() == 4 && host->cvOutMask.load() == (1u << 31), "Fourth bank routing");
	requireVector(panel->renderer.frameCounter > 1, "Offscreen evaluation without monitor");
	requireVector(host->cvOutputValues[31].load() > .85f, "CV reads Color Source on CH0");
	requireVector(pixelsOf(panel->renderer.cachedOut)[0] > 210, "Offscreen image");

	// A temporarily unreadable file must be retried even with an unchanged mtime.
	const auto path = asset::user("watch.glsl");
	std::string err;
	auto doc = host->getDoc();
	doc.imageFeedback = true;
	requireVector(writeShaderRiteFile(path, doc, err), "Initial linked file");
	panel->loadFromPath(path, true);
	auto previous = panel->lastFileWrite;
	std::ofstream(path, std::ios::binary) << std::string(kShaderPassBytes+1, 'x');
	auto changed = previous + std::chrono::seconds(4);
	std::filesystem::last_write_time(path, changed);
	panel->nextFilePoll = 0;
	panel->step();
	requireVector(panel->lastFileWrite == previous, "Failed reload advanced mtime");
	doc.imageCode += "\n// external";
	requireVector(writeShaderRiteFile(path, doc, err), "Updated linked file");
	std::filesystem::last_write_time(path, changed);
	panel->nextFilePoll = 0;
	panel->step();
	requireVector(host->getDoc().imageCode == doc.imageCode && host->getDoc().imageFeedback, "Retry reload");
	log << "Same timestamp retry and feedback passed" << std::endl;

	using Kind = ShaderRiteProgram::Kind;
	for (int i = 0; i < 8; ++i) {
		const auto doc = shaderRiteDocFromPreset(i);
		ShaderRiteProgram program;
		requireVector(program.compileIfChanged(doc.imageCode, Kind::Image), "Preset Image");
		program.release();
		if (doc.bufferAEnabled) requireVector(program.compileIfChanged(doc.bufferACode, Kind::BufferA), "Preset Buffer A");
		program.release();
		requireVector(program.compileIfChanged(doc.cvCode, Kind::Cv), "CV or probe");
		program.release();
		if (!doc.soundCode.empty()) requireVector(program.compileIfChanged(doc.soundCode, Kind::Sound), "Preset Sound");
	}
	ShaderRiteProgram program;
	const std::string image = "void mainImage(out vec4 c,in vec2 p){c=vec4(1.);}";
	requireVector(program.compileIfChanged("#if 0 || 1\n"+image+"\n#endif", Kind::Image), "Conditional wrapper");
	requireVector(program.compileIfChanged("#ifdef NOT_DEFINED\nvoid main(){}\n#else\n"+image+"\n#endif", Kind::Image)
		&& program.lastError.empty(), "Conditional main");
	const auto valid = program.program;
	program.compileIfChanged("void main(){badSymbol;}", Kind::Image);
	requireVector(program.lastError.find("(1)") != std::string::npos ||
		program.lastError.find(":1:") != std::string::npos, "Compiler line offset");
	log << "intentional line 1 error " << program.lastError << std::endl;
	requireVector(program.program == valid && !program.lastError.empty(), "Last good program retained");
	log << "Presets and conditional compilation passed" << std::endl;

	auto m = std::make_unique<ShaderRite>();
	m->replayId = 401;
	ShaderRiteDoc d;
	d.bufferAEnabled = d.imageFeedback = true;
	d.bufferACode = "void mainImage(out vec4 c,in vec2 p){c=texture(iBufferA,vec2(.5))+vec4(.125,0.,0.,0.);}";
	d.imageCode = "void mainImage(out vec4 c,in vec2 p){c=texture(iBufferA,vec2(.5))+texture(iFeedback,vec2(.5));}";
	m->setDoc(d);
	auto copy = std::make_unique<ShaderRite>();
	copy->replayId = 402;
	auto* saved = m->dataToJson();
	copy->dataFromJson(saved);
	json_decref(saved);
	requireVector(copy->getDoc() == d, "Patch roundtrip");
	ShaderRiteState live;
	live.module = m.get();
	auto replay = performance::makeModuleEvaluator(copy.get());
	ReplayRoutes routes;
	RenderContext ctx(panel->renderer.liveProgram, APP->window->getFrameTime());
	ctx.format.size = {16, 16};
	for (int i = 0; i < 6; ++i) {
		ctx.time += 1.;
		m->frozen.store(i == 2, std::memory_order_relaxed);
		copy->frozen.store(i == 2, std::memory_order_relaxed);
		if (i == 4) { m->resets.store(1, std::memory_order_relaxed); copy->resets.store(1, std::memory_order_relaxed); }
		auto offline = ctx;
		offline.offline = &routes;
		auto out = pixelsOf(live.renderNode(ctx, 0));
		auto buf = pixelsOf(live.renderNode(ctx, 1));
		requireVector(buf == pixelsOf(replay->render(offline, 1)), "Replay Buffer A");
		requireVector(out == pixelsOf(replay->render(offline, 0)), "Replay feedback");
		const int expected[] = {32, 64, 64, 96, 32, 64};
		requireVector(std::abs(int(buf[0]) - expected[i]) <= 1, "One advance per step, HOLD and RST");
	}
	log << "Live/replay, reversed outputs, HOLD and reset passed" << std::endl;
	d = {};
	d.imageCode = "bad shader";
	m->setDoc(d);
	live.releaseState();
	ctx.time++;
	requireVector(pixelsOf(live.renderNode(ctx, 0))[0] == 0, "Invalid first image must be black");

	d.imageCode = image;
	d.soundCode = "vec2 mainSound(int s,float t){return vec2(.25,-.25);}";
	m->setDoc(d);
	m->outputs[ShaderRite::OUT_AUDIO_L].channels = 1;
	auto process = [&](float rate) { m->process({rate, 1.f/rate, 0}); };
	process(48000);
	ctx.time++;
	live.renderNode(ctx, 0);
	requireVector(m->audioRing.available() >= 4096, "GPU readback");
	process(48000);
	requireVector(m->outputs[ShaderRite::OUT_AUDIO_L].getVoltage() == 1.25f, "Audio scale");
	process(96000);
	requireVector(!m->audioRing.available() && !m->lastAudioL, "Rate change invalidation");
	ctx.time++;
	live.renderNode(ctx, 0);
	requireVector(live.soundSampleCursor == m->audioRing.available(), "Sample cursor reset");
	m->outputs[ShaderRite::OUT_AUDIO_L].channels = 0;
	process(96000);
	requireVector(!m->audioRing.available(), "Disconnect invalidation");
	m->outputs[ShaderRite::OUT_AUDIO_L].channels = 1;
	process(96000);
	ctx.time++;
	live.renderNode(ctx, 0);
	m->processBypass({96000.f, 1.f/96000.f, 0});
	requireVector(!m->audioRing.available(), "Bypass invalidation");
	log << "GPU readback, rate change, disconnect and bypass passed" << std::endl;
	// Consume an exact sample budget between GPU refills, independent of host vsync.
	for (int rate : {44100, 48000, 96000, 192000}) {
		for (int fps : {10, 15, 24, 30, 60}) {
			m->triggerReset();
			process(float(rate));
			for (int frame = 0; frame < 5; ++frame) {
				live.lastPump = APP->window->getFrameTime() - 1. / fps;
				ctx.time += 1. / fps;
				live.renderNode(ctx, 0);
				const int consume = (frame+1)*rate/fps - frame*rate/fps;
				requireVector(m->audioRing.available() >= uint32_t(consume), "Audio starvation");
				for (int sample = 0; sample < consume; ++sample) process(float(rate));
				requireVector(m->lastAudioL == .25f && m->lastAudioR == -.25f, "Readback discontinuity");
			}
		}
	}
	log << "20 simulated frame/sample-rate combinations passed" << std::endl;
}
