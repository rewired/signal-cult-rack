#pragma once

#include "../vector/include/scv/svg_morph.hpp"
#include <nanosvg.h>
#include <string>
#include <memory>
#include <utility>
#include <filesystem>
#include <fstream>
#include <limits>
#include <cctype>
#include <string_view>

namespace video {

inline std::string sanitizeSvgUtf8(const std::string& raw, bool& sanitized) {
	sanitized = false;
	std::string out;
	out.reserve(raw.size());
	const size_t n = raw.size();
	size_t i = 0;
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


struct SvgPreset {
	const char* name;
	const char* svg;
};

inline const std::vector<SvgPreset>& svgPresets() {
	static const std::vector<SvgPreset> presets{
		{"Signal Emblem",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='100' cy='100' r='82' fill='none' stroke='#e5334b' stroke-width='8'/>"
			"<polygon points='100,28 164,142 36,142' fill='none' stroke='#f4f3ef' stroke-width='7' stroke-linejoin='round'/>"
			"<circle cx='100' cy='104' r='22' fill='#e5334b'/>"
			"<line x1='100' y1='8' x2='100' y2='36' stroke='#f4f3ef' stroke-width='5' stroke-linecap='round'/>"
			"<line x1='100' y1='164' x2='100' y2='192' stroke='#f4f3ef' stroke-width='5' stroke-linecap='round'/>"
			"</svg>"},
		{"Starburst",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<polygon points='100,10 118,72 182,58 134,100 182,142 118,128 100,190 82,128 18,142 66,100 18,58 82,72' fill='#f4f3ef'/>"
			"<circle cx='100' cy='100' r='26' fill='#e5334b'/>"
			"<circle cx='100' cy='100' r='10' fill='#141416'/>"
			"</svg>"},
		{"Reticle",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='100' cy='100' r='74' fill='none' stroke='#f4f3ef' stroke-width='4'/>"
			"<circle cx='100' cy='100' r='44' fill='none' stroke='#20e6c1' stroke-width='3'/>"
			"<line x1='10' y1='100' x2='68' y2='100' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='132' y1='100' x2='190' y2='100' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='100' y1='10' x2='100' y2='68' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='100' y1='132' x2='100' y2='190' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<rect x='94' y='94' width='12' height='12' fill='#e5334b'/>"
			"</svg>"},
		{"Circuit",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<rect x='24' y='24' width='152' height='152' rx='18' fill='none' stroke='#6491ff' stroke-width='6'/>"
			"<polyline points='44,100 76,100 92,62 108,138 124,100 156,100' fill='none' stroke='#20e6c1' stroke-width='7' stroke-linecap='round' stroke-linejoin='round'/>"
			"<circle cx='44' cy='100' r='8' fill='#f4f3ef'/>"
			"<circle cx='156' cy='100' r='8' fill='#f4f3ef'/>"
			"</svg>"},
		{"Rings",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='76' cy='100' r='54' fill='none' stroke='#e5334b' stroke-width='10'/>"
			"<circle cx='124' cy='100' r='54' fill='none' stroke='#20e6c1' stroke-width='10'/>"
			"<circle cx='100' cy='62' r='36' fill='none' stroke='#6491ff' stroke-width='8'/>"
			"</svg>"}
	};
	return presets;
}

struct SvgKeyframe {
	std::string name, svg;
	bool operator==(const SvgKeyframe& o) const { return name == o.name && svg == o.svg; }
};

struct SvgDoc {
	std::string name = "Signal Emblem";
	std::string svg = svgPresets()[0].svg;
	std::vector<SvgKeyframe> morphFrames;
	int grouping = 0; // 0 = Per Shape, 1 = Combined
	bool keepColors = true;
	// Disk bindings are session-local and participate in property undo.
	std::string basePath, targetPath, folderPath;

	bool operator==(const SvgDoc& o) const {
		return name == o.name && svg == o.svg &&
		       grouping == o.grouping && keepColors == o.keepColors && morphFrames == o.morphFrames &&
		       basePath == o.basePath && targetPath == o.targetPath && folderPath == o.folderPath;
	}
};

struct SvgDocumentParser {
	static constexpr size_t maxSvgBytes = 512 * 1024;
	static constexpr size_t maxMorphBytes = 4 * 1024 * 1024;
	static constexpr size_t maxFrames = 32;

	static scv::Color unpackNsvgColor(unsigned int c) {
		return {float(c & 255u)/255.f, float((c >> 8) & 255u)/255.f,
		        float((c >> 16) & 255u)/255.f, float((c >> 24) & 255u)/255.f};
	}

	struct Paint {
		bool active = false;
		scv::Color color;
		scv::GradientPtr gradient;
	};

	static Paint readPaint(const NSVGpaint& paint, const scv::Affine& svgFromLocal, bool keepColors) {
		Paint out;
		if (paint.type == NSVG_PAINT_COLOR) {
			out.active = true;
			out.color = unpackNsvgColor(paint.color);
		} else if (paint.type == NSVG_PAINT_LINEAR_GRADIENT || paint.type == NSVG_PAINT_RADIAL_GRADIENT) {
			const auto* source = paint.gradient;
			if (!source || source->nstops <= 0 || source->nstops > 1024)
				throw std::invalid_argument("Invalid SVG gradient");
			scv::Gradient gradient;
			gradient.type = paint.type == NSVG_PAINT_LINEAR_GRADIENT
				? scv::Gradient::Type::Linear : scv::Gradient::Type::Radial;
			gradient.spread = source->spread == NSVG_SPREAD_REPEAT ? scv::Gradient::Spread::Repeat
				: source->spread == NSVG_SPREAD_REFLECT ? scv::Gradient::Spread::Reflect : scv::Gradient::Spread::Pad;
			const float* q = source->xform;
			gradient.localToGradient = scv::Affine{q[0], q[1], q[2], q[3], q[4], q[5]} * svgFromLocal;
			const auto& matrix = gradient.localToGradient;
			for (double value : {matrix.a, matrix.b, matrix.c, matrix.d, matrix.x, matrix.y})
				if (!std::isfinite(float(value))) throw std::invalid_argument("Invalid SVG gradient transform");
			for (int i = 0; i < source->nstops; ++i) {
				auto color = unpackNsvgColor(source->stops[i].color);
				if (!keepColors) color.r = color.g = color.b = 1.f;
				gradient.stops.push_back({std::clamp(source->stops[i].offset, 0.f, 1.f), color});
			}
			if (!gradient.finite()) throw std::invalid_argument("Invalid SVG gradient");
			out.active = true;
			out.color = gradient.representative();
			out.gradient = std::make_shared<const scv::Gradient>(std::move(gradient));
		}
		if (!keepColors) out.color.r = out.color.g = out.color.b = 1.f;
		return out;
	}

	struct PathSignature {
		size_t segments;
		bool closed;
		int winding;
		bool compatible(const PathSignature& other) const {
			return segments == other.segments && closed == other.closed &&
			       (!winding || !other.winding || winding == other.winding);
		}
	};
	struct ShapeSignature {
		scv::Geometry::Fill fill;
		std::vector<PathSignature> paths;
		bool compatible(const ShapeSignature& other) const {
			if (fill != other.fill || paths.size() != other.paths.size()) return false;
			for (size_t i = 0; i < paths.size(); ++i)
				if (!paths[i].compatible(other.paths[i])) return false;
			return true;
		}
	};
	struct SvgFrame {
		scv::Scene scene;
		std::vector<scv::Vec> pivots;
		std::vector<ShapeSignature> signatures;
		size_t points = 0;

		bool compatible(const SvgFrame& other) const {
			if (signatures.size() != other.signatures.size()) return false;
			for (size_t i = 0; i < signatures.size(); ++i)
				if (!signatures[i].compatible(other.signatures[i])) return false;
			return scv::compatibleSvgMorph(scene, other.scene);
		}
	};

	using ImagePtr = std::unique_ptr<NSVGimage, decltype(&nsvgDelete)>;
	static bool isGradient(const NSVGpaint& paint) {
		return paint.type == NSVG_PAINT_LINEAR_GRADIENT || paint.type == NSVG_PAINT_RADIAL_GRADIENT;
	}
	static void applyPaintOpacity(NSVGpaint& paint, const NSVGpaint& solid) {
		if (!isGradient(paint)) return;
		if (!paint.gradient || solid.type != NSVG_PAINT_COLOR)
			throw std::invalid_argument("SVG gradient opacity mismatch");
		const unsigned opacity = solid.color >> 24;
		for (int i = 0; i < paint.gradient->nstops; ++i) {
			auto& color = paint.gradient->stops[i].color;
			const unsigned alpha = ((color >> 24)*opacity+127u)/255u;
			color = (color & 0x00ffffffu) | (alpha << 24);
		}
	}
	static std::string solidPaintMarkup(const std::string& svg) {
		std::string result;
		result.reserve(svg.size());
		size_t copied = 0;
		for (size_t open = svg.find('<'); open != std::string::npos; ) {
			// Comments and CDATA can contain arbitrary strings resembling paint URLs.
			if (svg.compare(open, 4, "<!--") == 0 || svg.compare(open, 9, "<![CDATA[") == 0) {
				const size_t end = svg.find(svg[open+2]=='-' ? "-->" : "]]>", open+4);
				if (end == std::string::npos) break;
				open = svg.find('<', end+3);
				continue;
			}
			size_t i = open+1;
			const bool element = i < svg.size() && svg[i]!='!' && svg[i]!='?' && svg[i]!='/';
			for (; i < svg.size() && svg[i]!='>'; ++i) {
				if (svg[i]!='\'' && svg[i]!='"') continue;
				const size_t end = svg.find(svg[i], i+1);
				if (end == std::string::npos) { i = svg.size(); break; }
				size_t nameEnd = i;
				while (nameEnd > open && std::isspace(static_cast<unsigned char>(svg[nameEnd-1]))) --nameEnd;
				if (element && nameEnd > open && svg[nameEnd-1]=='=') {
					--nameEnd;
					while (nameEnd > open && std::isspace(static_cast<unsigned char>(svg[nameEnd-1]))) --nameEnd;
					size_t nameStart = nameEnd;
					while (nameStart > open && !std::isspace(static_cast<unsigned char>(svg[nameStart-1]))) --nameStart;
					const std::string_view name(svg.data()+nameStart, nameEnd-nameStart);
					if (name == "fill" || name == "stroke" || name == "style") {
						for (size_t pos = svg.find("url(", i+1); pos < end; ) {
							const size_t close = svg.find(')', pos+4);
							if (close >= end) break;
							result.append(svg, copied, pos-copied);
							result += "#ffffff";
							copied = close+1;
							pos = svg.find("url(", copied);
						}
					}
				}
				i = end;
			}
			open = i < svg.size() ? svg.find('<', i+1) : std::string::npos;
		}
		result.append(svg, copied, std::string::npos);
		return result;
	}

	static ImagePtr parseImage(std::string svg) {
		// Rack SDK 2.6.6's NanoSVG stores paint opacity in solid colors but drops it
		// for gradients. Reparse only gradient-bearing inputs with the URL
		// paints substituted by white. This preserves NanoSVG's own style
		// inheritance and reveals the per-shape fill/stroke alpha without a
		// second XML/CSS implementation or modifications to the Rack SDK.
		const std::string original = svg.find("url(") != std::string::npos ? svg : std::string{};
		ImagePtr image(svg.empty() ? nullptr : nsvgParse(svg.data(), "px", 96.f), nsvgDelete);
		bool hasGradient = false;
		for (auto* shape = image ? image->shapes : nullptr; shape; shape = shape->next)
			if (isGradient(shape->fill) || isGradient(shape->stroke)) { hasGradient = true; break; }
		if (!hasGradient) return image;
		auto opacityMarkup = solidPaintMarkup(original);
		ImagePtr opacityImage(opacityMarkup.empty() ? nullptr : nsvgParse(opacityMarkup.data(), "px", 96.f), nsvgDelete);
		if (!opacityImage) throw std::invalid_argument("Invalid SVG gradient opacity");
		auto* solid = opacityImage->shapes;
		for (auto* shape = image->shapes; shape; shape = shape->next) {
			if (!solid || solid->flags != shape->flags ||
				!std::equal(std::begin(shape->bounds), std::end(shape->bounds), std::begin(solid->bounds)))
				throw std::invalid_argument("SVG gradient opacity mismatch");
			applyPaintOpacity(shape->fill, solid->fill);
			applyPaintOpacity(shape->stroke, solid->stroke);
			solid = solid->next;
		}
		if (solid) throw std::invalid_argument("SVG gradient opacity mismatch");
		return image;
	}

	struct Bounds {
		double minX = std::numeric_limits<double>::infinity(), minY = minX;
		double maxX = -std::numeric_limits<double>::infinity(), maxY = maxX;
		void include(const NSVGimage& img) {
			for (NSVGshape* sh = img.shapes; sh; sh = sh->next) {
				if (!(sh->flags & NSVG_FLAGS_VISIBLE) || !sh->paths) continue;
				for (float bound : sh->bounds)
					if (!std::isfinite(bound)) throw std::invalid_argument("Invalid SVG bounds");
				minX = std::min(minX, double(sh->bounds[0]));
				minY = std::min(minY, double(sh->bounds[1]));
				maxX = std::max(maxX, double(sh->bounds[2]));
				maxY = std::max(maxY, double(sh->bounds[3]));
			}
		}
	};

	static void validateImage(const NSVGimage* img) {
		if (!img || !img->shapes) throw std::invalid_argument("Invalid or empty SVG");
		if (!std::isfinite(img->width) || !std::isfinite(img->height) || img->width <= 0 || img->height <= 0)
			throw std::invalid_argument("Invalid SVG canvas");
	}

	static SvgFrame parseFrame(const NSVGimage* img, const SvgDoc& d, Bounds bounds) {
		SvgFrame frame;
		if (!(bounds.minX < bounds.maxX) && !(bounds.minY < bounds.maxY))
			bounds = {0., 0., std::max(1., double(img->width)), std::max(1., double(img->height))};
		const double cx = .5 * (bounds.minX + bounds.maxX);
		const double cy = .5 * (bounds.minY + bounds.maxY);
		const double extent = std::max({bounds.maxX-bounds.minX, bounds.maxY-bounds.minY, 1e-4});
		const double normScale = 1.6 / extent;

		scv::Topology topo;
		std::vector<scv::Style> styles;
		const bool combined = d.grouping == 1;
		scv::Geometry combinedGeom;
		scv::Style combinedStyle;
		bool haveCombined = false;
		uint64_t nextId = 1;

		for (NSVGshape* sh = img->shapes; sh; sh = sh->next) {
			if (!(sh->flags & NSVG_FLAGS_VISIBLE) || !sh->paths) continue;
			const double pivX = combined ? 0. : ((.5 * (double(sh->bounds[0]) + sh->bounds[2])) - cx) * normScale;
			const double pivY = combined ? 0. : -((.5 * (double(sh->bounds[1]) + sh->bounds[3])) - cy) * normScale;
			const scv::Affine svgFromLocal{1./normScale, 0., 0., -1./normScale,
				cx + pivX/normScale, cy - pivY/normScale};

			const auto fill = readPaint(sh->fill, svgFromLocal, d.keepColors);
			const auto stroke = readPaint(sh->stroke, svgFromLocal, d.keepColors);
			scv::Style style;
			style.hasFill = fill.active;
			style.fill = fill.color;
			style.fillGradient = fill.gradient;
			style.stroke = stroke.color;
			style.strokeGradient = stroke.gradient;
			style.strokeWidth = stroke.active ? float(sh->strokeWidth * normScale) : 0.f;
			style.opacity = std::clamp(sh->opacity, 0.f, 1.f);
			style.miterLimit = std::max(1.f, sh->miterLimit);
			style.cap = sh->strokeLineCap == NSVG_CAP_BUTT ? scv::LineCap::Butt
				: sh->strokeLineCap == NSVG_CAP_SQUARE ? scv::LineCap::Square : scv::LineCap::Round;
			style.join = sh->strokeLineJoin == NSVG_JOIN_MITER ? scv::LineJoin::Miter
				: sh->strokeLineJoin == NSVG_JOIN_BEVEL ? scv::LineJoin::Bevel : scv::LineJoin::Round;
			if (!style.finite() || style.strokeWidth > 100000.f || style.miterLimit > 100000.f)
				throw std::invalid_argument("Invalid SVG style");

			scv::Geometry geom;
			geom.fill = sh->fillRule == NSVG_FILLRULE_EVENODD ? scv::Geometry::Fill::EvenOdd : scv::Geometry::Fill::NonZero;
			ShapeSignature signature{geom.fill, {}};
			for (NSVGpath* p = sh->paths; p; p = p->next) {
				if (!p->pts || p->npts < 4) continue;
				if ((p->npts-1)%3 != 0 || (frame.points += size_t(p->npts)) > scv::maxPoints)
					throw std::length_error("SVG path point limit");
				auto pt = [&](int idx) -> scv::Vec {
					const scv::Vec value{(double(p->pts[idx*2])-cx)*normScale-pivX,
					                    -(double(p->pts[idx*2+1])-cy)*normScale-pivY};
					if (!value.finite()) throw std::invalid_argument("Invalid SVG point");
					return value;
				};
				scv::Path path;
				path.start = pt(0);
				path.closed = p->closed != 0;
				path.fillOpen = !path.closed;
				for (int i = 0; i+3 < p->npts; i += 3)
					path.segments.push_back({scv::Segment::Type::Cubic, pt(i+3), pt(i+1), pt(i+2)});
				const double area = scv::svgPathArea(path);
				signature.paths.push_back({path.segments.size(), path.closed, area < -1e-12 ? -1 : area > 1e-12 ? 1 : 0});
				geom.paths.push_back(std::move(path));
			}
			if (geom.paths.empty()) continue;
			frame.signatures.push_back(std::move(signature));

			if (combined) {
				if (!haveCombined) {
					combinedGeom.fill = geom.fill;
					combinedStyle = style;
					haveCombined = true;
				} else {
					if (!combinedStyle.hasFill && style.hasFill) {
						combinedStyle.hasFill = true;
						combinedStyle.fill = style.fill;
						combinedStyle.fillGradient = style.fillGradient;
					}
					if (combinedStyle.strokeWidth <= 0.f && style.strokeWidth > 0.f) {
						combinedStyle.stroke = style.stroke;
						combinedStyle.strokeGradient = style.strokeGradient;
						combinedStyle.strokeWidth = style.strokeWidth;
						combinedStyle.cap = style.cap;
						combinedStyle.join = style.join;
						combinedStyle.miterLimit = style.miterLimit;
					}
				}
				for (auto& path : geom.paths) combinedGeom.paths.push_back(std::move(path));
			} else {
				const size_t index = topo.library.size();
				geom.outlineRevision = scv::nextRevision();
				topo.library.push_back(std::move(geom));
				topo.rows.push_back({nextId++, index});
				styles.push_back(std::move(style));
				frame.pivots.push_back({pivX, pivY});
			}
		}
		if (haveCombined) {
			combinedGeom.outlineRevision = scv::nextRevision();
			topo.library.push_back(std::move(combinedGeom));
			topo.rows.push_back({1, 0});
			styles.push_back(std::move(combinedStyle));
			frame.pivots.push_back({0., 0.});
		}
		if (!topo.rows.empty()) frame.scene = scv::Scene(std::move(topo), 0, std::move(styles));
		return frame;
	}

	struct Result {
		std::vector<SvgFrame> frames;
		std::string error;
	};

	static Result parse(const SvgDoc& doc) {
		Result result;
		try {
			if (doc.svg.size() > maxSvgBytes) throw std::length_error("SVG > 512 KiB");
			auto base = parseImage(doc.svg);
			validateImage(base.get());
			Bounds original;
			original.include(*base);
			result.frames.push_back(parseFrame(base.get(), doc, original));
			if (doc.morphFrames.empty()) return result;
			try {
				if (doc.morphFrames.size() >= maxFrames) throw std::length_error("Need 2-32 SVG files");
				Bounds shared = original;
				std::vector<ImagePtr> targets;
				size_t bytes = doc.svg.size();
				for (const auto& frame : doc.morphFrames) {
					if (frame.svg.size() > maxSvgBytes || (bytes += frame.svg.size()) > maxMorphBytes)
						throw std::length_error("Morph SVG size limit");
					auto image = parseImage(frame.svg);
					validateImage(image.get());
					if (std::abs(image->width-base->width) > 1e-4 ||
					    std::abs(image->height-base->height) > 1e-4)
						throw std::invalid_argument("Morph canvas mismatch");
					shared.include(*image);
					targets.push_back(std::move(image));
				}
				std::vector<SvgFrame> frames;
				frames.push_back(parseFrame(base.get(), doc, shared));
				size_t points = frames.front().points;
				for (const auto& image : targets) {
					auto next = parseFrame(image.get(), doc, shared);
					if ((points += next.points) > scv::maxPoints)
						throw std::length_error("Morph path point limit");
					if (!frames.back().compatible(next))
						throw std::invalid_argument("Morph path mismatch");
					frames.push_back(std::move(next));
				}
				result.frames = std::move(frames);
			} catch (const std::exception& e) {
				// The static source is already parsed independently of all targets.
				result.error = e.what();
			}
		} catch (const std::exception& e) {
			result.frames.clear();
			result.error = e.what();
		}
		return result;
	}
};

// Every operation prepares a complete replacement document. The caller only
// records an undo action after all required reads succeed.
struct SvgFileLoader {
	static std::string pathString(const std::filesystem::path& path) {
		const auto utf8 = path.u8string();
		return std::string(utf8.begin(), utf8.end());
	}
	static bool read(const std::filesystem::path& path, SvgKeyframe& frame, std::string& error) {
		std::error_code ec;
		if (!std::filesystem::is_regular_file(path, ec)) { error = "File not found"; return false; }
		const auto size = std::filesystem::file_size(path, ec);
		if (ec || size == 0 || size > SvgDocumentParser::maxSvgBytes) {
			error = ec ? "Cannot read file size" : size == 0 ? "Empty file" : "SVG > 512 KiB";
			return false;
		}
		std::ifstream file(path, std::ios::binary);
		std::string raw(size_t(size), '\0');
		if (!file.read(raw.data(), std::streamsize(size)) || file.peek() != std::char_traits<char>::eof()) {
			error = "Read failed or file changed";
			return false;
		}
		bool sanitized = false;
		frame = {pathString(path.filename()), sanitizeSvgUtf8(raw, sanitized)};
		if (frame.svg.empty()) { error = "Empty SVG"; return false; }
		return true;
	}

	static void clearMorph(SvgDoc& doc) {
		doc.morphFrames.clear();
		doc.targetPath.clear();
		doc.folderPath.clear();
	}

	static bool source(SvgDoc& doc, const std::string& path, std::string& error) {
		SvgKeyframe frame;
		if (!read(std::filesystem::u8path(path), frame, error)) return false;
		doc.name = std::move(frame.name);
		doc.svg = std::move(frame.svg);
		doc.basePath = path;
		clearMorph(doc);
		return true;
	}

	static bool target(SvgDoc& doc, const std::string& path, std::string& error) {
		SvgKeyframe frame;
		if (!read(std::filesystem::u8path(path), frame, error)) return false;
		doc.morphFrames = {std::move(frame)};
		doc.targetPath = path;
		doc.folderPath.clear();
		return true;
	}

	static bool folder(SvgDoc& doc, const std::string& path, std::string& error) {
		std::vector<std::filesystem::path> paths;
		std::error_code ec;
		for (std::filesystem::directory_iterator it(std::filesystem::u8path(path), ec), end;
		     !ec && it != end; it.increment(ec)) {
			if (it->is_regular_file(ec)) {
				std::string extension = pathString(it->path().extension());
				for (auto& ch : extension) if (ch >= 'A' && ch <= 'Z') ch += 'a'-'A';
				if (extension == ".svg") paths.push_back(it->path());
			}
			if (ec) break;
			if (paths.size() > SvgDocumentParser::maxFrames) break;
		}
		if (ec || paths.size() < 2 || paths.size() > SvgDocumentParser::maxFrames) {
			error = "Need 2-32 SVG files";
			return false;
		}
		std::sort(paths.begin(), paths.end());
		std::vector<SvgKeyframe> frames;
		size_t total = 0;
		for (const auto& file : paths) {
			SvgKeyframe frame;
			if (!read(file, frame, error)) return false;
			if ((total += frame.svg.size()) > SvgDocumentParser::maxMorphBytes) {
				error = "Morph > 4 MiB";
				return false;
			}
			frames.push_back(std::move(frame));
		}
		doc.name = std::move(frames.front().name);
		doc.svg = std::move(frames.front().svg);
		frames.erase(frames.begin());
		doc.morphFrames = std::move(frames);
		doc.basePath = pathString(paths.front());
		doc.folderPath = path;
		doc.targetPath.clear();
		return true;
	}

	static bool reload(SvgDoc& doc, std::string& error) {
		if (!doc.folderPath.empty()) return folder(doc, doc.folderPath, error);
		SvgDoc next = doc;
		if (!doc.basePath.empty()) {
			SvgKeyframe frame;
			if (!read(std::filesystem::u8path(doc.basePath), frame, error)) return false;
			next.name = std::move(frame.name);
			next.svg = std::move(frame.svg);
		}
		if (!doc.targetPath.empty() && !target(next, doc.targetPath, error)) return false;
		doc = std::move(next);
		return true;
	}
};

} // namespace video
