// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <rack.hpp>
#include <osdialog.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
#include <winver.h>

namespace patchport {

inline std::mutex& preferencesMutex() {
	static std::mutex mutex;
	return mutex;
}

inline std::wstring preferencesPath() {
	return std::filesystem::u8path(rack::asset::user("Patchport.json")).wstring();
}

inline json_t* readPreferencesUnlocked(const std::wstring& path) {
	FILE* file = _wfopen(path.c_str(), L"rb");
	if (!file)
		return nullptr;
	json_t* preferences = json_loadf(file, 0, nullptr);
	std::fclose(file);
	return preferences;
}

inline json_t* readPreferences(const std::wstring& path) {
	std::lock_guard<std::mutex> guard(preferencesMutex());
	return readPreferencesUnlocked(path);
}

inline std::string fileVersion(const std::filesystem::path& path) {
	const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
	if (!size || size > 1024 * 1024)
		return {};

	std::vector<unsigned char> data(size);
	if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
		return {};

	void* block = nullptr;
	UINT length = 0;
	if (!VerQueryValueW(data.data(), L"\\", &block, &length) || length < sizeof(VS_FIXEDFILEINFO))
		return {};

	const auto& info = *static_cast<const VS_FIXEDFILEINFO*>(block);
	if (info.dwSignature != VS_FFI_SIGNATURE)
		return {};
	return std::to_string(HIWORD(info.dwFileVersionMS)) + "." +
		std::to_string(LOWORD(info.dwFileVersionMS)) + "." +
		std::to_string(HIWORD(info.dwFileVersionLS)) + "." +
		std::to_string(LOWORD(info.dwFileVersionLS));
}

inline std::filesystem::path resolveVst3Path(const std::filesystem::path& selected, const std::wstring& preferences) {
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(preferences), json_decref);
	json_t* overrides = json_object_get(document.get(), "vst3FileOverrides");
	if (!json_is_array(overrides))
		return selected;

	size_t index;
	json_t* entry;
	json_array_foreach(overrides, index, entry) {
		const char* from = json_string_value(json_object_get(entry, "source"));
		const char* version = json_string_value(json_object_get(entry, "sourceVersion"));
		const char* to = json_string_value(json_object_get(entry, "replacement"));
		if (!from || !version || !to)
			continue;

		const auto replacement = std::filesystem::u8path(to);
		std::error_code error;
		if (replacement.is_absolute() && rack::string::lowercase(replacement.extension().u8string()) == ".vst3" &&
				std::filesystem::exists(replacement, error) &&
				std::filesystem::equivalent(selected, std::filesystem::u8path(from), error) &&
				fileVersion(selected) == version)
			return replacement;
	}
	return selected;
}

template <class Edit>
bool updatePreferences(const std::wstring& target, Edit edit) {
	std::lock_guard<std::mutex> guard(preferencesMutex());
	const auto temporary = target + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	FILE* file = _wfopen(temporary.c_str(), L"wb");
	if (!file)
		return false;

	json_t* preferences = readPreferencesUnlocked(target);
	if (!json_is_object(preferences)) {
		json_decref(preferences);
		preferences = json_object();
	}
	const bool written = edit(preferences) && json_dumpf(preferences, file, JSON_INDENT(2)) == 0;
	json_decref(preferences);
	const bool closed = std::fclose(file) == 0;
	if (written && closed && MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
		return true;
	DeleteFileW(temporary.c_str());
	return false;
}

inline void rememberPluginPath(const std::string& path, const std::wstring& target) {
	std::error_code error;
	const auto canonical = std::filesystem::canonical(std::filesystem::u8path(path), error);
	const auto trustedPath = error ? std::string{} : canonical.u8string();
	updatePreferences(target, [&](json_t* preferences) {
		auto* trusted = json_object_get(preferences, "trustedVst3Paths");
		if (!json_is_object(trusted)) {
			if (json_object_set_new(preferences, "trustedVst3Paths", json_object()) != 0)
				return false;
			trusted = json_object_get(preferences, "trustedVst3Paths");
		}
		return (trustedPath.empty() || json_object_set_new(trusted, trustedPath.c_str(), json_true()) == 0) &&
			json_object_set_new(preferences, "lastVstPath", json_string(path.c_str())) == 0;
	});
}

using HiddenGroups = std::set<std::string>;

inline HiddenGroups readHiddenGroups(const std::wstring& target, const std::string& classId) {
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(target), json_decref);
	auto* groups = json_object_get(json_object_get(document.get(), "hiddenCvGroups"), classId.c_str());
	HiddenGroups hidden;
	size_t i;
	json_t* entry;
	json_array_foreach(groups, i, entry) {
		const char* path = json_string_value(entry);
		if (path && *path)
			hidden.emplace(path);
	}
	return hidden;
}

inline bool writeHiddenGroup(const std::wstring& target, const std::string& classId, const std::string& path, bool hide) {
	if (classId.empty())
		return false;
	return updatePreferences(target, [&](json_t* preferences) {
		auto* groups = json_object_get(preferences, "hiddenCvGroups");
		if (!json_is_object(groups)) {
			if (json_object_set_new(preferences, "hiddenCvGroups", json_object()) != 0)
				return false;
			groups = json_object_get(preferences, "hiddenCvGroups");
		}
		auto* paths = json_object_get(groups, classId.c_str());
		if (!json_is_array(paths)) {
			if (!hide)
				return true;
			if (json_object_set_new(groups, classId.c_str(), json_array()) != 0)
				return false;
			paths = json_object_get(groups, classId.c_str());
		}
		for (size_t i = json_array_size(paths); i > 0; --i) {
			const char* entry = json_string_value(json_array_get(paths, i - 1));
			if (entry && path == entry) {
				if (hide)
					return true;
				json_array_remove(paths, i - 1);
			}
		}
		if (hide)
			return json_array_append_new(paths, json_string(path.c_str())) == 0;
		if (!json_array_size(paths))
			json_object_del(groups, classId.c_str());
		return true;
	});
}

struct Vst3Folders {
	std::vector<std::string> saved;
	std::string start = "all";
	std::string lastPlugin;
};

inline Vst3Folders readVst3Folders(const std::wstring& target) {
	const auto preferences = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(target), json_decref);
	Vst3Folders folders;
	size_t index;
	json_t* entry;
	json_array_foreach(json_object_get(preferences.get(), "vst3Folders"), index, entry) {
		if (const auto* path = json_string_value(entry); path && *path)
			folders.saved.emplace_back(path);
	}
	if (const auto* path = json_string_value(json_object_get(preferences.get(), "vst3StartFolder")))
		folders.start = path;
	if (const auto* path = json_string_value(json_object_get(preferences.get(), "lastVstPath")))
		folders.lastPlugin = path;
	return folders;
}

inline bool editVst3Folder(const std::wstring& target, const std::string& path, bool remove) {
	return updatePreferences(target, [&](json_t* settings) {
		auto* folders = json_object_get(settings, "vst3Folders");
		if (!json_is_array(folders)) {
			if (json_object_set_new(settings, "vst3Folders", json_array()) != 0)
				return false;
			folders = json_object_get(settings, "vst3Folders");
		}
		for (size_t i = json_array_size(folders); i > 0; --i) {
			const char* existing = json_string_value(json_array_get(folders, i - 1));
			if (existing && rack::string::lowercase(existing) == rack::string::lowercase(path))
				json_array_remove(folders, i - 1);
		}
		if (!remove)
			return json_array_append_new(folders, json_string(path.c_str())) == 0 &&
				json_object_set_new(settings, "vst3StartFolder", json_string(path.c_str())) == 0;
		const auto* start = json_string_value(json_object_get(settings, "vst3StartFolder"));
		return !start || rack::string::lowercase(start) != rack::string::lowercase(path) ||
			json_object_set_new(settings, "vst3StartFolder", json_string("last")) == 0;
	});
}

inline std::vector<std::filesystem::path> defaultVst3Directories() {
	std::vector<std::filesystem::path> paths;
	if (const auto* system = _wgetenv(L"CommonProgramFiles"))
		paths.push_back(std::filesystem::path(system) / L"VST3");
	if (const auto* user = _wgetenv(L"LOCALAPPDATA"))
		paths.push_back(std::filesystem::path(user) / L"Programs/Common/VST3");
	return paths;
}

inline std::string vst3Directory(const Vst3Folders& folders) {
	std::error_code error;
	if (folders.start == "last" || folders.start == "all") {
		const auto previous = std::filesystem::u8path(folders.lastPlugin).parent_path();
		if (!previous.empty() && std::filesystem::is_directory(previous, error))
			return previous.u8string();
	}
	else if (std::find(folders.saved.begin(), folders.saved.end(), folders.start) != folders.saved.end() &&
			std::filesystem::is_directory(std::filesystem::u8path(folders.start), error)) {
		return folders.start;
	}

	for (const auto& directory : defaultVst3Directories())
		if (std::filesystem::is_directory(directory, error))
			return directory.u8string();
	return {};
}

inline void addVst3FolderMenu(rack::ui::Menu* menu) {
	menu->addChild(rack::createSubmenuItem("VST3 start folder", "", [](rack::ui::Menu* choices) {
		const auto target = preferencesPath();
		const auto folders = readVst3Folders(target);
		const auto setStart = [target](const std::string& path) {
			if (!updatePreferences(target, [&](json_t* settings) {
				return json_object_set_new(settings, "vst3StartFolder", json_string(path.c_str())) == 0;
			}))
				osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not save the VST3 start folder.");
		};
		const auto option = [&](const std::string& label, const std::string& path) {
			choices->addChild(rack::createCheckMenuItem(label, "",
				[active = folders.start, path] { return path == active; },
				[setStart, path] { setStart(path); }));
		};
		option("All VST3 folders", "all");
		option("Last used folder", "last");
		option("System VST3 folder", "system");
		if (!folders.saved.empty()) {
			choices->addChild(new rack::ui::MenuSeparator);
			for (const auto& path : folders.saved)
				option(path, path);
		}
		choices->addChild(new rack::ui::MenuSeparator);
		choices->addChild(rack::createMenuItem("Add folder…", "", [target, initial = vst3Directory(folders)] {
			const std::unique_ptr<char, decltype(&std::free)> selection(
				osdialog_file(OSDIALOG_OPEN_DIR, initial.empty() ? nullptr : initial.c_str(), nullptr, nullptr), std::free);
			if (!selection)
				return;
			std::error_code error;
			const auto directory = std::filesystem::canonical(std::filesystem::u8path(selection.get()), error);
			if (error || !std::filesystem::is_directory(directory, error) ||
					!editVst3Folder(target, directory.u8string(), false))
				osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not save the selected VST3 folder.");
		}));
		if (!folders.saved.empty())
			choices->addChild(rack::createSubmenuItem("Remove saved folder", "", [paths = folders.saved, target](rack::ui::Menu* remove) {
				for (const auto& path : paths)
					remove->addChild(rack::createMenuItem(path, "", [target, path] {
						if (!editVst3Folder(target, path, true))
							osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not remove the saved folder.");
					}));
			}));
	}));
}

inline bool isLocalVst3(const std::filesystem::path& path) {
	const auto drive = path.root_name().wstring();
	return path.is_absolute() && drive.size() == 2 && drive[1] == L':' &&
		rack::string::lowercase(path.extension().u8string()) == ".vst3";
}

inline bool canRecallVst3(const std::filesystem::path& path, const std::wstring& preferences) {
	if (!isLocalVst3(path))
		return false;
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(preferences), json_decref);
	std::error_code error;
	const auto canonical = std::filesystem::canonical(path, error);
	if (error || !isLocalVst3(canonical))
		return false;
	if (json_is_true(json_object_get(json_object_get(document.get(), "trustedVst3Paths"), canonical.u8string().c_str())))
		return true;
	for (const wchar_t* name : {L"CommonProgramFiles", L"LOCALAPPDATA"}) {
		const wchar_t* directory = _wgetenv(name);
		if (!directory)
			continue;
		auto root = std::filesystem::path(directory);
		if (std::wcscmp(name, L"LOCALAPPDATA") == 0)
			root /= L"Programs/Common";
		root = std::filesystem::canonical(root / L"VST3", error);
		if (error)
			continue;
		for (auto parent = canonical.parent_path(); parent.has_relative_path(); parent = parent.parent_path())
			if (std::filesystem::equivalent(parent, root, error))
				return true;
	}
	return false;
}

} // namespace patchport
