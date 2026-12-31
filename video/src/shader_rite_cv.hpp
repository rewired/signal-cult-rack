#pragma once

#include "shader_rite.hpp"

namespace video {

// 16 HP chainable expander docked to the right of Shader Rite (or another Shader Rite CV).
// Up to 4 units can be chained for +32 CV inputs (iParam[8..39]) and +32 CV outputs (mainCV 0..31).
struct ShaderRiteCV : StyledModule {
	enum ParamIds {
		P0, P1, P2, P3, P4, P5, P6, P7,
		P0_CV, P1_CV, P2_CV, P3_CV, P4_CV, P5_CV, P6_CV, P7_CV,
		NUM_PARAMS
	};
	enum InputIds {
		IN0, IN1, IN2, IN3, IN4, IN5, IN6, IN7,
		NUM_INPUTS
	};
	enum OutputIds {
		OUT0, OUT1, OUT2, OUT3, OUT4, OUT5, OUT6, OUT7,
		NUM_OUTPUTS
	};
	enum RangeMode {
		RANGE_UNI_10V = 0,     // 0..1 -> 0..+10 V
		RANGE_BI_5V = 1,       // 0..1 -> -5..+5 V
		RANGE_SIGNED_10V = 2   // -1..+1 -> -10..+10 V
	};
	enum SmoothMode {
		SMOOTH_OFF = 0,
		SMOOTH_FAST = 1,       // ~15 ms
		SMOOTH_MEDIUM = 2,     // ~45 ms
		SMOOTH_SLOW = 3        // ~120 ms
	};

	static inline constexpr const char* rangeShortLabels[3] = {"0..10V", "\u00b15V", "\u00b110V"};
	static inline constexpr const char* rangeMenuLabels[3] = {
		"0..10 V (unipolar 0..1)",
		"\u00b15 V (bipolar 0..1 \u2192 \u22125..+5 V)",
		"\u00b110 V (signed \u22121..+1 \u2192 \u221210..+10 V)"
	};
	static inline constexpr const char* smoothMenuLabels[4] = {
		"Off (raw frame steps)",
		"Fast (~15 ms)",
		"Medium (~45 ms)",
		"Slow (~120 ms)"
	};

	std::atomic<int> bankIndex{0}; // 1..4 when docked in valid chain, 0 = undocked, >4 = over limit
	std::atomic<int> rangeMode{RANGE_UNI_10V};
	std::atomic<int> smoothMode{SMOOTH_FAST};
	std::array<std::atomic<bool>, 8> connected{};
	std::array<std::atomic<float>, 8> volts{};
	std::array<float, 8> smoothedOut{};
	float lastSampleTime = 0.f;
	int lastSmoothMode = -1;
	float cachedAlpha = 1.f;
	dsp::ClockDivider uiDivider;

	ShaderRiteUpMsg upBuf[2]{};
	ShaderRiteDownMsg downBuf[2]{};

	ShaderRiteCV() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		for (int i = 0; i < 8; ++i) {
			const std::string name = string::f("Expander Param %d", i + 1);
			configParam(P0 + i, 0.f, 1.f, 0.5f, name, "%", 0.f, 100.f);
			configParam(P0_CV + i, -1.f, 1.f, 0.f, name + " CV influence", "%", 0.f, 100.f);
			configInput(IN0 + i, name + (i ? " CV" : " CV (poly channels 1-8)"));
			configOutput(OUT0 + i, string::f("Shader CV output %d", i + 1));
			connected[i].store(false, std::memory_order_relaxed);
			volts[i].store(0.f, std::memory_order_relaxed);
		}
		leftExpander.producerMessage = &downBuf[0];
		leftExpander.consumerMessage = &downBuf[1];
		rightExpander.producerMessage = &upBuf[0];
		rightExpander.consumerMessage = &upBuf[1];
		uiDivider.setDivision(16);
	}

	void setRangeMode(int next) {
		rangeMode.store(clamp(next, 0, 2), std::memory_order_relaxed);
		++*takeRevision;
	}

	void editRangeMode(int next) {
		const int before = rangeMode.load(std::memory_order_relaxed);
		next = clamp(next, 0, 2);
		if (before == next) return;
		setRangeMode(next);
		sc::pushPropertyAction<ShaderRiteCV, int>(this, "change Shader Rite CV output range", before, next,
			[](ShaderRiteCV* m, int v) { m->setRangeMode(v); });
	}

	void setSmoothMode(int next) {
		smoothMode.store(clamp(next, 0, 3), std::memory_order_relaxed);
		++*takeRevision;
	}

	void editSmoothMode(int next) {
		const int before = smoothMode.load(std::memory_order_relaxed);
		next = clamp(next, 0, 3);
		if (before == next) return;
		setSmoothMode(next);
		sc::pushPropertyAction<ShaderRiteCV, int>(this, "change Shader Rite CV smoothing", before, next,
			[](ShaderRiteCV* m, int v) { m->setSmoothMode(v); });
	}

	void onReset(const ResetEvent& e) override {
		StyledModule::onReset(e);
		setRangeMode(RANGE_UNI_10V);
		setSmoothMode(SMOOTH_FAST);
	}

	float evalNorm(int i, float v) {
		const float safe = std::isfinite(v) ? v : 0.f;
		return clamp(params[P0 + i].getValue() +
			clamp(safe * 0.1f, -1.f, 1.f) * params[P0_CV + i].getValue(), 0.f, 1.f);
	}

	sc::ui::CvKnobVisualState visual(int i) {
		sc::ui::CvKnobVisualState st;
		st.baseNorm = clamp(params[P0 + i].getValue(), 0.f, 1.f);
		const auto range = sc::ui::evaluateCvModulation(st.baseNorm, params[P0_CV + i].getValue(),
			volts[i].load(std::memory_order_relaxed), -10.f, 10.f, false);
		st.cvConnected = connected[i].load(std::memory_order_relaxed);
		st.spanLow = range.spanLow;
		st.spanHigh = range.spanHigh;
		st.liveNorm = range.liveNorm;
		return st;
	}

	void onExpanderChange(const ExpanderChangeEvent& e) override {
		StyledModule::onExpanderChange(e);
		routingChanged();
	}

	static bool isShaderRiteHostOrCv(const engine::Module* m) {
		return m && m->model && m->model->plugin == pluginInstance &&
			(m->model->slug == "ShaderRite" || m->model->slug == "ShaderRiteCV");
	}
	static bool isShaderRiteCv(const engine::Module* m) {
		return m && m->model && m->model->plugin == pluginInstance && m->model->slug == "ShaderRiteCV";
	}

	void processBypass(const ProcessArgs&) override {
		bankIndex.store(0, std::memory_order_relaxed);
		for (int i = 0; i < 8; ++i) {
			smoothedOut[i] = 0.f;
			outputs[OUT0 + i].setVoltage(0.f);
		}
		if (isShaderRiteCv(rightExpander.module) && rightExpander.module->leftExpander.producerMessage) {
			auto* nextDown = static_cast<ShaderRiteDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			*nextDown = ShaderRiteDownMsg{};
			rightExpander.module->leftExpander.messageFlipRequested = true;
		}
		if (isShaderRiteHostOrCv(leftExpander.module) && leftExpander.module->rightExpander.producerMessage) {
			auto* upOut = static_cast<ShaderRiteUpMsg*>(leftExpander.module->rightExpander.producerMessage);
			upOut->magic = ShaderRiteUpMsg::kMagic;
			upOut->bankCount = 0;
			upOut->cvOutMask = 0;
			std::fill_n(upOut->params, kShaderRiteMaxCvOuts, 0.f);
			leftExpander.module->rightExpander.messageFlipRequested = true;
		}
	}

	void process(const ProcessArgs& args) override {
		const bool uiTick = uiDivider.process();

		// 1. Sample local 8 CV inputs and check connected local CV outputs
		float localParams[8]{};
		uint32_t localOutMask = 0;
		for (int i = 0; i < 8; ++i) {
			bool conn;
			const float v = shaderBankVoltage(&inputs[IN0], i, conn);
			if (uiTick) {
				connected[i].store(conn, std::memory_order_relaxed);
				volts[i].store(v, std::memory_order_relaxed);
			}
			localParams[i] = evalNorm(i, v);
			if (outputs[OUT0 + i].isConnected()) localOutMask |= (1u << i);
		}

		// 2. Downstream (Left -> Right): receive bank index & CV outputs from non-bypassed left neighbor
		int myBank = 0;
		ShaderRiteDownMsg downIn{};
		if (isShaderRiteHostOrCv(leftExpander.module) && !leftExpander.module->isBypassed() && leftExpander.consumerMessage) {
			const auto* msg = static_cast<const ShaderRiteDownMsg*>(leftExpander.consumerMessage);
			if (msg->magic == ShaderRiteDownMsg::kMagic && msg->bankIndex > 0) {
				downIn = *msg;
				myBank = downIn.bankIndex;
			}
		}
		bankIndex.store(myBank, std::memory_order_relaxed);

		// Forward downstream to right ShaderRiteCV if docked
		if (isShaderRiteCv(rightExpander.module) && rightExpander.module->leftExpander.producerMessage) {
			auto* nextDown = static_cast<ShaderRiteDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			if (myBank > 0 && myBank < kShaderRiteMaxBanks + 1) {
				*nextDown = downIn;
				nextDown->bankIndex = myBank + 1;
			} else {
				*nextDown = ShaderRiteDownMsg{};
			}
			rightExpander.module->leftExpander.messageFlipRequested = true;
		}

		// 3. Drive local 8 CV outputs with cached slew smoothing coefficient
		const int rMode = rangeMode.load(std::memory_order_relaxed);
		const int sMode = smoothMode.load(std::memory_order_relaxed);
		if (sMode != lastSmoothMode || args.sampleTime != lastSampleTime) {
			static constexpr float kTau[4] = {0.f, 0.015f, 0.045f, 0.120f};
			cachedAlpha = sMode == SMOOTH_OFF ? 1.f
				: (1.f - std::exp(-args.sampleTime / kTau[clamp(sMode, 1, 3)]));
			lastSmoothMode = sMode;
			lastSampleTime = args.sampleTime;
		}
		const float alpha = cachedAlpha;

		if (myBank >= 1 && myBank <= kShaderRiteMaxBanks) {
			const int baseCh = (myBank - 1) * 8;
			for (int i = 0; i < 8; ++i) {
				const float raw = downIn.cvOutputs[baseCh + i];
				float targetV = 0.f;
				if (rMode == RANGE_UNI_10V) targetV = clamp(raw, 0.f, 1.f) * 10.f;
				else if (rMode == RANGE_BI_5V) targetV = (clamp(raw, 0.f, 1.f) * 2.f - 1.f) * 5.f;
				else targetV = clamp(raw, -1.f, 1.f) * 10.f;
				smoothedOut[i] += alpha * (targetV - smoothedOut[i]);
				outputs[OUT0 + i].setVoltage(smoothedOut[i]);
			}
		} else {
			for (int i = 0; i < 8; ++i) {
				smoothedOut[i] = 0.f;
				outputs[OUT0 + i].setVoltage(0.f);
			}
		}

		// 4. Upstream (Right -> Left): merge non-bypassed right neighbor's ShaderRiteUpMsg with our own 8 params & output mask
		if (isShaderRiteHostOrCv(leftExpander.module) && leftExpander.module->rightExpander.producerMessage) {
			auto* upOut = static_cast<ShaderRiteUpMsg*>(leftExpander.module->rightExpander.producerMessage);
			upOut->magic = ShaderRiteUpMsg::kMagic;
			int totalBanks = 1;
			uint32_t mergedMask = localOutMask;
			for (int i = 0; i < 8; ++i) upOut->params[i] = localParams[i];
			for (int i = 8; i < kShaderRiteMaxCvOuts; ++i) upOut->params[i] = 0.f;

			if (isShaderRiteCv(rightExpander.module) && !rightExpander.module->isBypassed() && rightExpander.consumerMessage) {
				const auto* rMsg = static_cast<const ShaderRiteUpMsg*>(rightExpander.consumerMessage);
				if (rMsg->magic == ShaderRiteUpMsg::kMagic && rMsg->bankCount > 0) {
					const int rightBanks = clamp(rMsg->bankCount, 0, kShaderRiteMaxBanks - 1);
					totalBanks = 1 + rightBanks;
					for (int i = 0; i < rightBanks * 8; ++i)
						upOut->params[8 + i] = rMsg->params[i];
					mergedMask |= (rMsg->cvOutMask << 8);
				}
			}
			upOut->bankCount = totalBanks;
			upOut->cvOutMask = mergedMask;
			leftExpander.module->rightExpander.messageFlipRequested = true;
		}
	}

	json_t* dataToJson() override {
		json_t* root = StyledModule::dataToJson();
		json_object_set_new(root, "rangeMode", json_integer(rangeMode.load(std::memory_order_relaxed)));
		json_object_set_new(root, "smoothMode", json_integer(smoothMode.load(std::memory_order_relaxed)));
		return root;
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		if (!root) return;
		if (json_t* v = json_object_get(root, "rangeMode"); json_is_integer(v))
			rangeMode.store(clamp(int(json_integer_value(v)), 0, 2), std::memory_order_relaxed);
		if (json_t* v = json_object_get(root, "smoothMode"); json_is_integer(v))
			smoothMode.store(clamp(int(json_integer_value(v)), 0, 3), std::memory_order_relaxed);
	}
};

struct ShaderRiteCVPanel : Panel {
	struct DynamicParamLabel : widget::TransparentWidget {
		ShaderRiteCV* source = nullptr;
		int row = 0;
		DynamicParamLabel(Vec centerLeft, ShaderRiteCV* m, int r) : source(m), row(r) {
			box.pos = centerLeft.minus(Vec(0.f, 7.f));
			box.size = Vec(64.f, 14.f);
		}
		void draw(const DrawArgs& args) override {
			const int b = source ? source->bankIndex.load(std::memory_order_relaxed) : 0;
			std::string txt;
			if (b >= 1 && b <= kShaderRiteMaxBanks)
				txt = string::f("P%d", 8 * b + row + 1);
			else
				txt = string::f("+%d", row + 1);
			drawText(args.vg, {0.f, 7.f}, txt, 10.5f, NVG_ALIGN_LEFT, panelInk());
		}
	};

	struct DynamicOutLabel : widget::TransparentWidget {
		ShaderRiteCV* source = nullptr;
		int row = 0;
		DynamicOutLabel(Vec center, ShaderRiteCV* m, int r) : source(m), row(r) {
			box.pos = center.minus(Vec(12.f, 7.f));
			box.size = Vec(24.f, 14.f);
		}
		void draw(const DrawArgs& args) override {
			const int b = source ? source->bankIndex.load(std::memory_order_relaxed) : 0;
			const int idx = (b >= 1 && b <= kShaderRiteMaxBanks) ? ((b - 1) * 8 + row + 1) : (row + 1);
			drawText(args.vg, {12.f, 7.f}, string::f("O%d", idx), 8.2f, NVG_ALIGN_CENTER, outputInk());
		}
	};

	struct ChainBadge : widget::TransparentWidget {
		ShaderRiteCV* source = nullptr;
		ChainBadge(Vec pos, Vec size, ShaderRiteCV* m) : source(m) { box = {pos, size}; }
		void draw(const DrawArgs& args) override {
			const int b = source ? source->bankIndex.load(std::memory_order_relaxed) : 0;
			const bool ok = b >= 1 && b <= kShaderRiteMaxBanks;
			const float cy = box.size.y * 0.5f;
			nvgBeginPath(args.vg);
			nvgCircle(args.vg, 10.f, cy, 3.2f);
			nvgFillColor(args.vg, ok ? brandRed(true) : themed(0x7c7c80, 0x62646b));
			nvgFill(args.vg);
			std::string msg = ok
				? string::f("BANK %d \u00b7 P%d\u2013P%d", b, 8 * b + 1, 8 * b + 8)
				: (b > kShaderRiteMaxBanks ? "MAX 4 BANKS" : "DOCK RIGHT OF SHADER");
			drawText(args.vg, {19.f, cy + 0.5f}, msg, 7.8f, NVG_ALIGN_LEFT,
				ok ? rgb(0xf4f3ef) : themed(0xb2b2b6, 0x8f929b), "Nunito-Bold.ttf");
		}
	};

	explicit ShaderRiteCVPanel(ShaderRiteCV* m) : Panel(m, 16, "Shader Rite CV") {
		// Left/center 3+3+2 CV Input banks (x=12..166, w=154)
		addChild(new Section({{inset, 46.f}, {154.f, 99.f}}, Section::Controls, 3));
		addChild(new Section({{inset, 152.f}, {154.f, 99.f}}, Section::Controls, 3));
		addChild(new Section({{inset, 258.f}, {154.f, 66.f}}, Section::Controls, 2));

		// Right contrasting 3+3+2 CV Output surface (x=172..228, w=56)
		addChild(new Section({{172.f, 46.f}, {56.f, 99.f}}, Section::OutputArea));
		addChild(new Section({{172.f, 152.f}, {56.f, 99.f}}, Section::OutputArea));
		addChild(new Section({{172.f, 258.f}, {56.f, 66.f}}, Section::OutputArea));

		auto accentFn = []() -> const sc::AccentSpec& { return sc::kSignalCultRed; };
		constexpr float rowY[8] = {62.5f, 95.5f, 128.5f, 168.5f, 201.5f, 234.5f, 274.5f, 307.5f};
		for (int i = 0; i < 8; ++i) {
			addInput(createInputCentered<CvPort>({31.f, rowY[i]}, m, ShaderRiteCV::IN0 + i));
			auto knobs = sc::ui::addCvKnobPair(*this, {147.f, rowY[i]}, m, ShaderRiteCV::P0 + i, ShaderRiteCV::P0_CV + i,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accentFn);
			registerCvRow(getInput(ShaderRiteCV::IN0 + i), 147.f, knobs);
			addChild(new DynamicParamLabel({49.f, rowY[i]}, m, i));

			addChild(new DynamicOutLabel({183.f, rowY[i]}, m, i));
			addOutput(createOutputCentered<CvPort>({208.f, rowY[i]}, m, ShaderRiteCV::OUT0 + i));
		}

		// Bottom glass chain badge + range toggle button
		addChild(new Section({{inset, 330.f}, {154.f, 20.f}}, Section::Glass));
		addChild(new ChainBadge({inset, 330.f}, {154.f, 20.f}, m));

		auto* rangeBtn = new Choice;
		rangeBtn->box = {{172.f, 330.f}, {56.f, 20.f}};
		rangeBtn->menuIndicator = false;
		rangeBtn->label = [m] {
			const int r = m ? m->rangeMode.load(std::memory_order_relaxed) : 0;
			return std::string(ShaderRiteCV::rangeShortLabels[clamp(r, 0, 2)]);
		};
		rangeBtn->open = [id = m ? m->id : -1] {
			if (auto* mod = sc::findModule<ShaderRiteCV>(id)) {
				const int cur = mod->rangeMode.load(std::memory_order_relaxed);
				mod->editRangeMode((cur + 1) % 3);
			}
		};
		addChild(rangeBtn);
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		auto* m = static_cast<ShaderRiteCV*>(module);
		if (!m) return;
		const int64_t id = m->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("CV output range",
			ShaderRiteCV::rangeShortLabels[clamp(m->rangeMode.load(std::memory_order_relaxed), 0, 2)],
			[id](ui::Menu* sub) {
				for (int i = 0; i < 3; ++i) {
					sub->addChild(createCheckMenuItem(ShaderRiteCV::rangeMenuLabels[i], "",
						[id, i] { auto* mod = sc::findModule<ShaderRiteCV>(id); return mod && mod->rangeMode.load(std::memory_order_relaxed) == i; },
						[id, i] { if (auto* mod = sc::findModule<ShaderRiteCV>(id)) mod->editRangeMode(i); }));
				}
			}));
		menu->addChild(createSubmenuItem("CV output smoothing",
			ShaderRiteCV::smoothMenuLabels[clamp(m->smoothMode.load(std::memory_order_relaxed), 0, 3)],
			[id](ui::Menu* sub) {
				for (int i = 0; i < 4; ++i) {
					sub->addChild(createCheckMenuItem(ShaderRiteCV::smoothMenuLabels[i], "",
						[id, i] { auto* mod = sc::findModule<ShaderRiteCV>(id); return mod && mod->smoothMode.load(std::memory_order_relaxed) == i; },
						[id, i] { if (auto* mod = sc::findModule<ShaderRiteCV>(id)) mod->editSmoothMode(i); }));
				}
			}));
	}
};

} // namespace video
