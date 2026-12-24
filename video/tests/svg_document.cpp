// Exercise the exact parser and disk loader used by Vector SVG without Rack.
#define NANOSVG_IMPLEMENTATION
#include "../src/svg_document.hpp"
#include <scv/mesh.hpp>
#include <cassert>
#include <chrono>
#include <iostream>

using namespace video;
using namespace scv;

static std::string svg(const std::string& body) {
    return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"+body+"</svg>";
}
static bool near(double a, double b, double tolerance = 1e-5) {
    return std::abs(a-b) < tolerance;
}
static double area(const Mesh& mesh) {
    double sum = 0.;
    for (size_t i = 0; i+2 < mesh.size(); i += 3)
        sum += std::abs((mesh[i+1]-mesh[i]).cross(mesh[i+2]-mesh[i]))*.5;
    return sum;
}
static SvgDoc document(const std::string& body) {
    SvgDoc doc;
    doc.svg = svg(body);
    return doc;
}
static SvgDocumentParser::Result parse(const SvgDoc& doc, size_t count = 1) {
    auto result = SvgDocumentParser::parse(doc);
    assert(result.error.empty());
    assert(result.frames.size() == count);
    return result;
}

static void checkFallback(SvgDoc doc, const std::string& target) {
    const auto staticSource = parse(doc).frames.front();
    doc.morphFrames = {{"target", target}};
    const auto result = SvgDocumentParser::parse(doc);
    assert(!result.error.empty() && result.frames.size() == 1);
    const auto& fallback = result.frames.front();
    assert(fallback.scene.size() == staticSource.scene.size());
    assert(near(fallback.scene.topology().library[0].paths[0].start.x,
                staticSource.scene.topology().library[0].paths[0].start.x));
    assert(near(fallback.pivots[0].x, staticSource.pivots[0].x));
}

static void checkFiles() {
    namespace fs = std::filesystem;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto folder = fs::temp_directory_path()/ ("sc-svg-regression-"+std::to_string(stamp));
    assert(fs::create_directory(folder));
    const auto first = folder/"01.SVG", second = folder/"02.sVg", separate = folder/"03.svg";
    const auto write = [](const fs::path& path, const std::string& content) {
        std::ofstream file(path, std::ios::binary);
        file << content;
        assert(file.good());
    };
    const std::string a = svg("<circle cx='30' cy='50' r='8'/>"), b = svg("<circle cx='60' cy='50' r='12'/>"),
        c = svg("<circle cx='70' cy='50' r='16'/>");
    write(first, a); write(second, b); write(separate, c);
    SvgDoc doc;
    std::string error;
    assert(SvgFileLoader::folder(doc, SvgFileLoader::pathString(folder), error));
    assert(doc.name == "01.SVG" && doc.svg == a && doc.morphFrames.size() == 2);
    assert(doc.morphFrames[0].name == "02.sVg" && doc.morphFrames[1].svg == c);
    const SvgDoc old = doc;
    assert(SvgFileLoader::source(doc, SvgFileLoader::pathString(second), error));
    assert(doc.svg == b && doc.folderPath.empty() && doc.morphFrames.empty());
    // Undo restores both the document and its disk binding.
    doc = old;
    write(first, c);
    assert(SvgFileLoader::reload(doc, error) && doc.svg == c && doc.morphFrames.size() == 2);
    assert(SvgFileLoader::target(doc, SvgFileLoader::pathString(second), error));
    assert(doc.folderPath.empty() && doc.morphFrames.size() == 1);
    write(second, a);
    assert(SvgFileLoader::reload(doc, error) && doc.morphFrames[0].svg == a);
    const SvgDoc beforeFailure = doc;
    assert(fs::remove(second));
    assert(!SvgFileLoader::reload(doc, error) && doc == beforeFailure);
    SvgFileLoader::clearMorph(doc);
    assert(SvgFileLoader::reload(doc, error) && doc.morphFrames.empty() && doc.svg == c);
    assert(fs::remove(first));
    assert(fs::remove(separate));
    assert(fs::remove(folder));
}

int main() {
    for (const auto& preset : svgPresets()) {
        SvgDoc doc;
        doc.svg = preset.svg;
        assert(parse(doc).frames[0].scene.size() > 0);
        doc.grouping = 1;
        assert(parse(doc).frames[0].scene.size() == 1);
    }

    // Filling closes the contour implicitly. Stroking uses its original caps.
    auto open = document("<path d='M10 10 L90 10 L50 90' fill='red' stroke='black' stroke-width='2'/>");
    auto frame = parse(open).frames.front();
    const auto& geometry = frame.scene.topology().library.front();
    const auto& path = geometry.paths.front();
    assert(!path.closed && path.fillOpen);
    assert(near(area(triangulate(geometry,.001)), 1.28));
    auto closed = open;
    closed.svg = svg("<path d='M10 10 L90 10 L50 90 Z' fill='red' stroke='black' stroke-width='2'/>");
    const auto closedFrame = parse(closed).frames.front();
    assert(area(triangulateStroke(geometry,.04,LineCap::Butt,LineJoin::Bevel,4.,.001)) <
           area(triangulateStroke(closedFrame.scene.topology().library[0],.04,LineCap::Butt,LineJoin::Bevel,4.,.001)));

    // Paint override preserves both shape opacity and the original paint alpha.
    auto transparent = document("<rect x='10' y='10' width='80' height='80' opacity='.4' fill='red' fill-opacity='.5' stroke='blue' stroke-opacity='.25' stroke-width='3' stroke-linecap='square'/>");
    const auto painted = parse(transparent).frames.front().scene.styles()[0];
    transparent.keepColors = false;
    const auto white = parse(transparent).frames.front().scene.styles()[0];
    assert(near(white.opacity, .4) && white.fill.a == painted.fill.a && white.stroke.a == painted.stroke.a);
    assert(white.fill.r == 1.f && white.fill.g == 1.f && white.stroke.r == 1.f && white.cap == LineCap::Square);

    // Gradient coordinates follow the same normalized local geometry as the fill.
    auto gradientDoc = document("<!-- url( is not a paint reference --><defs><linearGradient id='g' spreadMethod='reflect'><stop offset='0' stop-color='red' stop-opacity='.5'/><stop offset='.5' stop-color='green'/><stop offset='.5' stop-color='blue'/><stop offset='1' stop-color='white'/></linearGradient></defs><g fill-opacity='.5'><rect x='10' y='10' width='80' height='80' fill='url(#g)' opacity='.4'/></g>");
    const auto gradient = parse(gradientDoc).frames.front().scene.styles()[0].fillGradient;
    assert(gradient && gradient->stops.size() == 4 && gradient->spread == Gradient::Spread::Reflect);
    assert(near(gradient->localToGradient({-.8,0}).y,0.) && near(gradient->localToGradient({.8,0}).y,1.));
    assert(gradient->sample(0).r == 1.f && near(gradient->sample(0).a,.25,.005));
    assert(near(gradient->sample(1).a,.5,.005));
    assert(gradient->sample(.5f, true).g > .49f && gradient->sample(.5f).b == 1.f);
    gradientDoc.keepColors = false;
    const auto whiteGradient = parse(gradientDoc).frames.front().scene.styles()[0].fillGradient;
    assert(whiteGradient->sample(0).a == gradient->sample(0).a && whiteGradient->sample(.5f).r == 1.f);
    auto radial = document("<defs><radialGradient id='g'><stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue'/></radialGradient></defs><circle cx='50' cy='50' r='40' fill='url(#g)'/>");
    const auto radialPaint = parse(radial).frames.front().scene.styles()[0].fillGradient;
    assert(radialPaint && radialPaint->type == Gradient::Type::Radial);
    assert(near(radialPaint->localToGradient({0,0}).length(),0.) && near(radialPaint->localToGradient({.8,0}).length(),1.));
    auto gradientStroke = document("<defs><linearGradient id='g' spreadMethod='repeat'><stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue'/></linearGradient></defs><path d='M10 10L90 90' style='fill:none; stroke:url(#g); stroke-opacity:.25; stroke-width:4'/>");
    const auto strokeStyle = parse(gradientStroke).frames.front().scene.styles()[0];
    assert(!strokeStyle.hasFill && strokeStyle.strokeWidth>0.f && strokeStyle.strokeGradient);
    assert(strokeStyle.strokeGradient->spread==Gradient::Spread::Repeat);
    assert(near(strokeStyle.strokeGradient->sample(.5f).a,.25,.005));
    Style solid = strokeStyle;
    solid.strokeGradient.reset();
    solid.stroke={1.f,1.f,1.f,1.f};
    const auto blend = blendStyle(strokeStyle,solid,.5f);
    assert(blend.strokeGradient && near(blend.strokeGradient->sample(0).g,.5));

    // Same topology, different size/position/appearance at three keyframes.
    auto morph = document("<circle cx='20' cy='50' r='10' fill='red'/>");
    morph.morphFrames = {{"middle",svg("<circle cx='50' cy='50' r='15' fill='green'/>")},
                         {"end",svg("<circle cx='80' cy='50' r='20' fill='blue'/>")}};
    const auto keys = parse(morph,3).frames;
    assert(keys.front().pivots[0].x < keys[1].pivots[0].x && keys[1].pivots[0].x < keys.back().pivots[0].x);
    const auto mid = interpolateSvgMorph(keys[0].scene,keys[1].scene,.5);
    const auto reverse = interpolateSvgMorph(keys[1].scene,keys[0].scene,.5);
    assert(near(mid.topology().library[0].paths[0].start.x,reverse.topology().library[0].paths[0].start.x));
    assert(near(mid.styles()[0].fill.r,.5) && near(mid.styles()[0].fill.g,keys[1].scene.styles()[0].fill.g*.5));
    assert(interpolateSvgMorph(keys[0].scene,keys[1].scene,0.).revisions().topology == keys[0].scene.revisions().topology);
    assert(interpolateSvgMorph(keys[0].scene,keys[1].scene,1.).revisions().topology == keys[1].scene.revisions().topology);
    auto colors = document("<circle cx='50' cy='50' r='10' fill='red'/>");
    colors.morphFrames = {{"target",svg("<circle cx='50' cy='50' r='10' fill='blue'/>")}};
    const auto colorKeys = parse(colors,2).frames;
    const auto colorMid = interpolateSvgMorph(colorKeys[0].scene,colorKeys[1].scene,.5);
    assert(colorMid.revisions().topology == colorKeys[0].scene.revisions().topology);
    assert(near(colorMid.styles()[0].fill.r,.5) && near(colorMid.styles()[0].fill.b,.5));

    auto winding = document("<path d='M20 20L80 20L80 80L20 80Z'/>");
    checkFallback(winding, svg("<path d='M20 20L20 80L80 80L80 20Z'/>"));
    winding.grouping = 1;
    checkFallback(winding, svg("<path d='M20 20L20 80L80 80L80 20Z'/>"));
    auto compound = document("<rect x='10' y='10' width='20' height='20'/><rect x='50' y='50' width='20' height='20'/>");
    compound.grouping = 1;
    checkFallback(compound, svg("<path d='M10 10H30V30H10Z M50 50H70V70H50Z'/>"));
    checkFallback(compound, svg("<rect x='10' y='10' width='20' height='20'/><rect x='50' y='50' width='20' height='20' fill-rule='evenodd'/>"));

    auto staticDoc = document("<rect x='10' y='10' width='1' height='1' stroke='black' stroke-width='1'/>");
    checkFallback(staticDoc, svg("<rect x='10' y='10' width='1' height='1' stroke='black' stroke-width='3e38'/>"));
    checkFallback(staticDoc, "<svg viewBox='0 0 200 200'><rect width='10' height='10'/></svg>");
    checkFallback(staticDoc, "invalid");
    checkFallback(staticDoc, std::string(SvgDocumentParser::maxSvgBytes+1, ' '));
    auto tooMany = staticDoc;
    tooMany.morphFrames.assign(SvgDocumentParser::maxFrames,{"target",staticDoc.svg});
    assert(SvgDocumentParser::parse(tooMany).frames.size()==1);
    tooMany.morphFrames.pop_back();
    assert(parse(tooMany,SvgDocumentParser::maxFrames).frames.size()==SvgDocumentParser::maxFrames);
    auto invalid = staticDoc;
    invalid.svg = "invalid";
    assert(SvgDocumentParser::parse(invalid).frames.empty());
    auto invisible = document("<rect width='80' height='80' fill='none' stroke='none'/>");
    const auto invisibleScene = parse(invisible).frames.front().scene;
    assert(!invisibleScene.styles()[0].hasFill && invisibleScene.styles()[0].strokeWidth == 0.f);

    checkFiles();
    // A dense legal SVG exercises the lightweight convex-fill path. This is a
    // CPU smoke measurement, not a machine-dependent time assertion.
    for (int count : {5000,10000}) {
        std::string denseA="<svg viewBox='0 0 1000 1000'>", denseB=denseA;
        for (int i = 0; i < count; ++i) {
            const auto position = "cx='"+std::to_string(10+(i%50)*20)+"' cy='"+std::to_string(10+(i/50)*20)+"'";
            denseA += "<circle "+position+" r='5'/>";
            denseB += "<circle "+position+" r='8'/>";
        }
        SvgDoc heavy;
        heavy.svg = denseA+"</svg>";
        heavy.morphFrames = {{"target",denseB+"</svg>"}};
        assert(heavy.svg.size() < SvgDocumentParser::maxSvgBytes);
        auto dense = parse(heavy,2).frames;
        const auto start = std::chrono::steady_clock::now();
        const auto scene = interpolateCompatibleSvgMorph(dense[0].scene,dense[1].scene,.5);
        size_t vertices = 0;
        for (const auto& g : scene.topology().library) vertices += triangulate(g,.5/2048.).size();
        const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        assert(scene.size() == size_t(count) && vertices >= size_t(count)*3);
        std::cout << "SVG " << count << "-shape interpolation + triangulation: " << ms << " ms\n";
        if (count == 10000) {
            // Keep the source independent of the vector that assign() replaces.
            const auto target = heavy.morphFrames.front();
            heavy.morphFrames.assign(8, target);
            assert(heavy.svg.size() + 8 * target.svg.size() <= SvgDocumentParser::maxMorphBytes);
            assert(dense[0].points + 8 * dense[1].points > scv::maxPoints);
            const auto limited = SvgDocumentParser::parse(heavy);
            assert(limited.frames.size()==1 && limited.error=="Morph path point limit");
        }
    }
    std::cout << "SVG document regression tests passed\n";
}
