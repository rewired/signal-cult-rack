#pragma once
#include <memory>

namespace video {

// Render typed video cables without changing the saved Rack palette or cable colors.
struct DigitalCableLayer : widget::TransparentWidget {
	// Either the panel or the rack may be destroyed first during patch teardown.
	struct Owner {
		std::vector<app::CableWidget*> hiddenCables;
		void restoreVisibility() {
			for (auto* cable : hiddenCables)
				cable->visible = true;
			hiddenCables.clear();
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

	// Rack draws its native cable and shadow before the digital jacket. Hide
	// that widget only during the synchronous native draw pass. The layer
	// above the cable container restores its visibility before drawing ours.
	struct NativeCableLayer : widget::TransparentWidget {
		std::weak_ptr<Owner> owner;
		explicit NativeCableLayer(const std::shared_ptr<Owner>& token) : owner(token) {}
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
				token->hiddenCables.push_back(cable);
				cable->visible = false;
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

	void connector(const DrawArgs& args, app::PlugWidget* rackPlug, Vec pos, Vec direction, NVGcolor color) {
		auto* vg = args.vg;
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
		// Our replacement plug artwork is drawn after Rack's plug lights.
		// Redraw the light itself above the socket insert. Rack's original halo
		// is already visible around the plug.
		if (auto* light = rackPlug->getFirstDescendantOfType<app::MultiLightWidget>()) {
			if (light->isVisible()) {
				nvgSave(vg);
				nvgGlobalTint(vg, rack::color::WHITE);
				nvgTranslate(vg, pos.x + light->box.pos.x, pos.y + light->box.pos.y);
				light->drawLight(args);
				nvgRestore(vg);
			}
		}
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
		// A continuous base prevents gaps between alternating ribbons at tight
		// bends. Sample the stripe edges along the curve instead of drawing
		// straight chords around its outside and inside.
		nvgBeginPath(vg);
		nvgMoveTo(vg, start.x, start.y);
		nvgQuadTo(vg, control.x, control.y, end.x, end.y);
		nvgStrokeWidth(vg, 2.f * half);
		nvgStrokeColor(vg, base);
		nvgStroke(vg);
		constexpr float band = pitch - baseWidth;
		auto lineAlong = [&](float from, float to, float offset) {
			const int segments = std::max(1, int(std::ceil(std::abs(to - from) / 2.f)));
			for (int i = 0; i <= segments; ++i) {
				const Vec p = edge(from + (to - from) * float(i) / segments, offset);
				nvgLineTo(vg, p.x, p.y);
			}
		};
		nvgBeginPath(vg);
		for (float s = baseWidth - pitch; s < length; s += pitch) {
			const Vec a = edge(s, -half);
			nvgMoveTo(vg, a.x, a.y);
			lineAlong(s, s + band, -half);
			lineAlong(s + band + skew, s + skew, half);
			nvgClosePath(vg);
		}
		nvgFillColor(vg, stripe);
		nvgFill(vg);
	}

	static void sleeve(NVGcontext* vg, Vec pos, Vec direction, VideoKind kind, float lengthScale) {
		nvgSave(vg);
		nvgTranslate(vg, pos.x, pos.y);
		nvgRotate(vg, direction.arg());
		nvgScale(vg, lengthScale, 1.f);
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
		if (layer == 3) token->restoreVisibility();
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

			// Follow Rack's sag on normal spans. Limit the sag and sleeve length
			// between nearby sockets so the jacket cannot fold back on itself.
			Vec a = cable->getOutputPos(), b = cable->getInputPos();
			const float span = b.minus(a).norm();
			if (span < .001f) continue;
			const float lengthScale = std::min(1.f, span / 64.f);
			Vec control = a.plus(b).mult(.5f);
			const float maxSag = std::max(.45f * span, span * span / 128.f);
			control.y += std::min((1.f - settings::cableTension) * (150.f + span), maxSag);
			Vec da = control.minus(a), db = control.minus(b);
			if (da.norm() < .001f || db.norm() < .001f) continue;
			if (layer == 2) {
				// Only recolor the top plug at a stacked port.
				if (rack->getTopCable(out) == cable) connector(args, cable->outputPlug, a, da, color);
				if (rack->getTopCable(in) == cable) connector(args, cable->inputPlug, b, db, color);
				continue;
			}
			Vec start = a.plus(da.normalize().mult(14.f * lengthScale));
			Vec end = b.plus(db.normalize().mult(14.f * lengthScale));
			nvgSave(vg);
			nvgGlobalAlpha(vg, std::pow(opacity, 1.5f) * cable->color.a);
			nvgBeginPath(vg);
			nvgMoveTo(vg, start.x, start.y);
			nvgQuadTo(vg, control.x, control.y + std::min(30.f, .2f * span), end.x, end.y);
			nvgStrokeWidth(vg, 8.f);
			nvgStrokeColor(vg, nvgRGBAf(0.f, 0.f, 0.f, .1f));
			nvgStroke(vg);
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
			sleeve(vg, a, da, kind, lengthScale);
			sleeve(vg, b, db, kind, lengthScale);
			nvgRestore(vg);
		}
	}
};

} // namespace video
