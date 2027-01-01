#include "../src/vector_motion_core.hpp"
#include <cassert>

int main() {
	using namespace video::motion;
	using namespace scv;
	using T = Segment::Type;
	auto circlePath = circle(.4).paths.front();
	assert(anchors(circlePath)==4);
	auto seam = circlePath.start;
	// NanoSVG explicitly closes an already closed circle.
	circlePath.segments.push_back({T::Cubic,seam,seam,seam});
	assert(anchors(circlePath)==4);
	Path poly{{0,0},{{T::Line,{1,0}},{T::Line,{0,1}}},true};
	assert(anchors(poly)==3);
	poly.closed = false;
	poly.segments.push_back({T::Line,{0,0}});
	assert(anchors(poly)==4);
	poly.closed = true;
	assert(anchors(poly)==3);
	Scene source({{{{circlePath,poly}}},{{7,0}}});
	assert(count(source.topology())==7);
	auto repeated = source.replicate(80,0,[](size_t){ return Affine{}; });
	assert(count(repeated.topology())==560);
	auto parts = std::make_shared<std::vector<Part>>();
	parts->push_back({0,{}});
	parts->push_back({0,{}});
	Topology text{{circle(.4)},{{42,group,noParent,parts}}};
	assert(count(text)==8);

	Motion orbit{0,0,.1,.25,0};
	auto moved = repeated.deformPaths(orbit);
	assert(moved.size()==repeated.size());
	assert(moved.topology().rows[2].id==repeated.topology().rows[2].id);
	assert(moved.revisions().topology!=repeated.revisions().topology);
	assert(moved.find("random")==repeated.find("random"));
	const auto& path = moved.topology().library[0].paths[0];
	assert(same(path.start,path.segments.back().end));
	assert(same(path.start,path.segments[3].end));
	assert(std::abs((path.start-seam).length()-.1)<1e-10);
	assert((path.segments[0].c1-path.start-(circlePath.segments[0].c1-seam)).length()<1e-10);
	assert(same(repeated.topology().library[0].paths[0].start,seam));
	auto offset = orbit.delta(3);
	orbit.turn += .5;
	assert((offset+orbit.delta(3)).length()<1e-10);
	Motion noise{.05,2.,0,0,0};
	auto a = noise.delta(1);
	assert(a.length()<=.05 && !same(a,noise.delta(2)));
	noise.tick -= 1e-6;
	assert((noise.delta(1)-a).length()<1e-9);
	noise.tick += 2e-6;
	assert((noise.delta(1)-a).length()<1e-9);
	Path line{{0,0},{{T::Cubic,{3,0},{1,0},{2,0}}},false};
	noise(line,5);
	auto& edge = line.segments.front();
	assert((edge.c1-(line.start*2+edge.end)/3.).length()<1e-10);
	noise.handles = 1.;
	noise(line,5);
	assert((edge.c1-(line.start*2+edge.end)/3.).length()>1e-6);
}
