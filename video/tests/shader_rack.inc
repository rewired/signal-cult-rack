// Called from the isolated Rack test host, after offscreen processing has warmed up.
void checkShaderRite(app::RackWidget* rack, std::ostream& log) {
	// Exercise the shared onboard and expander bank normalisation.
	rack::engine::Input bank[8]{};
	for (int width : {0, 1, 3, 8, 16}) {
		bank[0].channels = width;
		for (int i = 0; i < width; ++i)
			bank[0].setVoltage(float(i + 1), i);
		for (int overrideRow : {0, 2, 7}) {
			if (overrideRow) {
				bank[overrideRow].channels = 1;
				bank[overrideRow].setVoltage(-3.f);
			}
			for (int i = 0; i < 8; ++i) {
				bool connected = false;
				bool patched = overrideRow && i == overrideRow;
				float v = shaderBankVoltage(bank, i, connected);
				requireVector(connected == (patched || i < width), "Shader CV ring connection");
				requireVector(v == (patched ? -3.f : i < width ? float(i + 1) : 0.f), "Shader CV lane");
			}
			if (overrideRow)
				bank[overrideRow].channels = 0;
		}
	}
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

	// Validate the full editor order at minimum width and on a large display.
	{
		auto original = host->getDoc();
		auto four = shaderRiteDocFromPreset(int(shaderRitePresets().size()) - 1);
		host->setDoc(four);
		ShaderRiteEditor editor(host);
		for (float w : {640.f, 1040.f}) {
			editor.arrange(w, 380.f);
			float edge = 0.f;
			for (int i = 0; i < 8; ++i) {
				auto* tab = editor.tabBtns[i];
				requireVector(tab->box.pos.x >= edge && tab->box.size.x >= 72.f, "Editor tab bounds");
				edge = tab->box.pos.x + tab->box.size.x;
				editor.switchTab(i);
				requireVector(editor.field->text == editor.tabCode(i), "Editor tab contents");
			}
			requireVector(edge <= w && editor.btnSaveFile->box.pos.x + editor.btnSaveFile->box.size.x <
				editor.btnApply->box.pos.x, "Editor buttons fit");
		}
		editor.switchTab(1);
		editor.field->setText("float sharedGain(){return .25;}");
		editor.switchTab(5);
		editor.field->setText("void mainImage(out vec4 c,in vec2 p){c=vec4(sharedGain());}");
		editor.switchTab(0);
		requireVector(editor.draft.commonCode.find("sharedGain") != std::string::npos &&
			editor.draft.bufferCode[3].find("sharedGain") != std::string::npos, "Common and D edits survive switching tabs");
		APP->event->setSelectedWidget(nullptr);
		host->setDoc(original);
	}
	log << "Eight editor tabs and draft changes passed" << std::endl;
	using Kind = ShaderRiteProgram::Kind;
	for (int i = 0; i < int(shaderRitePresets().size()); ++i) {
		const auto doc = shaderRiteDocFromPreset(i);
		ShaderRiteProgram program;
		requireVector(program.compileIfChanged(doc.imageCode, Kind::Image, doc.commonCode), "Preset Image");
		program.release();
		for (int b = 0; b < 4; ++b) {
			if (doc.active(b))
				requireVector(program.compileIfChanged(doc.bufferCode[b], Kind::Buffer, doc.commonCode), riteBufferNames[b]);
			program.release();
		}
		program.release();
		requireVector(program.compileIfChanged(doc.cvCode, Kind::Cv, doc.commonCode), "CV or probe");
		program.release();
		if (!doc.soundCode.empty()) requireVector(program.compileIfChanged(doc.soundCode, Kind::Sound, doc.commonCode), "Preset Sound");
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

	{
		auto timer = std::make_unique<ShaderRite>();
		timer->replayId = 499;
		timer->params[ShaderRite::SPEED].setValue(-2.f);
		for (int i = 0; i < 48000; ++i) timer->process({48000.f, 1.f / 48000.f, i});
		requireVector(std::abs(timer->elapsedTime.live.load() - 1.) < 1e-6 &&
			timer->shaderTime.live.load() < -1.9, "Elapsed independent of reverse speed");
		timer->params[ShaderRite::HOLD_BUTTON].setValue(1.f);
		timer->process({48000.f, 1.f / 48000.f, 48000});
		requireVector(std::abs(timer->elapsedTime.live.load() - 1.) < 1e-6, "Elapsed HOLD");
		timer->params[ShaderRite::RST_BUTTON].setValue(1.f);
		timer->process({48000.f, 1.f / 48000.f, 48001});
		requireVector(timer->elapsedTime.live.load() == 0., "Elapsed reset");
		log << "Elapsed time, reverse speed, HOLD and reset passed" << std::endl;
	}
	auto m = std::make_unique<ShaderRite>();
	m->replayId = 401;
	ShaderRiteDoc d;
	d.enabled[0] = d.imageFeedback = true;
	d.bufferCode[0] = "void mainImage(out vec4 c,in vec2 p){c=texture(iBufferA,vec2(.5))+vec4(.125,0.,0.,0.);}";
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
	// Each layer adds the current upstream value to its own previous frame.
	// A also captures last frame's D to exercise a backward dependency.
	d = {};
	d.commonCode = "float unitValue(){return .03125;}";
	d.enabled.fill(true);
	d.bufferCode[0] = "void mainImage(out vec4 c,in vec2 p){c=vec4(texture(iFeedback,vec2(.5)).r+unitValue(),texture(iBufferD,vec2(.5)).r,0.,1.);}";
	for (int b = 1; b < 4; ++b)
		d.bufferCode[b] = string::f("void mainImage(out vec4 c,in vec2 p){c=texture(iBuffer%c,vec2(.5))+texture(iBuffer%c,vec2(.5));}", 'A'+b-1, 'A'+b);
	d.imageCode = "void mainImage(out vec4 c,in vec2 p){c=vec4(texture(iBufferB,vec2(.5)).r,texture(iBufferC,vec2(.5)).r,texture(iBufferD,vec2(.5)).r,1.);}";
	d.cvCode = "float mainCV(int ch){return unitValue()+texture(iBufferD,vec2(.5)).r;}";
	d.soundCode = "vec2 mainSound(int n,float t){return vec2(unitValue());}";
	live.releaseState();
	auto apply = [&] {
		m->setDoc(d);
		auto* json = m->dataToJson();
		copy->dataFromJson(json);
		json_decref(json);
		requireVector(copy->getDoc() == d, "Four-buffer patch roundtrip");
	};
	apply();
	replay = performance::makeModuleEvaluator(copy.get());
	auto verify = [&](int a, int previousD, int b, int c, int last) {
		ctx.time += 1.;
		auto offline = ctx;
		offline.offline = &routes;
		auto out = pixelsOf(live.renderNode(ctx, 0));
		auto buf = pixelsOf(live.renderNode(ctx, 1));
		requireVector(buf == pixelsOf(replay->render(offline, 1)), "Four-buffer replay A");
		requireVector(out == pixelsOf(replay->render(offline, 0)), "Four-buffer replay Image");
		requireVector(out == pixelsOf(live.renderNode(ctx, 0)), "No duplicate feedback advance");
		requireVector(std::abs(buf[0]-a)<=1 && std::abs(buf[1]-previousD)<=1, "Previous D and A feedback");
		requireVector(std::abs(out[0]-b)<=1 && std::abs(out[1]-c)<=1 && std::abs(out[2]-last)<=1,
			"Independent B/C/D histories and current frame ordering");
		requireVector(live.cvProg.lastError.empty() && live.soundProg.lastError.empty(), "Common for CV and Sound");
	};
	verify(8,0,8,8,8);
	verify(16,8,24,32,40);
	m->frozen.store(true, std::memory_order_relaxed);
	copy->frozen.store(true, std::memory_order_relaxed);
	verify(16,8,24,32,40);
	m->frozen.store(false, std::memory_order_relaxed);
	copy->frozen.store(false, std::memory_order_relaxed);
	d.feedback[1] = false;
	apply();
	verify(24,40,24,56,96);
	requireVector(!live.buffers[1].targets[1].fbo, "Nonpersistent B uses one target");
	d.enabled[2] = false;
	apply();
	verify(32,96,32,0,96);
	requireVector(!live.buffers[2].targets[0].fbo && !live.buffers[2].targets[1].fbo, "Disabled C releases both targets");
	d.enabled[2] = true;
	d.feedback[1] = true;
	d.commonCode = "float unitValue(){return .0625;}";
	apply();
	ctx.format.size = {32, 16};
	verify(16,0,16,16,16);
	verify(32,16,48,64,80);
	m->resets.store(2, std::memory_order_relaxed);
	copy->resets.store(2, std::memory_order_relaxed);
	verify(16,0,16,16,16);
	log << "Common, four independent buffers, routing, toggles, HOLD, resize, reset and replay passed" << std::endl;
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
