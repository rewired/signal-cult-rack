// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "public.sdk/source/vst/moduleinfo/jsoncxx.h"
#include <atomic>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
#include <winver.h>

namespace vstbrowser {

namespace fs = std::filesystem;

struct Entry {
	fs::path path;
	std::string name;
	std::string vendor;
	std::string type;
	std::string tags;
};

inline bool hasVst3Extension(const fs::path& path) {
	auto ext = path.extension().wstring();
	for (auto& ch : ext)
		ch = std::towlower(ch);
	return ext == L".vst3";
}

inline std::optional<JSON::Value> field(const std::optional<JSON::Object>& object, std::string_view key) {
	if (object) {
		for (const auto& member : *object)
			if (member.name().text() == key)
				return member.value();
	}
	return {};
}

inline std::string stringField(const std::optional<JSON::Object>& object, std::string_view key) {
	const auto value = field(object, key);
	if (value) {
		if (const auto text = value->asString())
			return std::string(text->text());
	}
	return {};
}

inline bool readModuleInfo(Entry& entry, const fs::path& path) {
	std::error_code error;
	const auto size = fs::file_size(path, error);
	if (error || size == 0 || size > 4 * 1024 * 1024)
		return false;
	std::string bytes(static_cast<size_t>(size), '\0');
	std::ifstream file(path, std::ios::binary);
	if (!file.read(bytes.data(), bytes.size()))
		return false;
	std::string_view text = bytes;
	if (text.substr(0, 3) == "\xef\xbb\xbf")
		text.remove_prefix(3);
	auto parsed = JSON::Document::parse(text);
	const auto* json = std::get_if<JSON::Document>(&parsed);
	if (!json)
		return false;
	const auto root = json->asObject();
	if (!root)
		return false;

	if (const auto factory = field(root, "Factory Info"))
		entry.vendor = stringField(factory->asObject(), "Vendor");
	bool instrument = false;
	bool effect = false;
	if (const auto classes = field(root, "Classes")) {
		if (const auto array = classes->asArray()) {
			for (const auto& item : *array) {
				const auto info = item.value().asObject();
				if (stringField(info, "Category") != "Audio Module Class")
					continue;
				if (entry.vendor.empty())
					entry.vendor = stringField(info, "Vendor");
				const auto name = stringField(info, "Name");
				if (!name.empty())
					entry.tags += " " + name;
				if (const auto subCategories = field(info, "Sub Categories")) {
					if (const auto categories = subCategories->asArray()) {
						for (const auto& category : *categories) {
							if (const auto tag = category.value().asString()) {
								const auto text = tag->text();
								entry.tags += " " + std::string(text);
								instrument |= text == "Instrument" || text == "Synth" || text == "Sampler" || text == "Drum";
								effect |= text == "Fx";
							}
						}
					}
				}
			}
		}
	}
	if (instrument || effect)
		entry.type = instrument && effect ? "Instrument and effect" : instrument ? "Instrument" : "Effect";
	return true;
}

inline std::string companyName(const fs::path& binary) {
	const DWORD size = GetFileVersionInfoSizeW(binary.c_str(), nullptr);
	if (!size || size > 1024 * 1024)
		return {};
	std::vector<unsigned char> data(size);
	if (!GetFileVersionInfoW(binary.c_str(), 0, size, data.data()))
		return {};
	void* languages = nullptr;
	UINT length = 0;
	if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", &languages, &length))
		return {};
	const auto* codes = static_cast<const WORD*>(languages);
	for (size_t i = 0; i + 1 < length / sizeof(WORD); i += 2) {
		wchar_t fieldPath[64]{};
		std::swprintf(fieldPath, std::size(fieldPath), L"\\StringFileInfo\\%04x%04x\\CompanyName", unsigned(codes[i]), unsigned(codes[i + 1]));
		void* value = nullptr;
		UINT chars = 0;
		if (!VerQueryValueW(data.data(), fieldPath, &value, &chars) || chars <= 1)
			continue;
		const auto* company = static_cast<const wchar_t*>(value);
		const size_t wideLen = wcsnlen(company, chars);
		if (!wideLen)
			continue;
		const int utf8Bytes = WideCharToMultiByte(CP_UTF8, 0, company, static_cast<int>(wideLen), nullptr, 0, nullptr, nullptr);
		if (utf8Bytes <= 0)
			continue;
		std::string text(static_cast<size_t>(utf8Bytes), '\0');
		WideCharToMultiByte(CP_UTF8, 0, company, static_cast<int>(wideLen), text.data(), utf8Bytes, nullptr, nullptr);
		if (!text.empty())
			return text;
	}
	return {};
}

inline std::optional<Entry> inspect(const fs::path& path) {
	std::error_code error;
	const bool bundle = fs::is_directory(path, error);
	const auto binary = bundle ? path / "Contents" / "x86_64-win" / path.filename() : path;
	if (error || !fs::is_regular_file(binary, error))
		return {};
	Entry entry{path, path.stem().u8string(), {}, "Unknown type", {}};
	if (bundle && !readModuleInfo(entry, path / "Contents" / "Resources" / "moduleinfo.json"))
		readModuleInfo(entry, path / "Contents" / "moduleinfo.json");
	if (entry.vendor.empty())
		entry.vendor = companyName(binary);
	if (entry.vendor.empty())
		entry.vendor = "Unknown vendor";
	return entry;
}

inline std::wstring pathKey(const fs::path& path) {
	auto key = path.native();
	for (auto& ch : key)
		ch = std::towlower(ch);
	return key;
}

inline fs::path resolvedPath(const fs::path& path) {
	std::error_code error;
	auto canonical = fs::canonical(path, error);
	if (!error)
		return canonical;
	auto absolute = fs::absolute(path, error);
	return error ? fs::path{} : absolute.lexically_normal();
}

inline std::vector<Entry> scan(const std::vector<fs::path>& roots, const std::atomic<bool>& cancelled) {
	std::set<std::wstring> seenPaths;
	std::set<std::wstring> seenDirectories;
	std::vector<Entry> entries;
	const auto add = [&](const fs::path& path) {
		const auto canonical = resolvedPath(path);
		if (!canonical.is_absolute() || canonical.root_name().native().size() != 2 || !seenPaths.insert(pathKey(canonical)).second)
			return;
		if (auto entry = inspect(canonical))
			entries.push_back(std::move(*entry));
	};
	for (const auto& root : roots) {
		if (cancelled.load(std::memory_order_relaxed))
			break;
		if (hasVst3Extension(root)) {
			add(root);
			continue;
		}
		std::error_code error;
		const auto directory = resolvedPath(root);
		if (!directory.is_absolute() || directory.root_name().native().size() != 2 || !seenDirectories.insert(pathKey(directory)).second)
			continue;
		const fs::recursive_directory_iterator end;
		for (fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied, error);
				!error && it != end && !cancelled.load(std::memory_order_relaxed); ) {
			const auto path = it->path();
			if (hasVst3Extension(path)) {
				it.disable_recursion_pending();
				add(path);
			}
			else {
				std::error_code statusError;
				if (it->is_directory(statusError)) {
					const auto attributes = GetFileAttributesW(path.c_str());
					if ((attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) ||
							!seenDirectories.insert(pathKey(path)).second)
						it.disable_recursion_pending();
				}
			}
			std::error_code stepError;
			it.increment(stepError);
			if (stepError && it == end)
				break;
		}
	}
	return entries;
}

} // namespace vstbrowser
