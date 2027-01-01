#include "../src/vector_scan.hpp"
#include <cassert>
#include <cmath>

int main() {
	using namespace video;
	VectorScan scan;
	luma::Picture picture;
	assert(!scan.encode(scv::Scene(), picture));
	scv::Scene circle({{scv::circle(.6)}, {{1,0}}});
	assert(scan.encode(circle, picture));
	for (int i=0; i<luma::count; ++i) {
		double angle = 6.283185307179586 * i / luma::count;
		assert(std::abs(picture.blocks[i][0] - 3.*std::cos(angle)) < .003);
		assert(std::abs(picture.blocks[i][1] - 3.*std::sin(angle)) < .003);
	}
	auto shifted = circle.transform([](size_t) {
		scv::Transform t;
		t.position = {.8, -.8};
		return t;
	});
	assert(scan.encode(shifted, picture));
	assert(picture.blocks[0][0] == 5.f);
	assert(picture.blocks[3*luma::count/4][1] == -5.f);

	// Two disjoint open contours. The jump between them consumes no samples.
	scv::Geometry lines;
	using T = scv::Segment::Type;
	lines.paths.push_back({{-.5,-.5},{{T::Line,{.5,-.5}}},false});
	lines.paths.push_back({{-.5,.5},{{T::Line,{.5,.5}}},false});
	assert(scan.encode(scv::Scene({{lines}, {{1,0}}}), picture));
	for (int i=0; i<luma::count; ++i)
		assert(picture.blocks[i][1] == (i<luma::count/2 ? -2.5f : 2.5f));

	scv::Style invisible;
	invisible.opacity = 0;
	assert(!scan.encode(scv::Scene({{lines}, {{1,0}}},0,{invisible}), picture));

	// An instanced drawing must produce exactly the same XY voltages as
	// independent copies, including the point limit on repeated contours.
	auto compare = [&](scv::Geometry shape, size_t count) {
		scv::Topology shared, copies;
		shared.library.push_back(shape);
		for (size_t i = 0; i < count; ++i) {
			shared.rows.push_back({i+1, 0});
			copies.library.push_back(shape);
			copies.rows.push_back({i+1, i});
		}
		auto place = [](size_t i) {
			scv::Transform t;
			t.position = {.04 * double(i%13) - .25, .08 * double(i%7) - .25};
			t.scale = i%9 < 6 ? scv::Vec{1,1} : scv::Vec{.25,.4};
			t.radians = i%2 ? 0. : 1.5;
			return t;
		};
		luma::Picture reference;
		assert(scan.encode(scv::Scene(std::move(copies)).transform(place), reference));
		const size_t edges = scan.edges.size();
		assert(scan.encode(scv::Scene(std::move(shared)).transform(place), picture));
		assert(edges == scan.edges.size());
		assert(reference.blocks == picture.blocks);
	};
	compare(lines, 64);
	compare(scv::circle(.6), 512);
	compare(scv::circle(.2), 128);

	// Each explicit return to the start consumes a point even though the
	// closing duplicate is discarded. 16,384 triangles use all 65,536 points.
	scv::Geometry triangle;
	triangle.paths.push_back({{0,0},{{T::Line,{1,0}},{T::Line,{0,1}},{T::Line,{0,0}}},true});
	auto grid = scv::Scene({{triangle}, {{1,0}}}).replicate(17000, 0,
		[](size_t) { return scv::Affine{}; });
	assert(scan.encode(grid, picture));
	assert(scan.edges.size() == 3 * 16384);
}
