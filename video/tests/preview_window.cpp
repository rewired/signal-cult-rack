// Run with the Rack runtime and a desktop OpenGL context.
#include <rack.hpp>
using namespace rack;
#include "../src/monitor_window.hpp"
#include <cassert>

int main() {
	using namespace video;
	using namespace video::previewWindow;
	const Size canvas{640, 360};
	assert((fit({320, 180}, canvas, canvas) == Size{320, 180}));
	assert((fit({1920, 1200}, canvas, {400, 400}) == Size{1080, 1080}));
	assert((fit({640, 360}, canvas, {1600, 800}) == Size{640, 320}));
	for (int x : {1, 320, 639}) {
		for (int y : {1, 180, 359}) {
			const auto edge = edges(x, y, 640, 360, 6);
			const auto b = drag({10, 20, 640, 360}, edge, x - 320, y - 180, canvas);
			assert(std::abs(b.w * 9 - b.h * 16) <= 13);
			assert(edge ? b.w > 640 : b.w == 640);
			if (edge & Left) assert(b.x + b.w == 650);
			if (edge & Right) assert(b.x == 10);
			if (edge & Top) assert(b.y + b.h == 380);
			if (edge & Bottom) assert(b.y == 20);
		}
	}
	const bool initialized = glfwInit();
	assert(initialized);
	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	auto* mainWindow = glfwCreateWindow(640, 360, "Test", nullptr, nullptr);
	assert(mainWindow);
	glfwMakeContextCurrent(mainWindow);
	glfwSetWindowPos(mainWindow, 40, 40);
	const auto glewStatus = glewInit();
	assert(glewStatus == GLEW_OK);
	Plugin plugin;
	plugin.path = ".";
	video::pluginInstance = &plugin;
	VideoProgram program;
	const bool ready = program.initialize(fragmentSource, int(Pass::Preview));
	assert(ready);
	Texture red{0, {1, 1}};
	glGenTextures(1, &red.id);
	glBindTexture(GL_TEXTURE_2D, red.id);
	const unsigned char rgba[] = {255, 0, 0, 255};
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	PixelPreviewWindow window;
	bool opened = window.open(mainWindow, canvas, {});
	assert(opened);
	auto checkImage = [&]() {
		window.present(mainWindow, program, red);
		assert(glfwGetCurrentContext() == mainWindow);
		glfwMakeContextCurrent(window.handle);
		int width, height;
		glfwGetFramebufferSize(window.handle, &width, &height);
		unsigned char pixel[4]{};
		glReadBuffer(GL_FRONT);
		glReadPixels(width / 2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
		assert(pixel[0] == 255 && !pixel[1] && !pixel[2]);
		glReadPixels(2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
		assert(!pixel[0] && !pixel[1] && !pixel[2]);
		glfwMakeContextCurrent(mainWindow);
	};
	auto click = [&](int x, int y) {
		window.mouseButton(GLFW_PRESS, x, y);
		window.mouseButton(GLFW_RELEASE, x, y);
		window.update(canvas);
	};
	window.update(canvas);
	assert(glfwGetWindowAttrib(window.handle, GLFW_FLOATING));
	checkImage();
	// Suppress the title overlay even if the desktop pointer happens to be over it.
	window.mouseButton(GLFW_PRESS, 639, 180);
	assert(window.pressed == PixelPreviewWindow::Resize);
	window.present(mainWindow, program, {});
	window.present(mainWindow, program, {});
	glfwMakeContextCurrent(window.handle);
	glEnable(GL_SCISSOR_TEST);
	glScissor(0, 0, 0, 0);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	glfwMakeContextCurrent(mainWindow);
	checkImage();
	glfwMakeContextCurrent(window.handle);
	GLint bound = -1;
	glGetIntegerv(GL_CURRENT_PROGRAM, &bound);
	assert(bound == 0);
	glActiveTexture(GL_TEXTURE0);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	assert(bound == 0);
	glfwMakeContextCurrent(mainWindow);
	window.mouseButton(GLFW_RELEASE, 639, 180);
	const int button = window.bar().buttonWidth;
	auto checkPin = [&](bool pinned) {
		// Holding the title reveals the overlay without moving the desktop pointer.
		window.mouseButton(GLFW_PRESS, 20, window.bar().height / 2);
		window.present(mainWindow, program, red);
		assert(window.font >= 0);
		glfwMakeContextCurrent(window.handle);
		unsigned char pixel[4]{};
		glReadBuffer(GL_FRONT);
		glReadPixels(640 - 3.5 * button, 360 - window.bar().height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
		assert(pixel[0] > 200 && (pinned ? pixel[1] < 100 : pixel[1] > 200));
		glfwMakeContextCurrent(mainWindow);
		window.mouseButton(GLFW_RELEASE, 20, window.bar().height / 2);
	};
	checkPin(true);
	click(640 - 3.5 * button, window.bar().height / 2);
	assert(!glfwGetWindowAttrib(window.handle, GLFW_FLOATING));
	checkPin(false);
	window.mouseButton(GLFW_PRESS, 639, 180);
	window.mouseButton(GLFW_RELEASE, 319, 180);
	window.update(canvas);
	assert(window.bounds().w == 320 && window.bounds().h == 180);
	checkImage();
	click(100, 100);
	click(100, 100);
	assert(window.fullscreen && window.bounds().w > 320);
	click(100, 100);
	click(100, 100);
	assert(!window.fullscreen && window.bounds().w == 320);
	const auto original = window.bounds();
	window.mouseButton(GLFW_PRESS, 20, 16);
	window.mouseButton(GLFW_RELEASE, 30, 26);
	window.update(canvas);
	assert(window.bounds().x == original.x + 10 && window.bounds().y == original.y + 10);
	Monitor monitor;
	monitor.windowSettings = window.settings;
	json_t* data = monitor.dataToJson();
	Monitor restored;
	restored.dataFromJson(data);
	json_decref(data);
	window.close();
	opened = window.open(mainWindow, canvas, restored.windowSettings);
	assert(opened);
	window.update(canvas);
	assert(!glfwGetWindowAttrib(window.handle, GLFW_FLOATING));
	assert(window.bounds().w == 320 && window.bounds().x == monitor.windowSettings.bounds.x);
	click(320 - 2.5 * window.bar().buttonWidth, window.bar().height / 2);
	assert(window.bounds().w == 640 && window.settings.nativeSize);
	window.update({800, 600});
	assert(window.bounds().w == 800 && window.bounds().h == 600);
	window.close();
	restored.dataFromJson(nullptr);
	assert(restored.windowSettings.pinned && restored.windowSettings.nativeSize);
	auto missing = restored.windowSettings;
	missing.bounds = {-90000, -90000, 640, 360};
	opened = window.open(mainWindow, canvas, missing);
	assert(opened && window.bounds().x != -90000);
	const auto key = glfwSetKeyCallback(window.handle, nullptr);
	assert(key);
	click(100, 100);
	click(100, 100);
	assert(window.fullscreen);
	key(window.handle, GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
	window.update(canvas);
	assert(!window.fullscreen && !glfwWindowShouldClose(window.handle));
	key(window.handle, GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
	window.update(canvas);
	assert(glfwWindowShouldClose(window.handle));
	window.close();
	glDeleteTextures(1, &red.id);
	program.release();
	video::pluginInstance = nullptr;
	glfwDestroyWindow(mainWindow);
	glfwTerminate();
	puts("Preview window checks passed");
}
