// Exercise the actual module DSP without a running audio device.
static void checkLegacyVideo(std::ostream& log) {
	Module::ProcessArgs args{48000.f, 1.f/48000, 0};
	auto tick = [&](Module& m, int n = 1) {
		while (n--) { m.process(args); ++args.frame; }
	};
	VideoToSignal m;
	auto silent = [&] {
		check(m.outputs[m.CV].getVoltage() == 0 && m.outputs[m.AUDIO].getVoltage() == 0,
			"stale video at converter outputs");
	};
	RasterFrame frame;
	frame.size = rasterSizes[defaultRaster].size;
	frame.valid = true;
	frame.pixels.fill(1);
	m.params[m.MODE].setValue(1);
	m.rasterFrames.publish(frame);
	tick(m, 2400);
	check(m.outputs[m.CV].getVoltage() == 10 && m.outputs[m.AUDIO].getVoltage() == 5, "white raster");
	m.params[m.MODE].setValue(0);
	tick(m, 512);
	silent();
	ScanLine row;
	row.generation = m.generation.load();
	row.valid = true;
	row.pixels.fill(.5f);
	row.mean = .5f;
	m.frames.publish(row);
	tick(m, 512);
	check(m.outputs[m.CV].getVoltage() == 5, "scan row");
	m.invalidate();
	m.params[m.MODE].setValue(1);
	tick(m, 48000);
	silent();
	m.inputs[m.SYNC_IN].channels = 1;
	tick(m);
	frame.generation = m.generation.load();
	for (float value : {1.f, .75f, .25f}) {
		frame.pixels.fill(value);
		m.rasterFrames.publish(frame);
	}
	tick(m, 48000);
	m.inputs[m.SYNC_IN].setVoltage(10);
	tick(m);
	check(m.outputs[m.CV].getVoltage() == 2.5f, "slow sync selected an old frame");
	m.inputs[m.SYNC_IN].setVoltage(0);
	tick(m);
	m.rasterFrames.publish(frame);
	m.invalidate();
	m.inputs[m.SYNC_IN].setVoltage(10);
	tick(m);
	silent();
	m.params[m.MODE].setValue(0);
	tick(m, 512);
	silent();

	SignalToVideo rev;
	rev.params[rev.MODE].setValue(1);
	rev.inputs[rev.SIGNAL].channels = 1;
	for (int i = 1; i <= 3; ++i) {
		rev.inputs[rev.SIGNAL].setVoltage(float(i));
		tick(rev, rasterSamples(frame.size));
	}
	auto* latest = rev.completed.consume();
	check(latest && latest->pixels.front() == .3f && latest->pixels[rasterSamples(frame.size)-1] == .3f &&
		!rev.completed.consume(), "latest complete raster lost");

	auto pulse = [&](Module& module, int port) {
		auto& input = module.inputs[port];
		input.channels = 1;
		for (int v : {0, 10, 0}) { input.setVoltage(float(v)); tick(module, 48); }
	};
	auto media = std::make_unique<Media>();
	for (int port : {Media::PLAY_CV, Media::RESTART_CV, Media::PLAY_CV, Media::LOOP_CV})
		pulse(*media, port);
	for (int port : {Media::PLAY_CV, Media::RESTART_CV, Media::PLAY_CV, Media::LOOP_CV})
		check(!media->events.empty() && media->events.shift() == port, "media trigger order");
	auto recorder = std::make_unique<Recorder>();
	pulse(*recorder, Recorder::RECORD_CV);
	check(recorder->toggle.load() == 1, "start lost");
	pulse(*recorder, Recorder::RECORD_CV);
	check(recorder->toggle.load() == 0, "stop lost before UI step");

	Pattern live, replay;
	performance::ParamGroups groups;
	groups.add(live);
	performance::TakeControls saved;
	replay.collectTakeControls(saved.controls);
	std::vector<float> last(groups.count);
	for (int i = 0; i < 3; ++i) {
		auto& c = live.cv[Pattern::FREQUENCY];
		c.depth = i == 1 ? -1.f : 1.f;
		c.offset = i == 2 ? .25f : 0.f;
		c.additive = i == 2;
		c.bipolar = i == 2;
		groups.changes(last.data(), i == 0, [&](size_t id, float value) {
			if (id >= live.params.size()) saved.apply(id - live.params.size(), value);
		});
		auto& r = replay.cv[Pattern::FREQUENCY];
		check(c.depth == r.depth && c.offset == r.offset && c.additive == r.additive &&
			c.bipolar == r.bipolar, "take modulation mismatch");
	}
	log << "PASS converter discontinuities, slow sync, transport bursts and CV automation" << std::endl;
}
