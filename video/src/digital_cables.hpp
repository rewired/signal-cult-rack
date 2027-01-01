#pragma once
#include <memory>

namespace video {

// Render typed video cables without changing the saved Rack palette or cable colors.
struct DigitalCableLayer : widget::TransparentWidget {
	// Either the panel or the rack may be destroyed first during patch teardown.
	struct Owner { bool spiral = false; };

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

	std::weak_ptr<Owner> owner;
	std::vector<float> arcLengths;
	explicit DigitalCableLayer(const std::shared_ptr<Owner>& token) : owner(token) {}

	void step() override {
		if (owner.expired()) {
			requestDelete();
			return;
		}
		box.size = parent->box.size;
	}

	void spiral(NVGcontext* vg, Vec start, Vec control, Vec end, float half, NVGcolor stripe) {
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
		constexpr float pitch = 16.f, baseWidth = 11.f, skew = 5.f;
		constexpr float band = pitch - baseWidth;
		auto lineAlong = [&](float from, float to, float offset) {
			const int segments = std::max(1, int(std::ceil(std::abs(to - from) / 2.f)));
			for (int i = 0; i <= segments; ++i) {
				const Vec p = edge(from + (to - from) * float(i) / segments, offset);
				nvgLineTo(vg, p.x, p.y);
			}
		};
		nvgBeginPath(vg);
		for (float s = baseWidth; s + band + skew < length; s += pitch) {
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
		nvgTranslate(vg, 10.f * (1.f - lengthScale), 0.f);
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
		if (layer != 3) return;
		auto token = owner.lock();
		if (!token) return;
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
			// A forced analog receiver reads voltages even between video jacks.
			if (in->forcedAnalog()) continue;
			const auto kind = cableKind(out, in);
			auto* hover = APP->event->hoveredWidget;
			auto* output = out->getPort();
			float opacity = settings::cableOpacity;
			if (hover == out || hover == in) opacity = 1.f;
			else if (out->missingFrame || output->getChannels() == 0) opacity *= .5f;
			if (opacity <= 0.f || cable->color.a <= 0.f) continue;

			// Match Rack 2.6.6 CableWidget endpoints and slump. Only the
			// markers shrink on short runs. Rack owns the path and plugs.
			Vec a = cable->getOutputPos(), b = cable->getInputPos();
			const float span = b.minus(a).norm();
			if (span < .001f) continue;
			Vec control = a.plus(b).mult(.5f);
			control.y += (1.f - settings::cableTension) * (150.f + span);
			Vec da = control.minus(a), db = control.minus(b);
			if (da.norm() < .001f || db.norm() < .001f) continue;
			nvgSave(vg);
			nvgAlpha(vg, std::pow(opacity, 1.5f) * cable->color.a);
			if (token->spiral) {
				Vec start = a.plus(da.normalize().mult(14.f));
				Vec end = b.plus(db.normalize().mult(14.f));
				spiral(vg, start, control, end, output->isPolyphonic() ? 3.8f : 2.35f, spiralInk(kind));
			}
			const float scale = clamp((span - 20.f) / 40.f, .25f, 1.f);
			if (rack->getTopPlug(out) == cable->outputPlug) sleeve(vg, a, da, kind, scale);
			if (rack->getTopPlug(in) == cable->inputPlug) sleeve(vg, b, db, kind, scale);
			nvgRestore(vg);
		}
	}
};

} // namespace video
