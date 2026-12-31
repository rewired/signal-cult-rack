#pragma once

#include "gpu.hpp"
#include "style.hpp"
#include "preview_geometry.hpp"

namespace video {

struct Monitor : StyledModule {
	struct WindowSettings {
		previewWindow::Rect bounds;
		bool pinned = true;
		bool nativeSize = true;
	} windowSettings;

	json_t* dataToJson() override {
		auto* data = StyledModule::dataToJson();
		const auto& b = windowSettings.bounds;
		if (b.w > 0)
			json_object_set_new(data, "previewWindow", json_pack("{s:i,s:i,s:i,s:i,s:b,s:b}",
				"x", b.x, "y", b.y, "width", b.w, "height", b.h,
				"pinned", windowSettings.pinned, "nativeSize", windowSettings.nativeSize));
		return data;
	}

	void dataFromJson(json_t* data) override {
		StyledModule::dataFromJson(data);
		windowSettings = {};
		auto* saved = json_object_get(data, "previewWindow");
		json_int_t x, y, w, h;
		if (saved && json_unpack(saved, "{s:I,s:I,s:I,s:I}", "x", &x, "y", &y, "width", &w, "height", &h) == 0
				&& x >= -100000 && x <= 100000 && y >= -100000 && y <= 100000
				&& w > 0 && w <= 16384 && h > 0 && h <= 16384) {
			windowSettings.bounds = {int(x), int(y), int(w), int(h)};
			windowSettings.pinned = !json_is_false(json_object_get(saved, "pinned"));
			windowSettings.nativeSize = !json_is_false(json_object_get(saved, "nativeSize"));
		}
	}

	Monitor() {
		config(0, 1, 0, 0);
		configInput(0, "Video");
	}
};

struct PixelPreviewWindow {
	GLFWwindow* handle = nullptr;
	Size canvas;

	NVGcontext* overlay = nullptr;
	int font = -1;
	using Bounds = previewWindow::Rect;
	Monitor::WindowSettings settings;
	bool fullscreen = false;
	enum Hit { None, Title, Pin, Native, Minimize, Close, Picture, Resize, ToggleFullscreen };
	Hit pressed = None, pending = None;
	int edge = 0;
	GLFWcursor* horizontal = nullptr;
	GLFWcursor* vertical = nullptr;
	GLFWcursor* corner = nullptr;
	GLFWcursor* cursor = nullptr;
	Bounds start;
	double anchorX = 0, anchorY = 0;
	double lastClick = -1, lastX = 0, lastY = 0;

	Bounds bounds() const {
		Bounds b;
		glfwGetWindowPos(handle, &b.x, &b.y);
		glfwGetWindowSize(handle, &b.w, &b.h);
		return b;
	}

	void place(Bounds b) {
		const auto old = bounds();
		if (old.w != b.w || old.h != b.h)
			glfwSetWindowSize(handle, b.w, b.h);
		if (old.x != b.x || old.y != b.y)
			glfwSetWindowPos(handle, b.x, b.y);
	}

	static Bounds screenFor(Bounds target, bool workArea = false) {
		int count = 0;
		auto** monitors = glfwGetMonitors(&count);
		Bounds best;
		for (int i = 0; i < count; ++i) {
			auto* mode = glfwGetVideoMode(monitors[i]);
			if (!mode)
				continue;
			Bounds screen{0, 0, mode->width, mode->height};
			glfwGetMonitorPos(monitors[i], &screen.x, &screen.y);
			if (workArea)
				glfwGetMonitorWorkarea(monitors[i], &screen.x, &screen.y, &screen.w, &screen.h);
			if (!best.w || target.overlap(screen) > target.overlap(best))
				best = screen;
		}
		return best;
	}

	struct Bar {
		int width, height, buttonWidth, margin, windowHeight;
		int resizeEdges(double x, double y) const {
			return previewWindow::edges(int(std::floor(x)), int(std::floor(y)), width, windowHeight, margin);
		}
		Hit hit(double x, double y) const {
			if (x < 0 || x >= width || y < 0 || y >= windowHeight)
				return None;
			if (resizeEdges(x, y))
				return Resize;
			if (y >= height)
				return Picture;
			if (x >= width - buttonWidth)
				return Close;
			if (x >= width - 2 * buttonWidth)
				return Minimize;
			if (x >= width - 3 * buttonWidth)
				return Native;
			if (x >= width - 4 * buttonWidth)
				return Pin;
			return Title;
		}
	};

	Bar bar() const {
		int width, height;
		glfwGetWindowSize(handle, &width, &height);
		float scaleX, scaleY;
		glfwGetWindowContentScale(handle, &scaleX, &scaleY);
		return {width, std::min(height, int(32 * scaleY)), std::min(width / 5, int(42 * scaleX)),
			fullscreen ? 0 : std::min({int(6 * scaleX), width / 12, height / 12}), height};
	}

	void updateCursor(int sides) {
		const bool across = sides & (previewWindow::Left | previewWindow::Right);
		const bool down = sides & (previewWindow::Top | previewWindow::Bottom);
		auto* next = across && down ? corner : across ? horizontal : down ? vertical : nullptr;
		if (next != cursor) {
			glfwSetCursor(handle, next);
			cursor = next;
		}
	}

	void drag(double x, double y) {
		if (fullscreen || (pressed != Title && pressed != Resize))
			return;
		const auto current = bounds();
		const int dx = int(std::round(current.x + x - anchorX));
		const int dy = int(std::round(current.y + y - anchorY));
		if (edge && (dx || dy))
			settings.nativeSize = false;
		if (!edge || !settings.nativeSize)
			place(previewWindow::drag(start, edge, dx, dy, canvas));
	}

	void mouseButton(int action, double x, double y) {
		const auto layout = bar();
		const Hit hit = layout.hit(x, y);
		if (action == GLFW_PRESS) {
			pressed = hit;
			start = bounds();
			edge = layout.resizeEdges(x, y);
			anchorX = start.x + x;
			anchorY = start.y + y;
			return;
		}
		drag(x, y);
		const Hit previous = pressed;
		pressed = None;
		if (previous == Picture && hit == Picture && std::abs(x + start.x - anchorX) < 5
				&& std::abs(y + start.y - anchorY) < 5) {
			const double now = glfwGetTime();
			if (now - lastClick <= .4 && std::abs(x - lastX) < 6 && std::abs(y - lastY) < 6) {
				pending = ToggleFullscreen;
				lastClick = -1;
			}
			else {
				lastClick = now;
				lastX = x;
				lastY = y;
			}
		}
		else {
			lastClick = -1;
			if (previous == hit)
				pending = hit;
		}
	}

	void update(Size size) {
		const Hit action = pending;
		pending = None;
		if (action == Pin) {
			settings.pinned = !settings.pinned;
			glfwSetWindowAttrib(handle, GLFW_FLOATING, settings.pinned);
		}
		if (action == Minimize)
			glfwIconifyWindow(handle);
		if (action == Close)
			glfwSetWindowShouldClose(handle, GLFW_TRUE);
		if (glfwGetWindowAttrib(handle, GLFW_ICONIFIED))
			return;
		if (action == ToggleFullscreen || (fullscreen && action == Native)) {
			if (fullscreen) {
				fullscreen = false;
				place(settings.bounds);
			}
			else {
				settings.bounds = bounds();
				const auto screen = screenFor(settings.bounds);
				if (screen.w > 0) {
					fullscreen = true;
					place(screen);
				}
			}
		}
		if (action == Native)
			settings.nativeSize = true;
		setCanvas(size);
		if (fullscreen)
			updateCursor(0);
		else {
			double x, y;
			glfwGetCursorPos(handle, &x, &y);
			updateCursor(pressed == Resize ? edge : bar().resizeEdges(x, y));
			drag(x, y);
			settings.bounds = bounds();
		}
	}

	void drawBar(int pixelWidth, int pixelHeight) {
		double x, y;
		glfwGetCursorPos(handle, &x, &y);
		const Bar layout = bar();
		const Hit hover = layout.hit(x, y);
		if (pressed == Resize)
			return;
		if (pressed != Title && (y < 0 || y >= layout.height || !glfwGetWindowAttrib(handle, GLFW_HOVERED)))
			return;

		if (!overlay) {
			overlay = nvgCreateGL2(NVG_ANTIALIAS);
			if (!overlay)
				return;
			const auto path = asset::plugin(pluginInstance, "res/brand/Oxanium-SemiBold.ttf");
			font = nvgCreateFont(overlay, "title", path.c_str());
		}
		int width, height;
		glfwGetWindowSize(handle, &width, &height);
		if (width < 1 || height < 1 || pixelWidth < 1 || pixelHeight < 1)
			return;
		glViewport(0, 0, pixelWidth, pixelHeight);
		nvgBeginFrame(overlay, width, height, float(pixelWidth) / width);
		const float h = layout.height, w = layout.buttonWidth;
		const float titleWidth = width - 4 * w;
		const auto fill = [&](float left, float span, NVGcolor color) {
			nvgBeginPath(overlay);
			nvgRect(overlay, left, 0, span, h);
			nvgFillColor(overlay, color);
			nvgFill(overlay);
		};
		fill(0, width, nvgRGBA(22, 22, 24, 226));
		fill(0, std::min(titleWidth, h * .12f), brandRed());
		if (hover == Close)
			fill(width - w, w, brandRed());
		else if (hover == Minimize || hover == Native || hover == Pin)
			fill(width - (hover == Pin ? 4 : hover == Native ? 3 : 2) * w, w, nvgRGB(70, 70, 72));
		const auto white = nvgRGB(250, 250, 250);
		if (font >= 0) {
			nvgFontFaceId(overlay, font);
			nvgFontSize(overlay, h * .43f);
			nvgTextAlign(overlay, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			const auto size = string::f("%d × %d", canvas.width, canvas.height);
			const auto title = "SIGNAL CULT MONITOR    " + size;
			const float available = titleWidth - h * .8f;
			const auto& label = nvgTextBounds(overlay, 0, 0, title.c_str(), nullptr, nullptr) <= available ? title : size;
			if (nvgTextBounds(overlay, 0, 0, label.c_str(), nullptr, nullptr) <= available) {
				nvgFillColor(overlay, white);
				nvgText(overlay, h * .4f, h * .5f, label.c_str(), nullptr);
			}
			nvgTextAlign(overlay, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFontSize(overlay, std::min(h * .45f, w * .53f));
			nvgFillColor(overlay, settings.nativeSize && !fullscreen ? brandRed(true) : white);
			nvgText(overlay, width - 2.5f * w, h / 2, "1:1", nullptr);
		}
		const float r = std::min(w, h) * .16f;
		const float px = width - 3.5f * w, py = h / 2;
		nvgBeginPath(overlay);
		nvgMoveTo(overlay, px - r, py - 1.4f * r);
		nvgLineTo(overlay, px + r, py - 1.4f * r);
		nvgLineTo(overlay, px + .7f * r, py - .2f * r);
		nvgLineTo(overlay, px + 1.3f * r, py + .4f * r);
		nvgLineTo(overlay, px + .2f * r, py + .4f * r);
		nvgLineTo(overlay, px, py + 1.6f * r);
		nvgLineTo(overlay, px - .2f * r, py + .4f * r);
		nvgLineTo(overlay, px - 1.3f * r, py + .4f * r);
		nvgLineTo(overlay, px - .7f * r, py - .2f * r);
		nvgClosePath(overlay);
		nvgFillColor(overlay, settings.pinned ? brandRed(true) : white);
		nvgFill(overlay);
		const float cx = width - w / 2, cy = h / 2;
		nvgBeginPath(overlay);
		nvgMoveTo(overlay, cx - w - r, cy);
		nvgLineTo(overlay, cx - w + r, cy);
		nvgMoveTo(overlay, cx - r, cy - r);
		nvgLineTo(overlay, cx + r, cy + r);
		nvgMoveTo(overlay, cx - r, cy + r);
		nvgLineTo(overlay, cx + r, cy - r);
		nvgStrokeColor(overlay, white);
		nvgStrokeWidth(overlay, std::max(1.f, h * .05f));
		nvgStroke(overlay);
		nvgEndFrame(overlay);
		glDisable(GL_BLEND);
	}

	~PixelPreviewWindow() { close(); }

	void close() {
		pressed = None;
		if (overlay) {
			auto* previous = glfwGetCurrentContext();
			glfwMakeContextCurrent(handle);
			nvgDeleteGL2(overlay);
			overlay = nullptr;
			glfwMakeContextCurrent(previous);
		}
		if (handle) {
			glfwDestroyWindow(handle);
			for (auto* icon : {horizontal, vertical, corner})
				if (icon)
					glfwDestroyCursor(icon);
			horizontal = vertical = corner = cursor = nullptr;
		}
		handle = nullptr;
		canvas = {};
	}

	bool open(GLFWwindow* main, Size initial, Monitor::WindowSettings saved) {
		settings = saved;
		fullscreen = false;
		pending = None;
		lastClick = -1;
		glfwDefaultWindowHints();
		glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
		glfwWindowHint(GLFW_FLOATING, settings.pinned);
		// An undecorated GLFW window uses our aspect-locked edge drag handler.
		glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
		glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
		glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
		handle = glfwCreateWindow(initial.width, initial.height, "Signal Cult Monitor", nullptr, main);
		glfwDefaultWindowHints();
		if (!handle)
			return false;

		horizontal = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR);
		vertical = glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR);
		corner = glfwCreateStandardCursor(GLFW_CROSSHAIR_CURSOR);
		glfwSetWindowUserPointer(handle, this);
		glfwSetMouseButtonCallback(handle, [](GLFWwindow* window, int button, int action, int) {
			if (button != GLFW_MOUSE_BUTTON_LEFT)
				return;
			double x, y;
			glfwGetCursorPos(window, &x, &y);
			static_cast<PixelPreviewWindow*>(glfwGetWindowUserPointer(window))->mouseButton(action, x, y);
		});
		glfwSetKeyCallback(handle, [](GLFWwindow* window, int key, int, int action, int) {
			if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
				auto* self = static_cast<PixelPreviewWindow*>(glfwGetWindowUserPointer(window));
				self->pending = self->fullscreen ? ToggleFullscreen : Close;
			}
		});
		int x = 0, y = 0;
		glfwGetWindowPos(main, &x, &y);
		Bounds b = settings.bounds;
		const bool first = !b.w;
		if (first)
			b = {x + 36, y + 44, initial.width, initial.height};
		place(b);
		setCanvas(initial);
		b = bounds();
		// Keep the controls reachable on small screens and after unplugging a display.
		const Bounds title{b.x, b.y, b.w, 24};
		auto work = screenFor(title, true);
		if (first || title.overlap(work) < 32 * 16) {
			work = screenFor({x, y, 100, 100}, true);
			if (work.w > 0 && work.h > 0) {
				if (b.w > work.w || b.h > work.h) {
					const auto fit = previewWindow::fit({work.w, work.h}, initial, initial);
					b.w = fit.width;
					b.h = fit.height;
					settings.nativeSize = false;
				}
				b.x = std::clamp(x + 36, work.x, work.x + work.w - b.w);
				b.y = std::clamp(y + 44, work.y, work.y + work.h - b.h);
				place(b);
			}
		}
		settings.bounds = bounds();
		glfwMakeContextCurrent(handle);
		glfwSwapInterval(0);
		glfwMakeContextCurrent(main);
		glfwShowWindow(handle);
		return true;
	}

	void setCanvas(Size size) {
		if (canvas != size) {
			canvas = size;
			const auto title = string::f("Signal Cult Monitor - %d x %d", canvas.width, canvas.height);
			glfwSetWindowTitle(handle, title.c_str());
		}
		if (fullscreen || !settings.nativeSize || glfwGetWindowAttrib(handle, GLFW_ICONIFIED))
			return;
		int logicalWidth = 0, logicalHeight = 0, pixelsWide = 0, pixelsHigh = 0;
		glfwGetWindowSize(handle, &logicalWidth, &logicalHeight);
		glfwGetFramebufferSize(handle, &pixelsWide, &pixelsHigh);
		if (pixelsWide < 1 || pixelsHigh < 1)
			return;
		const int width = std::max(1, static_cast<int>(std::lround(double(logicalWidth) * canvas.width / pixelsWide)));
		const int height = std::max(1, static_cast<int>(std::lround(double(logicalHeight) * canvas.height / pixelsHigh)));
		if (width != logicalWidth || height != logicalHeight)
			glfwSetWindowSize(handle, width, height);
	}

	void present(GLFWwindow* main, VideoProgram& program, Texture texture) {
		if (glfwGetWindowAttrib(handle, GLFW_ICONIFIED))
			return;
		int width = 0, height = 0;
		glfwGetFramebufferSize(handle, &width, &height);
		if (!width || !height)
			return;

		// The framebuffer belongs to the preview window. The video texture is
		// shared with Rack and must finish its reads before Rack can reuse it.
		const bool fences = glFenceSync && glWaitSync && glDeleteSync;
		GLsync ready = nullptr;
		if (texture.id) {
			if (fences)
				ready = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			if (ready)
				glFlush();
			else
				glFinish();
		}
		glfwMakeContextCurrent(handle);
		if (ready) {
			glWaitSync(ready, 0, GL_TIMEOUT_IGNORED);
			glDeleteSync(ready);
		}
		// Rack's ScopedGlState only covers the main context. The preview must
		// also work when the optional NanoVG title bar never runs.
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDrawBuffer(GL_BACK);
		ScopedGlState::prepareVideoDraw();
		glViewport(0, 0, width, height);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (texture.id) {
			const Size fit = previewWindow::fit({width, height}, canvas, texture.size);
			glViewport((width - fit.width) / 2, (height - fit.height) / 2, fit.width, fit.height);
			program.draw(Pass::Preview, texture.size, texture);
			// Release shared objects before Rack updates them in its context.
			glUseProgram(0);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, 0);
		}
		GLsync done = nullptr;
		if (texture.id) {
			if (fences)
				done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			if (done)
				glFlush();
			else
				glFinish();
		}
		drawBar(width, height);
		glfwSwapBuffers(handle);
		glfwMakeContextCurrent(main);
		if (done) {
			glWaitSync(done, 0, GL_TIMEOUT_IGNORED);
			glDeleteSync(done);
		}
	}
};

} // namespace video
