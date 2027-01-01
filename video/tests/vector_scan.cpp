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
}
