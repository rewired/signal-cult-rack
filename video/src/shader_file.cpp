#include "shader_rite_presets.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <string>

namespace video {

bool writeShaderRiteFile(const std::string& path, const ShaderRiteDoc& doc, std::string& error) {
	namespace fs = std::filesystem;
	if (!validShaderPassSizes(doc)) { error = "Pass exceeds 64 KiB limit"; return false; }
	const auto bytes = serializeShaderRiteFile(doc);
	if (bytes.size() > kShaderFileBytes) { error = "File exceeds 128 KiB limit"; return false; }
	ShaderRiteDoc check = doc;
	parseShaderRiteFile(bytes, check);
	if (!(check == doc)) { error = "Check section markers and pass settings"; return false; }

	// Reserve a unique sibling directory. Never truncate the destination on failure.
	const auto dest = fs::u8path(path);
	const auto tmp = dest.parent_path() / (".sc-glsl-" + std::to_string(
		std::chrono::steady_clock::now().time_since_epoch().count()));
	std::error_code ec;
	error = "Cannot create temporary shader file";
	if (!fs::create_directory(tmp, ec)) return false;
	const auto staged = tmp / "source";
	std::ofstream f(staged, std::ios::binary);
	f.write(bytes.data(), std::streamsize(bytes.size()));
	f.close();
	if (!f.fail()) {
#ifdef _WIN32
		// Older MinGW filesystem::rename cannot replace an existing destination.
		if (!MoveFileExW(staged.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			ec = std::error_code(int(GetLastError()), std::system_category());
#else
		fs::rename(staged, dest, ec);
#endif
	}
	const bool ok = !f.fail() && !ec;
	if (!ok) fs::remove(staged, ec);
	fs::remove(tmp, ec);
	error = ok ? "" : "Cannot replace shader file";
	return ok;
}

} // namespace video
