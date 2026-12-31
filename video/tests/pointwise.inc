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
				auto* cv = modulation.add("LumaProbe");
				chain.connect(cv, curvePanel->getInput(Curves::MIX_CV), LumaProbe::CV);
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

// A one-pixel stripe exposes a mask sampled in canvas instead of layer UVs.
// The live chain otherwise supplies all layers at the master resolution.
static void checkBlendPlusFit(RenderContext& ctx, std::ostream& log) {
	BlendPlus mixer;
	BlendPlusEvaluator evaluator(mixer);
	RenderTarget front, mask, target;
	for (Size size : {Size{8, 16}, Size{16, 8}}) {
		check(front.resize(size) && mask.resize(size), "Blend+ fit inputs");
		std::vector<float> pixels(size.width * size.height * 4, 1.f);
		auto upload = [&](Texture texture) {
			glBindTexture(GL_TEXTURE_2D, texture.id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size.width, size.height, GL_RGBA, GL_FLOAT, pixels.data());
		};
		upload(front.texture);
		for (int y = 0; y < size.height; ++y)
			for (int x = 0; x < size.width; ++x)
				pixels[4 * (y * size.width + x) + 3] = (size.width == 8 ? x : y) == 2 ? .5f : 0.f;
		upload(mask.texture);
		auto run = [&](bool reference) {
			pointwise::useReference = reference;
			auto frame = evaluator.composite(ctx, {16, 16}, {}, {front.texture, mask.texture, 1.f, 0}, target, .75f);
			check(!frame.error && frame.texture.id, "Blend+ fit output");
			std::vector<float> result(16 * 16 * 4);
			glBindTexture(GL_TEXTURE_2D, frame.texture.id);
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, result.data());
			check(glGetError() == GL_NO_ERROR, "Blend+ fit readback");
			return result;
		};
		auto reference = run(true);
		auto typed = run(false);
		comparePointwise({reference}, {typed}, "Blend+ fitted mask", log);
		for (int y = 0; y < 16; ++y)
			for (int x = 0; x < 16; ++x) {
				float expected = (size.width == 8 ? x : y) == 6 ? .375f : 0.f;
				check(std::abs(typed[4 * (y * 16 + x) + 3] - expected) < 1.f / 65535, "Blend+ mask position");
			}
	}
	log << "PASS Blend+ portrait and landscape mask coordinates" << std::endl;
}

static void checkBlendModeHistory(Module& mixer) {
	const int param = BlendPlus::MODE + BlendPlus::layers - 1;
	auto* history = APP->history;
	const int before = history->actionIndex;
	std::unique_ptr<ui::MenuItem> item(parameterMenuItem(mixer.id, param, 1, blendModes[1]));
	item->onAction(event::Action{});
	item->onAction(event::Action{});
	check(history->actionIndex == before + 1, "Blend+ duplicate mode selection");
	check(mixer.getParam(param).getValue() == 1.f, "Blend+ mode selection");
	history->undo();
	check(mixer.getParam(param).getValue() == 0.f, "Blend+ mode undo");
	history->redo();
	check(mixer.getParam(param).getValue() == 1.f, "Blend+ mode redo");
	history->undo();
}

// Both groups feed the master ahead of two direct layers. The first layer
// and the second group return through real inserts on the same mixer.
static void checkBlendPlusOperations(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	using B = BlendPlus;
	auto run = [&](bool reference, std::vector<std::vector<float>>& stages) {
		pointwise::useReference = reference;
		ChainFixture chain;
		auto* mixer = chain.add("BlendPlus");
		checkBlendModeHistory(*mixer->module);
		auto* background = chain.add("ColorSource");
		auto* color = chain.add("ColorSource");
		auto* pattern = chain.add("Pattern");
		auto* matte = chain.add("Key");
		auto* layerInsert = chain.add("Grade");
		auto* groupInsert = chain.add("Curves");
		auto& curves = *static_cast<Curves*>(groupInsert->module);
		curves.curves[0] = {{0.f,{1.f}}, {1.f,{0.f}}};
		++curves.revision;
		auto& p = mixer->module->params;
		background->module->params[ColorSource::GREEN].setValue(.1f);
		color->module->params[ColorSource::RED].setValue(.05f);
		color->module->params[ColorSource::ALPHA].setValue(.65f);
		pattern->module->params[Pattern::SPEED].setValue(0.f);
		layerInsert->module->params[4].setValue(1.f);
		size_t wires = 0;
		auto patch = [&](ModuleWidget* from, ModuleWidget* to, int port, int out = 0) {
			chain.connect(from, to->getInput(port), out);
			++wires;
		};
		patch(background, mixer, B::CHAIN);
		patch(pattern, matte, 0);
		for (int i = 0; i < B::layers; ++i) {
			patch(i % 2 ? pattern : color, mixer, 2 * i);
			if (i % 3 != 2)
				patch(i % 2 ? color : matte, mixer, 2 * i + 1);
			p[B::ROUTE + i].setValue(i < 3 ? B::GROUP_A : i < 6 ? B::GROUP_B : B::MAIN);
			p[i].setValue(.25f + .08f * i);
		}
		patch(mixer, layerInsert, 0, B::LAYER_SEND);
		patch(layerInsert, mixer, B::LAYER_RETURN);
		patch(mixer, groupInsert, Curves::VIDEO, B::BUS_SEND + 1);
		patch(groupInsert, mixer, B::BUS_RETURN + 1);
		chain.connect(mixer, input, B::MAIN_OUT);
		const auto id = mixer->module->id;
		std::vector<GraphOutput> probes{
			{id, B::LAYER_SEND}, {layerInsert->module->id, 0}, {id, B::DIRECT_OUT},
			{id, B::BUS_SEND}, {id, B::BUS_OUT}, {id, B::BUS_SEND + 1},
			{groupInsert->module->id, 0}, {id, B::BUS_OUT + 1}
		};
		return compareChain(chain, input, ctx, wires, [&](int frame) {
			for (int i = 0; i < B::layers; ++i)
				p[B::MODE + i].setValue((i + frame) % blendModes.size());
			p[B::master].setValue(.6f);
			p[B::BUS_OPACITY].setValue(.7f);
			p[B::BUS_OPACITY + 1].setValue(.4f);
			p[B::MUTE].setValue(frame == 1);
			p[B::BUS_MUTE + 1].setValue(frame == 2);
			p[B::BUS_TO_MAIN].setValue(frame != 3);
			p[B::SOLO + 1].setValue(frame == 4);
			p[B::BUS_SOLO + 1].setValue(frame == 5);
			p[B::MUTE + B::master].setValue(frame == 7);
			matte->module->params[0].setValue(.1f * frame);
			color->module->params[ColorSource::BLUE].setValue(.1f * frame);
		}, probes, true, 8, &stages);
	};
	std::vector<std::vector<float>> referenceStages, typedStages;
	auto reference = run(true, referenceStages);
	auto typed = run(false, typedStages);
	comparePointwise(referenceStages, typedStages, "Blend+ sends, inserts, direct and group outputs", log);
	comparePointwise(reference, typed, "Blend+ master", log);
	check(std::abs(typed[0][3] - .6f) < 1.f / 65535, "Blend+ master opacity");
	check(typed[4] != typed[5], "Blend+ layer and group solos identical");
	check(typedStages[0] != typedStages[1] && typedStages[5] != typedStages[6], "Blend+ inactive insert");
	for (float channel : typed.back()) check(channel == 0.f, "muted master not transparent");
	log << "PASS Blend+ vs GL, live and replay, eight layers, two groups, masks, layer and group inserts, "
		<< typed.size() << " outputs, " << typedStages.size() << " intermediate images" << std::endl;
}

// The same isolated graph runs twice with fresh modules, targets and caches.
// compareChain already checks each live image against its panel-free replay.
// Each graph runs twice with fresh caches. compareChain also records and
// replays every outlet after deleting the live modules.
static void checkFieldOperations(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	auto compare = [&](const char* name, auto run) {
		std::vector<std::vector<float>> expected, actual;
		pointwise::useReference = true;
		auto reference = run(expected);
		pointwise::useReference = false;
		auto typed = run(actual);
		comparePointwise(expected, actual, name, log);
		comparePointwise(reference, typed, name, log);
		check(typed.front() != typed.back(), "static field test output");
		log << "PASS " << name << " vs GL, live and replay, " << typed.size()
			<< " outputs, " << actual.size() << " intermediate images" << std::endl;
	};

	for (bool modulated : {false, true}) {
		compare(modulated ? "Voronoi field fallback" : "Voronoi seed reuse", [&](auto& stages) {
			ChainFixture chain;
			auto* noise = chain.add("Noise");
			auto& n = *static_cast<Noise*>(noise->module);
			if (modulated) {
				auto* field = chain.add("Pattern");
				chain.connect(field, noise->getInput(n.fieldPort(0)));
				n.cv[13].field.depth = .5f;
			}
			chain.connect(noise, input, 1);
			return compareChain(chain, input, ctx, modulated ? 1 : 0, [&](int i) {
				n.params[Noise::TYPE].setValue(i == 8 ? 1 : (i / 3) % 2 ? 8 : 3);
				n.params[Noise::TILE].setValue(i % 2);
				n.params[0].setValue(i >= 12 ? 128.f : 7.5f);
				n.params[2].setValue(2.f);
				n.params[6].setValue(-1.5f);
				n.params[7].setValue(i < 6 ? 57.f : 158.f);
				n.params[13].setValue(i >= 9 ? .25f : 0.f);
				n.params[14].setValue(i % 3 ? 0.f : 2.f);
			}, {{n.id, 0}}, true, 20, &stages);
		});
	}

	compare("Voronoi and edges / Distance Field", [&](auto& stages) {
		ChainFixture chain;
		auto* noise = chain.add("Noise");
		auto* field = chain.add("DistanceField");
		chain.connect(noise, field->getInput(0), 1);
		chain.connect(field, input);
		return compareChain(chain, input, ctx, 1, [&](int i) {
			noise->module->params[Noise::TYPE].setValue(i % 2 ? 8 : 3);
			noise->module->params[Noise::TILE].setValue((i / 2) % 2);
			noise->module->params[7].setValue(57 + i);
			field->module->params[DistanceField::TYPE].setValue(i % 3 ? 17 : 13);
			field->module->params[DistanceField::SECOND].setValue(i % 3 ? 13 : 17);
			field->module->params[DistanceField::OP].setValue(i % 4);
		}, {{noise->module->id, 0}, {noise->module->id, 1},
			{field->module->id, 3}}, true, 12, &stages);
	});

	compare("Pattern / Transfer Function / Video Quantizer", [&](auto& stages) {
		ChainFixture chain;
		auto* pattern = chain.add("Pattern");
		auto* transfer = chain.add("TransferFunction");
		auto* q = chain.add("VideoQuantizer");
		auto& t = *static_cast<TransferFunction*>(transfer->module);
		t.curves[0] = {{0.f,{1.f}}, {1.f,{0.f}}};
		++t.revision;
		t.cv[0].field.source = 3;
		t.cv[0].field.depth = .2f;
		chain.connect(pattern, transfer->getInput(0));
		chain.connect(pattern, transfer->getInput(t.fieldPort(3)));
		chain.connect(transfer, q->getInput(0));
		chain.connect(q, input, VideoQuantizer::FULL);
		return compareChain(chain, input, ctx, 3, [&](int i) {
			pattern->module->params[Pattern::SHAPE].setValue(i % 3);
			t.params[TransferFunction::MODE].setValue(i);
			t.params[1].setValue(-.25f + .05f * i);
			q->module->params[VideoQuantizer::CHANNEL].setValue(i % 6);
			q->module->params[VideoQuantizer::STEPS].setValue(3 + i);
			q->module->params[VideoQuantizer::GAIN].setValue(1.25f);
			q->module->params[VideoQuantizer::OFFSET].setValue(-.1f);
		}, {{pattern->module->id, 0}, {t.id, 0}, {q->module->id, 0}, {q->module->id, 1}}, true, 12, &stages);
	});

	compare("Coordinates / Noise / Interference Field / Color Synth", [&](auto& stages) {
		ChainFixture chain;
		auto* xy = chain.add("Coordinates");
		auto* noise = chain.add("Noise");
		auto* field = chain.add("InterferenceField");
		auto* synth = chain.add("ColorSynth");
		for (int i = 0; i < 2; ++i) {
			chain.connect(xy, noise->getInput(i), i);
			chain.connect(noise, field->getInput(i), i);
		}
		for (int i = 0; i < 4; ++i) chain.connect(field, synth->getInput(i), i);
		chain.connect(noise, synth->getInput(4), 1);
		chain.connect(xy, synth->getInput(5), 3);
		chain.connect(synth, input);
		return compareChain(chain, input, ctx, 10, [&](int i) {
			xy->module->params[Coordinates::TYPE].setValue(i % 5);
			xy->module->params[Coordinates::EDGE].setValue(i % 3);
			noise->module->params[Noise::TYPE].setValue(i * 4);
			noise->module->params[Noise::TILE].setValue(i % 2);
			noise->module->params[15].setValue(i % 2 ? 2.f : 0.f);
			field->module->params[InterferenceField::TYPE].setValue(i % 2);
			field->module->params[InterferenceField::A].setValue(i % 5);
			field->module->params[InterferenceField::B].setValue((i + 2) % 5);
			field->module->params[InterferenceField::COMBINE].setValue(i % 3);
			synth->module->params[ColorSynth::TYPE].setValue(i % 4);
			synth->module->params[ColorSynth::MAP0].setValue(i);
		}, {{xy->module->id, 0}, {xy->module->id, 1}, {xy->module->id, 2}, {xy->module->id, 3},
			{noise->module->id, 0}, {noise->module->id, 1}, {field->module->id, 0}, {field->module->id, 3},
			{synth->module->id, 1}, {synth->module->id, 2}}, true, 6, &stages);
	});

	for (bool scan : {false, true}) {
		compare(scan ? "Field Oscillator with FM" : "Field Oscillator", [&](auto& stages) {
			using O = FieldOscillator;
			ChainFixture chain;
			auto* osc = chain.add("FieldOscillator");
			auto* pattern = chain.add("Pattern");
			chain.connect(pattern, osc->getInput(O::PM));
			chain.connect(pattern, osc->getInput(O::TABLE));
			if (scan) chain.connect(pattern, osc->getInput(O::FM));
			chain.connect(osc, input);
			auto& p = osc->module->params;
			p[O::ANGLE].setValue(38.f);
			p[8].setValue(.35f);
			return compareChain(chain, input, ctx, scan ? 3 : 2, [&](int i) {
				p[O::MODE].setValue(i % 4);
				p[O::WAVE].setValue(i);
				p[O::WAVE_B].setValue(7 - i);
			}, {{osc->module->id, 1}, {osc->module->id, 2}, {osc->module->id, 3}}, true, 8, &stages);
		});
	}

	compare("Distance Field / SDF Boolean", [&](auto& stages) {
		ChainFixture chain;
		auto* a = chain.add("DistanceField");
		auto* b = chain.add("DistanceField");
		auto* op = chain.add("SdfBoolean");
		for (int i = 0; i < 4; ++i) chain.connect(i % 2 ? b : a, op->getInput(i), 3);
		chain.connect(op, input, 3);
		return compareChain(chain, input, ctx, 4, [&](int i) {
			a->module->params[DistanceField::TYPE].setValue(i);
			a->module->params[DistanceField::SECOND].setValue(9 - i);
			a->module->params[DistanceField::OP].setValue(i);
			a->module->params[DistanceField::FIT].setValue(i % 4);
			op->module->params[SdfBoolean::TYPE].setValue(i);
			op->module->params[SdfBoolean::OP_C].setValue((i + 1) % 8);
			op->module->params[SdfBoolean::OP_D].setValue((i + 3) % 8);
			op->module->params[SdfBoolean::FIT].setValue(i / 2);
			op->module->params[SdfBoolean::FINAL + 4].setValue(5.f * i);
		}, {{a->module->id, 0}, {a->module->id, 1}, {a->module->id, 2}, {a->module->id, 3},
			{op->module->id, 0}, {op->module->id, 1}, {op->module->id, 2}}, true, 8, &stages);
	});
}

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
				auto* cv = modulation.add("LumaProbe");
				chain.connect(cv, grade->getInput(ImageEffect<Pass::Grade>::firstCv + 1), LumaProbe::CV);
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
	checkBlendPlusFit(ctx, log);
	checkBlendPlusOperations(input, ctx, log);
	checkFieldOperations(input, ctx, log);
}
