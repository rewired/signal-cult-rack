#pragma once
#include "controls.hpp"
#include <filesystem>
#include <fstream>
#include <map>

namespace sc::ui {
// Pads are SVG drawings. Their marker tones are replaced before parsing, so any color stays a
// crisp vector drawing. Rack paints the first and last stop of a gradient only.
struct PadArt {
	using Swap = std::pair<const char*, unsigned>;

	static unsigned mix(unsigned a, unsigned b, float amount) {
		unsigned result = 0;
		for (int shift : {16, 8, 0}) {
			const float from = (a >> shift) & 255, to = (b >> shift) & 255;
			result |= unsigned(std::round(from + (to - from) * amount)) << shift;
		}
		return result;
	}

	static std::shared_ptr<rack::window::Svg> paint(rack::plugin::Plugin* plugin, const std::string& name, unsigned key, const std::vector<Swap>& swaps) {
		if (!plugin)
			return nullptr;
		static std::map<std::string, std::string> sources;
		static std::map<std::pair<std::string, unsigned>, std::shared_ptr<rack::window::Svg>> drawings;
		// Dragging a color slider visits many tones.
		if (drawings.size() > 256)
			drawings.clear();
		auto it = drawings.find({name, key});
		if (it != drawings.end() && it->second)
			return it->second;
		auto& source = sources[name];
		if (source.empty()) {
			std::ifstream file(std::filesystem::u8path(rack::asset::plugin(plugin, "res/scenes/" + name + ".svg")));
			if (!file)
				return nullptr;
			source.assign(std::istreambuf_iterator<char>(file), {});
			if (source.empty())
				return nullptr;
		}
		auto text = source;
		for (const auto& swap : swaps) {
			const auto tone = rack::string::f("#%06x", swap.second & 0xffffffu);
			for (size_t at = 0; (at = text.find(swap.first, at)) != std::string::npos; at += tone.size())
				text.replace(at, tone.size(), tone);
		}
		auto drawing = std::make_shared<rack::window::Svg>();
		try {
			drawing->loadString(text);
		}
		catch (const std::exception& error) {
			WARN("Scenes pad %s: %s", name.c_str(), error.what());
			return nullptr;
		}
		if (!drawing->handle)
			return nullptr;
		drawings[{name, key}] = drawing;
		return drawing;
	}

	static std::shared_ptr<rack::window::Svg> lit(rack::plugin::Plugin* plugin, unsigned color) {
		color &= 0xffffffu;
		return paint(plugin, "PadLit", color, {{"#ffc21a", color}, {"#ffd35c", mix(color, 0xffffff, .45f)},
			{"#fff2c6", mix(color, 0xffffff, .85f)}, {"#a87b05", mix(color, 0x000000, .5f)}});
	}
	// Stored pads carry a hint of their color. Empty ones are plain rubber.
	static std::shared_ptr<rack::window::Svg> rubber(rack::plugin::Plugin* plugin, unsigned color, bool used) {
		const bool dark = rack::settings::preferDarkPanels;
		const std::array<unsigned, 3> tones = dark ? std::array<unsigned, 3>{0x5c5c5e, 0x434345, 0x707072}
			: std::array<unsigned, 3>{0xa9a9a8, 0x8e8e8d, 0xbcbcbb};
		static constexpr const char* bright[] = {"#a9a9a8", "#8e8e8d", "#bcbcbb"};
		static constexpr const char* dim[] = {"#5c5c5e", "#434345", "#707072"};
		std::vector<Swap> swaps;
		for (int i = 0; i < 3; ++i)
			swaps.push_back({(dark ? dim : bright)[i], used ? mix(tones[i], color, .3f)
				: mix(tones[i], dark ? 0x1c1c1d : 0xc4c4c3, .55f)});
		return paint(plugin, dark ? "Pad-dark" : "Pad", used ? color : ~0u, swaps);
	}
};


} // namespace sc::ui
