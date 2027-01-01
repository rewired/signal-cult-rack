#pragma once
#include "sdf_contours.hpp"

namespace video {

struct SdfToVec : VectorControls<5> {
	enum { LEVEL, MINIMUM, PICK_A, PICK_B, MIX, MODE = 10, ROUTE };
	inline static const std::vector<std::string> modes{"All", "Pick A", "Morph A/B", "Morph All"};
	SdfToVec() : VectorControls({{
		{"Level", -5.f, 5.f, 0.f},
		{"Minimum length", 0.f, 2.f, .015f},
		{"ID A", 0.f, 1.f, 0.f},
		{"ID B", 0.f, 1.f, 1.f},
		{"Mix", 0.f, 1.f, .5f}
	}}, false, false, false, {}, 2, 1) {
		configInput(vecIn, "Signed distance field");
		// Keep MODE's 0..2 range for existing normalized PatchMaster maps.
		configSwitch(MODE, 0, 2, 0, "Contours", {"All", "Pick A", "Morph"});
		configSwitch(ROUTE, 0, 1, 0, "Morph route", {"A/B", "All IDs"});
		paramQuantities[LEVEL]->unit = " V";
	}
	int mode() {
		const int base = clamp(int(std::round(params[MODE].getValue())),0,2);
		return base == 2 && params[ROUTE].getValue() >= .5f ? 3 : base;
	}

	void selectMode(int index) {
		if (mode() == index) return;
		auto* group = new history::ComplexAction;
		group->name = "change contour mode";
		auto set = [&](int id, float value) {
			float old = params[id].getValue();
			if (old == value) return;
			auto* change = new history::ParamChange;
			change->moduleId = this->id;
			change->paramId = id;
			change->oldValue = old;
			change->newValue = value;
			params[id].setValue(value);
			group->push(change);
		};
		if (index >= 2) set(ROUTE, index == 3 ? 1.f : 0.f);
		set(MODE, std::min(index, 2));
		APP->history->push(group);
	}
	size_t pick(int row, size_t count) {
		return count ? size_t(std::round(value(row)*(count-1))) : 0;
	}
};

struct SdfToVecState : VectorState {
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port == SdfToVec::vecIn; }
	std::vector<float> pixels;
	std::vector<contours::Curve> curves;
	uint64_t sampled = 0, revision = 0;
	float level = 0, minimum = 0;

	void releaseState() override {
		VectorState::releaseState();
		curves.clear();
		pixels.clear();
		sampled = revision = 0;
	}
	Frame evaluateVector(const RenderContext& context, int, const scv::Scene*) override {
		auto& m = *static_cast<SdfToVec*>(module);
		auto source = readGraphInput(getInput(SdfToVec::vecIn), context, nullptr);
		if (source.error || !source.texture.id) {
			releaseState();
			return source.error ? source : Frame{{}, "Connect a DIST output"};
		}
		const auto size = source.texture.size;
		const double aspect = double(size.width)/std::max(1,size.height);
		const int w = clamp(int(std::round(320.*std::min(1.,aspect))), 2, 320);
		const int h = clamp(int(std::round(320./std::max(1.,aspect))), 2, 320);
		const float nextLevel = m.value(SdfToVec::LEVEL)*.1f+.5f;
		const float nextMinimum = m.value(SdfToVec::MINIMUM);
		// Read native graph data on the render thread. ID automation can
		// reuse the same contours without another framebuffer read.
		if (!source.version || source.version != sampled) {
			ScopedGlState guard;
			auto& target = targets[0];
			if (!target.resize({w,h}, GL_RGBA16))
				return {{}, "Contour sampling buffer unavailable"};
			glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
			glViewport(0,0,w,h);
			context.program.draw(Pass::ReadRaster, {w,h}, source.texture);
			pixels.resize(w*h);
			TightPack pack;
			glReadPixels(0,0,w,h,GL_RED,GL_FLOAT,pixels.data());
			sampled = source.version;
			revision = 0;
		}
		if (!revision || level != nextLevel || minimum != nextMinimum) {
			curves = contours::trace(pixels,w,h,aspect,nextLevel,nextMinimum);
			level = nextLevel;
			minimum = nextMinimum;
			revision = contentVersion();
		}
		int mode = m.mode();
		contours::MorphPosition pos;
		if (mode == 3) {
			pos = contours::morphPosition(curves.size(), m.value(SdfToVec::MIX));
		} else if (mode != 0) {
			pos.a = m.pick(SdfToVec::PICK_A,curves.size());
			if (mode == 2) {
				pos.b = m.pick(SdfToVec::PICK_B,curves.size());
				pos.mix = m.value(SdfToVec::MIX);
			}
		}
		const auto [a,b,mix] = pos;
		keyScratch.assign({double(mode),double(a),double(b),mix});
		if (cache[0].matches(revision,keyScratch)) return cache[0].frame;
		return cache[0].store(revision,keyScratch,result(contours::scene(curves,mode,a,b,mix)));
	}
};

struct SdfToVecPanel : EvaluationPanel<VectorPanel, SdfToVecState> {
	using Adapter = EvaluationPanel<VectorPanel,SdfToVecState>;
	explicit SdfToVecPanel(SdfToVec* m) : Adapter(m,"SDF to VEC") {
		rows<5>(m, {"LEVEL","MIN LENGTH","ID A","ID B","MIX"});
		auto* status = new sc::ui::Caption({inset,44},{156,18},"");
		addChild(status);
		readouts.push_back([this,m,status] {
			if (!m || m->isBypassed() || !m->inputs[SdfToVec::vecIn].isConnected()) {
				status->text = "DIST";
				return;
			}
			if (!m->outputs[0].isConnected()) {
				status->text = "Connect VEC to count IDs";
				return;
			}
			int n = int(renderer.curves.size());
			if (n > 0 && m->mode() == 3) {
				auto pos = contours::morphPosition(n, m->value(SdfToVec::MIX));
				if (pos.a == pos.b) {
					status->text = string::f("ID %d / %d", n, n);
					return;
				}
				status->text = string::f("%d IDs    %d > %d    %.0f%%", n,
					int(pos.a)+1, int(pos.b)+1, pos.mix*100.);
				return;
			}
			status->text = n ? string::f("%d %s    A %d    B %d",n,n == 1 ? "ID" : "IDs",
				int(m->pick(SdfToVec::PICK_A,n))+1,int(m->pick(SdfToVec::PICK_B,n))+1) : "No contours";
		});
		selectionButton(*this,{inset,246},{156,choiceHeight},[m] {
			return SdfToVec::modes[m ? m->mode() : 0];
		}, [m] {
			if (!m) return;
			auto* menu = createMenu();
			for (int i = 0; i < int(SdfToVec::modes.size()); ++i) {
				menu->addChild(createCheckMenuItem(SdfToVec::modes[i], "",
					[id=m->id,i] {
						auto* target = sc::findModule<SdfToVec>(id);
						return target && target->mode() == i;
					},
					[id=m->id,i] {
						if (auto* target = sc::findModule<SdfToVec>(id)) target->selectMode(i);
					}));
			}
		});
		inputSection(1);
		videoIn(SdfToVec::vecIn,0,"DIST")->kind = VideoKind::Distance;
		ports(-1);
	}
};

} // namespace video
