#pragma once
#include <memory>

namespace video {

// Draw on top of Rack's cables. Never change their visibility, color or plug transforms.
struct DigitalCableLayer : widget::TransparentWidget {
	// Either the panel or the rack may be destroyed first during patch teardown.
	struct Owner {};
	std::weak_ptr<Owner> owner;
	explicit DigitalCableLayer(const std::shared_ptr<Owner>& token) : owner(token) {}

	void step() override {
		if (owner.expired()) {
			requestDelete();
			return;
		}
		box.size = parent->box.size;
	}

	static NVGcolor ink(VideoKind kind) {
		switch (kind) {
			case VideoKind::Vector: return sc::accentColor(sc::ui::kAttributeInk, settings::preferDarkPanels);
			case VideoKind::Channel: return rgb(0xd1d1d5);
			case VideoKind::Mask: return rgb(0x343438);
			case VideoKind::Distance: return rgb(0xbf702e);
			default: return rgb(0x8b4ade);
		}
	}

	static void sleeve(NVGcontext* vg, Vec pos, Vec direction, VideoKind kind) {
		nvgSave(vg);
		nvgTranslate(vg, pos.x, pos.y);
		nvgRotate(vg, direction.arg());
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 10.f, -5.7f, 18.f, 11.4f, 1.5f);
		nvgFillColor(vg, rgb(0x080809));
		nvgFill(vg);
		nvgStrokeColor(vg, rgb(0x828287));
		nvgStrokeWidth(vg, .6f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgRect(vg, 11.f, -1.2f, 16.f, 2.4f);
		nvgFillColor(vg, ink(kind));
		nvgFill(vg);
		nvgBeginPath(vg);
		const int count = static_cast<int>(kind);
		for (int i = 0; i < count; ++i) {
			float x = 19.f + (i - .5f * (count - 1)) * 3.6f;
			nvgRect(vg, x - .775f, -4.1f, 1.55f, 8.2f);
		}
		nvgFillColor(vg, rgb(0xffffff));
		nvgFill(vg);
		nvgRestore(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 3 || owner.expired()) return;
		auto* container = APP->scene->rack->getCableContainer();
		if (!container->visible) return;
		auto* vg = args.vg;
		for (auto* child : container->children) {
			auto* cable = dynamic_cast<app::CableWidget*>(child);
			if (!cable || !cable->visible || !cable->isComplete()) continue;
			auto* out = dynamic_cast<VideoPort*>(cable->outputPort);
			auto* in = dynamic_cast<VideoPort*>(cable->inputPort);
			if (!out || !in) continue;
			const auto kind = in->kind == VideoKind::Image ? out->kind : in->kind;
			auto* hover = APP->event->hoveredWidget;
			float opacity = hover == out || hover == in ? 1.f : settings::cableOpacity;
			if (opacity <= 0.f || cable->color.a <= 0.f) continue;

			// Match Rack 2's quadratic sag and 14 px plug inset.
			Vec a = cable->getOutputPos(), b = cable->getInputPos();
			Vec control = a.plus(b).mult(.5f);
			control.y += (1.f - settings::cableTension) * (150.f + b.minus(a).norm());
			Vec da = control.minus(a), db = control.minus(b);
			if (da.norm() < .001f || db.norm() < .001f) continue;
			Vec start = a.plus(da.normalize().mult(14.f));
			Vec end = b.plus(db.normalize().mult(14.f));
			nvgSave(vg);
			nvgGlobalAlpha(vg, std::pow(opacity, 1.5f) * cable->color.a);
			nvgBeginPath(vg);
			nvgMoveTo(vg, start.x, start.y);
			nvgQuadTo(vg, control.x, control.y, end.x, end.y);
			auto stroke = [&](float width, NVGcolor color) {
				nvgStrokeWidth(vg, width);
				nvgStrokeColor(vg, color);
				nvgStroke(vg);
			};
			stroke(9.f, rgb(kind == VideoKind::Mask ? 0x97979d : 0x0a0a0c));
			stroke(7.7f, ink(kind));
			stroke(2.7f, rgb(0x000000));
			sleeve(vg, a, da, kind);
			sleeve(vg, b, db, kind);
			nvgRestore(vg);
		}
	}
};

} // namespace video
