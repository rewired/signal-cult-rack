#pragma once

#include <cstdint>
#include <string>

namespace video {

inline std::string sanitizeUtf8Bytes(const std::string& raw, bool& sanitized, bool stripBom = false) {
	sanitized = false;
	std::string out;
	out.reserve(raw.size());
	const size_t n = raw.size();
	size_t i = 0;
	if (stripBom && n >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
		static_cast<unsigned char>(raw[1]) == 0xBB &&
		static_cast<unsigned char>(raw[2]) == 0xBF) {
		i = 3;
	}
	while (i < n) {
		const unsigned char c = static_cast<unsigned char>(raw[i]);
		if (c == 0) {
			sanitized = true;
			++i;
			continue;
		}
		if (c < 0x80) {
			out.push_back(char(c));
			++i;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const uint32_t cp = ((c & 0x1Fu) << 6) | (c1 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && cp >= 0x80) {
				out.append(raw, i, 2);
				i += 2;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
			const uint32_t cp = ((c & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && cp >= 0x800 && (cp < 0xD800 || cp > 0xDFFF)) {
				out.append(raw, i, 3);
				i += 3;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
			const unsigned char c3 = static_cast<unsigned char>(raw[i + 3]);
			const uint32_t cp = ((c & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80 && cp >= 0x10000 && cp <= 0x10FFFF) {
				out.append(raw, i, 4);
				i += 4;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else {
			sanitized = true;
			out.push_back('?');
			++i;
		}
	}
	return out;
}

} // namespace video
