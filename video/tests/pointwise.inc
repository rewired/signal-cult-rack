static void comparePointwise(const std::vector<std::vector<float>>& expected,
		const std::vector<std::vector<float>>& actual, const char* stage, std::ostream& log) {
	check(expected.size() == actual.size() && !actual.empty(), "missing comparison images");
	for (size_t i = 0; i < actual.size(); ++i) {
		const auto& a = expected[i];
		const auto& b = actual[i];
		check(a.size() == b.size(), "image dimensions");
		std::vector<float> difference(a.size());
		for (size_t j = 0; j < a.size(); ++j)
			difference[j] = std::abs(a[j] - b[j]);
		if (std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) != 0) {
			log << stage << " image=" << i
				<< " max abs error=" << *std::max_element(difference.begin(), difference.end()) << std::endl;
			auto save = [](const char* name, const std::vector<float>& data) {
				std::ofstream dump(asset::user(std::string("pointwise-") + name + ".rgba32f"), std::ios::binary);
				dump.write(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(float));
			};
			save("reference", a);
			save("typed", b);
			save("difference", difference);
			throw std::runtime_error("pointwise reference mismatch");
		}
	}
}

// A complete RGBA graph and a graph with missing second and alpha inputs.
// The live color also drives a ramp stop, so the shared source must be stable.
static void checkToneOperations(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	for (bool partial : {false, true}) {
		auto run = [&](bool reference, std::vector<std::vector<float>>& stages) {
			pointwise::useReference = reference;
			ChainFixture modulation, chain;
			auto* color = chain.add("ColorSource");
			auto* split = chain.add("ChannelSplit");
			auto* join = chain.add("ChannelJoin");
			auto* curvePanel = chain.add("Curves");
			auto* rampPanel = chain.add("ColorRamp");
			auto& curves = *static_cast<Curves*>(curvePanel->module);
			auto& ramp = *static_cast<ColorRamp*>(rampPanel->module);
			curves.curves[0] = {{0.f,{1.f}}, {1.f,{0.f}}};
			curves.curves[4] = {{0.f,{.2f}}, {1.f,{.8f}}};
			++curves.revision;
			ramp.stops[1].value = {.1f,.8f,.3f,.4f};
			++ramp.revision;
			chain.connect(color, split->getInput(0));
			std::vector<GraphOutput> probes{{color->module->id, 0}};
			for (int c = 0; c < 4; ++c) {
				if (partial && (c == 1 || c == 3)) continue;
				chain.connect(split, join->getInput(c), c);
				probes.push_back({split->module->id, c});
			}
			chain.connect(join, curvePanel->getInput(Curves::VIDEO));
			chain.connect(curvePanel, rampPanel->getInput(ColorRamp::VIDEO));
			chain.connect(color, rampPanel->getInput(ColorRamp::FIRST_STOP_COLOR));
			chain.connect(rampPanel, input);
			probes.push_back({join->module->id, 0});
			probes.push_back({curves.id, 0});
			if (partial) {
				auto* cv = modulation.add("VideoToSignal");
				chain.connect(cv, curvePanel->getInput(Curves::MIX_CV), VideoToSignal::CV);
			}
			return compareChain(chain, input, ctx, partial ? 6 : 8, [&](int i) {
				auto& p = color->module->params;
				p[ColorSource::MODE].setValue(i % 4);
				p[ColorSource::RED].setValue(.2f);
				p[ColorSource::GREEN].setValue(.4f);
				p[ColorSource::BLUE].setValue(.8f);
				p[ColorSource::ALPHA].setValue(i == 1 ? 0.f : i == 2 ? 1.f : .6f);
				p[ColorSource::HUE].setValue(i / 8.f);
				p[ColorSource::A_COMPONENT].setValue(-30.f);
				split->module->params[ChannelModule::SPACE].setValue(i % 4);
				join->module->params[ChannelModule::SPACE].setValue(i < 4 ? i : (i + 2) % 4);
				curves.params[Curves::MIX].setValue(i == 0 ? 0.f : i == 2 ? .5f : 1.f);
				if (partial) {
					auto& cv = curves.inputs[Curves::MIX_CV];
					cv.channels = 1;
					cv.setVoltage(float(i + 2));
				}
				ramp.params[ColorRamp::MIX].setValue(i < 2 ? 0.f : i == 3 ? .5f : 1.f);
				ramp.params[ColorRamp::SOURCE].setValue(i % 5);
				ramp.params[ColorRamp::INTERPOLATION].setValue(i % 3);
				ramp.params[ColorRamp::REVERSE].setValue(i & 1);
				ramp.params[ColorRamp::OFFSET].setValue((i - 4) * .1f);
				ramp.params[ColorRamp::TRANSFER].setValue(i >= 6);
				ramp.params[ColorRamp::HUE].setValue(i / 8.f);
				ramp.params[ColorRamp::CONTRAST].setValue(1.25f);
			}, probes, false, 8, &stages);
		};
		std::vector<std::vector<float>> referenceStages, typedStages;
		auto reference = run(true, referenceStages);
		auto typed = run(false, typedStages);
		comparePointwise(referenceStages, typedStages, partial ? "Partial channels" : "Full channels", log);
		comparePointwise(reference, typed, partial ? "Partial ramp" : "Full ramp", log);
		const float expected[] = {.2f, partial ? 0.f : .4f, .8f, partial ? 1.f : .6f};
		for (int c = 0; c < 4; ++c)
			check(std::abs(typed[0][c] - expected[c]) < .5f / 65535, "Channel Join defaults");
		log << "PASS Color Source, Split, Join, Curves and Ramp vs GL, live and replay, partial="
			<< partial << ", " << typed.size() << " outputs, " << typedStages.size() << " intermediate images" << std::endl;
	}
}

// The same isolated graph runs twice with fresh modules, targets and caches.
// compareChain already checks each live image against its panel-free replay.
static void checkPointwise(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	struct Restore {
		bool prior = pointwise::useReference;
		~Restore() { pointwise::useReference = prior; }
	} restore;
	using B = ImageEffect<Pass::Blend>;
	constexpr int count = 16;
	check(blendModes.size() == blendModeLabels.size() && blendModes.size() < count, "blend mode coverage");
	for (bool masked : {false, true}) {
		auto run = [&](bool reference, std::vector<std::vector<float>>& stages) {
			pointwise::useReference = reference;
			ChainFixture modulation, chain;
			auto* a = chain.add("ColorSource");
			auto* b = chain.add("Pattern");
			auto* grade = chain.add("Grade");
			auto* blend = chain.add("Blend");
			chain.connect(a, grade->getInput(0));
			chain.connect(grade, blend->getInput(B::image));
			chain.connect(b, blend->getInput(B::secondary));
			std::vector<GraphOutput> probes{{grade->module->id, 0}};
			ModuleWidget* key = nullptr;
			if (masked) {
				key = chain.add("Key");
				// Rack propagates this CV in normal use. Supply the lane explicitly
				// in the manual sample loop and let the take record it.
				auto* cv = modulation.add("VideoToSignal");
				chain.connect(cv, grade->getInput(ImageEffect<Pass::Grade>::firstCv + 1), VideoToSignal::CV);
				chain.connect(grade, key->getInput(0));
				chain.connect(key, blend->getInput(B::mask));
				probes.push_back({key->module->id, 0});
			}
			chain.connect(blend, input);
			return compareChain(chain, input, ctx, masked ? 5 : 3, [&](int i) {
				auto& color = a->module->params;
				color[ColorSource::RED].setValue(1.f);
				color[ColorSource::GREEN].setValue(i ? .27f : 1.f);
				color[ColorSource::BLUE].setValue(i ? .61f : 1.f);
				color[ColorSource::ALPHA].setValue(i == 1 ? 0.f : i % 2 ? .75f : 1.f);
				b->module->params[Pattern::SPEED].setValue(0.f);
				auto& g = grade->module->params;
				g[0].setValue((i % 3) * .5f);
				g[1].setValue(i ? (i - 8) * 22.f : 0.f);
				g[2].setValue(i ? (i % 4) * .6f : 1.f);
				g[3].setValue(i ? (i % 5) * .75f : 1.f);
				g[4].setValue(i & 1);
				if (key) {
					auto& hue = grade->module->inputs[ImageEffect<Pass::Grade>::firstCv + 1];
					hue.channels = 1;
					hue.setVoltage(i ? float(i % 11) : 5.f);
					auto& k = key->module->params;
					k[0].setValue(i == 0 ? .5f : (i % 5) * .25f);
					k[1].setValue(i > 1 && i % 3 ? .7f : 0.f);
					k[2].setValue((i >> 1) & 1);
				}
				auto& mix = blend->module->params;
				mix[0].setValue(i == 0 ? 0.f : i == 1 ? 1.f : .63f);
				mix[B::blendModeParam].setValue(i % blendModes.size());
				mix[B::swapParam].setValue((i & 1) != 0);
			}, probes, false, count, &stages);
		};
		std::vector<std::vector<float>> referenceStages, typedStages;
		auto reference = run(true, referenceStages);
		auto typed = run(false, typedStages);
		comparePointwise(referenceStages, typedStages, masked ? "Grade/Key" : "Grade", log);
		comparePointwise(reference, typed, masked ? "Masked Blend" : "Blend", log);
		// White at unity grade passes a hard key and a zero mix unchanged.
		for (float value : typed.front()) check(value == 1.f, "expected opaque white");
		if (masked) {
			check(typedStages[1][0] == 1.f && typedStages[3][0] == 0.f && typedStages[3][3] == 1.f,
				"Key must account for source alpha and output an opaque mask");
		}
		log << "PASS pointwise GL reference vs typed, live and replay, masked=" << masked
			<< ", " << typed.size() << " outputs, " << typedStages.size() << " intermediate images" << std::endl;
	}
	checkToneOperations(input, ctx, log);
}
