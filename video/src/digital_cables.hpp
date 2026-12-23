#pragma once
#include <memory>

namespace video {

// Render typed video cables without changing the saved Rack palette or cable colors.
struct DigitalCableLayer : widget::TransparentWidget {
	// Either the panel or the rack may be destroyed first during patch teardown.
	struct Owner {
		std::vector<std::pair<app::CableWidget*, NVGcolor>> originalColors;
		void restoreColors() {
			for (const auto& entry : originalColors)
				entry.first->color = entry.second;
			originalColors.clear();
		}
	};

	static VideoKind cableKind(const VideoPort* out, const VideoPort* in) {
		return in->kind == VideoKind::Image ? out->kind : in->kind;
	}

	static NVGcolor spiralInk(VideoKind kind) {
		switch (kind) {
			case VideoKind::Mask: return rgb(0xeeeeee);
			case VideoKind::Channel: return rgb(0x492252);
			default: return rgb(0x101012);
		}
	}

	// Rack draws its native cable before the markings. Tint that body only
	// during the synchronous draw pass so its color cannot bleed through the
	// translucent markings. The layer above the cable container restores it.
	struct NativeTintLayer : widget::TransparentWidget {
		std::weak_ptr<Owner> owner;
		explicit NativeTintLayer(const std::shared_ptr<Owner>& token) : owner(token) {}
		void step() override {
			if (owner.expired()) { requestDelete(); return; }
			box.size = parent->box.size;
		}
		void drawLayer(const DrawArgs&, int layer) override {
			if (layer != 3) return;
			auto token = owner.lock();
			if (!token) return;
			auto* container = APP->scene->rack->getCableContainer();
			if (!container->visible) return;
			for (auto* child : container->children) {
				auto* cable = dynamic_cast<app::CableWidget*>(child);
				if (!cable || !cable->visible || !cable->isComplete()) continue;
				auto* out = dynamic_cast<VideoPort*>(cable->outputPort);
				auto* in = dynamic_cast<VideoPort*>(cable->inputPort);
				if (!out || !in) continue;
				token->originalColors.emplace_back(cable, cable->color);
				// The spiral fills the digital jacket. Suppress the native body
				// so its stored color does not bleed through either stripe.
				cable->color.a = 0.f;
			}
		}
	};
	std::weak_ptr<Owner> owner;
	std::shared_ptr<window::Svg> plug = window::Svg::load(asset::system("res/ComponentLibrary/Plug.svg"));
	std::shared_ptr<window::Svg> plugPort = window::Svg::load(asset::system("res/ComponentLibrary/PlugPort.svg"));
	std::vector<float> arcLengths;
	explicit DigitalCableLayer(const std::shared_ptr<Owner>& token) : owner(token) {}

	void step() override {
		if (owner.expired()) {
			requestDelete();
			return;
		}
		box.size = parent->box.size;
	}

	void connector(NVGcontext* vg, Vec pos, Vec direction, NVGcolor color) {
		// Reuse Rack's plug artwork on its plug layer. This only changes its
		// appearance; the native cable color is still available to Inklen.
		nvgSave(vg);
		nvgTranslate(vg, pos.x, pos.y);
		nvgRotate(vg, direction.arg() - .5f * M_PI);
		const Vec size = plug->getSize();
		nvgTranslate(vg, -size.x / 2.f, -size.y / 2.f);
		nvgTint(vg, color);
		plug->draw(vg);
		nvgRestore(vg);
		nvgSave(vg);
		const Vec portSize = plugPort->getSize();
		nvgTranslate(vg, pos.x - portSize.x / 2.f, pos.y - portSize.y / 2.f);
		plugPort->draw(vg);
		nvgRestore(vg);
	}

	void spiral(NVGcontext* vg, Vec start, Vec control, Vec end, NVGcolor base, NVGcolor stripe) {
		// Lay diagonal ribbons over the cable surface at a constant distance
		// along the curve, including when a cable hangs or changes direction.
		const float estimate = control.minus(start).norm() + end.minus(control).norm();
		const int steps = clamp(int(std::ceil(estimate / 3.f)), 2, 4096);
		auto point = [&](float t) {
			return start.mult((1.f - t) * (1.f - t))
				.plus(control.mult(2.f * t * (1.f - t))).plus(end.mult(t * t));
		};
		arcLengths.resize(steps + 1);
		arcLengths[0] = 0.f;
		Vec previous = start;
		for (int i = 1; i <= steps; ++i) {
			const Vec p = point(float(i) / steps);
			arcLengths[i] = arcLengths[i - 1] + p.minus(previous).norm();
			previous = p;
		}
		const float length = arcLengths.back();
		auto edge = [&](float distance, float offset) {
			const float s = clamp(distance, 0.f, length);
			const auto it = std::lower_bound(arcLengths.begin() + 1, arcLengths.end(), s);
			const int i = std::min(steps, int(it - arcLengths.begin()));
			const float segment = arcLengths[i] - arcLengths[i - 1];
			const float t = (i - 1 + (segment > 0.f ? (s - arcLengths[i - 1]) / segment : 0.f)) / steps;
			const Vec tangent = control.minus(start).mult(1.f - t).plus(end.minus(control).mult(t));
			const Vec normal = tangent.norm() > .001f ? Vec(-tangent.y, tangent.x).normalize() : Vec(0.f, 1.f);
			return point(t).plus(normal.mult(offset));
		};
		constexpr float pitch = 16.f, baseWidth = 11.f, skew = 7.f, half = 3.85f;
		// The signal color occupies most of the jacket; the narrower contrast
		// ribbon keeps the spiral distinct at small zoom levels.
		for (int color = 0; color < 2; ++color) {
			const float offset = color ? baseWidth : 0.f;
			const float band = color ? pitch - baseWidth : baseWidth;
			nvgBeginPath(vg);
			for (float s = offset - pitch; s < length; s += pitch) {
				const Vec a = edge(s, -half), b = edge(s + band, -half);
				const Vec c = edge(s + band + skew, half), d = edge(s + skew, half);
				nvgMoveTo(vg, a.x, a.y);
				nvgLineTo(vg, b.x, b.y);
				nvgLineTo(vg, c.x, c.y);
				nvgLineTo(vg, d.x, d.y);
				nvgClosePath(vg);
			}
			nvgFillColor(vg, color ? stripe : base);
			nvgFill(vg);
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
		// Narrow rings identify scalar fields. Wide bands identify structured
		// payloads, with a symmetric narrow–wide–narrow code for vector scenes.
		constexpr float narrow = 2.f, wide = 4.8f, gap = 2.2f;
		float widths[3] = {narrow, narrow, narrow};
		int count = 1;
		switch (kind) {
			case VideoKind::Channel: break;
			case VideoKind::Mask: count = 2; break;
			case VideoKind::Distance: count = 3; break;
			case VideoKind::Image: count = 2; widths[0] = widths[1] = wide; break;
			case VideoKind::Vector: count = 3; widths[1] = wide; break;
		}
		float total = gap * (count - 1);
		for (int i = 0; i < count; ++i) total += widths[i];
		nvgBeginPath(vg);
		float x = 19.f - total / 2.f;
		for (int i = 0; i < count; ++i) {
			nvgRect(vg, x, -4.1f, widths[i], 8.2f);
			x += widths[i] + gap;
		}
		nvgFillColor(vg, rgb(0xffffff));
		nvgFill(vg);
		nvgRestore(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 2 && layer != 3) return;
		auto token = owner.lock();
		if (!token) return;
		if (layer == 3) token->restoreColors();
		auto* rack = APP->scene->rack;
		auto* container = rack->getCableContainer();
		if (!container->visible) return;
		auto* vg = args.vg;
		for (auto* child : container->children) {
			auto* cable = dynamic_cast<app::CableWidget*>(child);
			if (!cable || !cable->visible || !cable->isComplete()) continue;
			auto* out = dynamic_cast<VideoPort*>(cable->outputPort);
			auto* in = dynamic_cast<VideoPort*>(cable->inputPort);
			if (!out || !in) continue;
			const auto kind = cableKind(out, in);
			const auto color = videoSignalInk(kind);
			auto* hover = APP->event->hoveredWidget;
			float opacity = hover == out || hover == in ? 1.f : settings::cableOpacity;
			if (cable->color.a <= 0.f || (layer == 3 && opacity <= 0.f)) continue;

			// Match Rack 2's quadratic sag and 14 px plug inset.
			Vec a = cable->getOutputPos(), b = cable->getInputPos();
			Vec control = a.plus(b).mult(.5f);
			control.y += (1.f - settings::cableTension) * (150.f + b.minus(a).norm());
			Vec da = control.minus(a), db = control.minus(b);
			if (da.norm() < .001f || db.norm() < .001f) continue;
			if (layer == 2) {
				// Only recolor the top plug at a stacked port.
				if (rack->getTopCable(out) == cable) connector(vg, a, da, color);
				if (rack->getTopCable(in) == cable) connector(vg, b, db, color);
				continue;
			}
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
			// Keep the alternating colors and ring codes legible with reduced
			// cable opacity, while retaining Rack's fully hidden/opaque endpoints.
			nvgGlobalAlpha(vg, std::sqrt(opacity) * cable->color.a);
			spiral(vg, start, control, end, color, spiralInk(kind));
			sleeve(vg, a, da, kind);
			sleeve(vg, b, db, kind);
			nvgRestore(vg);
		}
	}
};

} // namespace video
