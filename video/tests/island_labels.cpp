// Standalone CPU checks, no Rack or OpenGL required.
#include "../src/island_labels.hpp"
#include <cassert>
#include <iostream>
#include <set>

int main() {
	video::IslandLabels model;
	std::vector<uint8_t> mask;
	auto row=[&](std::initializer_list<uint8_t> cells,bool track=true) {
		mask=cells;
		model.analyze(mask,int(mask.size()),1,1,false,track);
	};
	row({0,0,1,1,0,1});
	auto a=model.previous[2], b=model.previous[5];
	row({1,0,1,1,0,1});
	assert(model.previous[2]==a && model.previous[5]==b && model.previous[0]!=a);
	row({1,0,1,1,0,1},false);
	assert(model.previous[0]==1 && model.previous[2]==2 && model.previous[5]==3);
	row({0,0,0,0,0,0});
	assert(model.regions.empty());
	model.reset();
	row({1,1,1,1,1,1});
	row({1,1,0,1,1,1});
	assert(model.previous[0]!=1 && model.previous[3]==1);
	row({1,1,1,1,1,1});
	assert(model.previous[0]==1);
	mask.assign(2048*1080,1);
	model.analyze(mask,2048,1080,1,true,true);
	assert(model.regions.size()==1 && model.regions[0].area==2048*1080);
	assert(model.regions[0].sumX==int64_t(2047)*1024*1080);
	for (int frame=0;frame<3;++frame) {
		mask.resize(512*256);
		for (int i=0;i<512*256;++i) mask[i]=(i+i/512+frame)%2;
		model.analyze(mask,512,256,1,false,true);
		assert(model.overflow && model.regions.size()==65535);
		std::set<uint16_t> ids;
		for (auto& r : model.regions) assert(r.id && ids.insert(r.id).second);
	}
	std::cout << "Islands CPU tracking, limits and ID wrap passed\n";
}
