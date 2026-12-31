#pragma once
#include <filesystem>
#include <fstream>
#include <patch.hpp>
#include "media_ffmpeg.hpp"

namespace video {

// Shared by Format Master and Recorder on Rack's UI thread. Never serialize
// machine-specific paths into a patch.
struct ProjectStorage {
	using Path = std::filesystem::path;
	struct Layout {
		Path project, takes, videos, temp;
		bool writable() const {
			return writableDirectory(takes) && writableDirectory(videos) && writableDirectory(temp);
		}
	};
	std::string root;
	bool ready = false;
	std::string checkedPatch;
	double nextCheck = 0.;

	static Path settingsFile() {
		return std::filesystem::u8path(asset::user("SignalCult-recorder-paths.txt"));
	}
	ProjectStorage() {
		std::ifstream stream(settingsFile());
		std::getline(stream, root);
		if (!root.empty() && root.back() == '\r')
			root.pop_back();
	}
	static std::string patchName() {
		auto stem = std::filesystem::u8path(APP->patch->path).stem().u8string();
		while (!stem.empty() && (stem.back()=='.' || stem.back()==' ')) stem.pop_back();
		return stem.empty() ? "Untitled" : stem;
	}
	Layout layout() const {
		if (root.empty()) return {};
		auto project = std::filesystem::u8path(root) / std::filesystem::u8path(patchName());
		return {project, project/"Takes", project/"Videos", project/"Temp"};
	}
	bool prepare() {
		ready = false;
		checkedPatch = APP->patch->path;
		std::error_code ec;
		auto base = std::filesystem::u8path(root);
		if (!base.is_absolute() || !std::filesystem::is_directory(base, ec)) return false;
		auto dirs = layout();
		for (auto& dir : {dirs.project, dirs.takes, dirs.videos, dirs.temp}) {
			std::filesystem::create_directory(dir, ec);
			if (ec) return false;
		}
		return ready = dirs.writable();
	}
	void refresh() {
		if (root.empty()) { ready=false; return; }
		double now = glfwGetTime();
		if (checkedPatch != APP->patch->path || now >= nextCheck) {
			nextCheck = now + 3.;
			if (!ready || checkedPatch != APP->patch->path) prepare();
			else ready = layout().writable();
		}
	}
	bool save() const {
		std::ofstream out(settingsFile());
		out << root << '\n';
		out.close();
		return bool(out);
	}
	bool choose() {
		char* selected = osdialog_file(OSDIALOG_OPEN_DIR, root.empty()?nullptr:root.c_str(), nullptr, nullptr);
		if (!selected) return false;
		auto old = root;
		root = selected;
		std::free(selected);
		if (!prepare()) {
			root = old;
			prepare();
			osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, "Cannot write to this project folder.");
			return false;
		}
		if (!save()) osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Project folder set for this session only.");
		return true;
	}
};
inline ProjectStorage& projectStorage() {
	static ProjectStorage storage;
	return storage;
}

} // namespace video
