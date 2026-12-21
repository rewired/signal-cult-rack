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
		auto compare = [&](const auto& expected, const auto& actual, const char* stage) {
			check(expected.size() == actual.size() && !actual.empty(), "missing comparison images");
			for (size_t i = 0; i < actual.size(); ++i) {
				const auto& a = expected[i];
				const auto& b = actual[i];
				check(a.size() == b.size(), "image dimensions");
				std::vector<float> difference(a.size());
				for (size_t j = 0; j < a.size(); ++j)
					difference[j] = std::abs(a[j] - b[j]);
				if (std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) != 0) {
					log << stage << " masked=" << masked << " image=" << i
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
		};
		compare(referenceStages, typedStages, "Grade/Key");
		compare(reference, typed, "Blend");
		// White at unity grade passes a hard key and a zero mix unchanged.
		for (float value : typed.front()) check(value == 1.f, "expected opaque white");
		if (masked) {
			check(typedStages[1][0] == 1.f && typedStages[3][0] == 0.f && typedStages[3][3] == 1.f,
				"Key must account for source alpha and output an opaque mask");
		}
		log << "PASS pointwise GL reference vs typed, live and replay, masked=" << masked
			<< ", " << typed.size() << " outputs, " << typedStages.size() << " intermediate images" << std::endl;
	}
}
