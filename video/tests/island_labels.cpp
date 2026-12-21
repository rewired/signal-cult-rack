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
	auto a=model.idAt(2), b=model.idAt(5);
	row({1,0,1,1,0,1});
	assert(model.idAt(2)==a && model.idAt(5)==b && model.idAt(0)!=a);
	row({1,0,1,1,0,1},false);
	assert(model.idAt(0)==1 && model.idAt(2)==2 && model.idAt(5)==3);
	row({0,0,0,0,0,0});
	assert(model.regions.empty());
	model.reset();
	row({1,1,1,1,1,1});
	row({1,1,0,1,1,1});
	assert(model.idAt(0)!=1 && model.idAt(3)==1);
	row({1,1,1,1,1,1});
	assert(model.idAt(0)==1);
	// Compact labels can be reordered relative to persistent IDs. After
	// merging equal spans, the lower persistent ID must win the tie.
	model.reset();
	row({0,0,0,1,1});
	row({1,1,0,1,1});
	assert(model.labels[0]==1 && model.idAt(0)==2 && model.idAt(3)==1);
	row({1,1,1,1,1});
	assert(model.idAt(0)==1 && model.idAt(4)==1);
	row({0,0,0,0,0});
	row({1,1,1,1,1});
	assert(model.idAt(0)==3);
	row({1,1,0,1,1},false);
	row({1,1,1,1,1});
	assert(model.idAt(0)==1);
	row({0,0,1,1});
	assert(!model.idAt(0) && model.idAt(2)==1);

	// The long second run must find both shorter runs on the previous row.
	// The final corner only touches the bridge diagonally.
	for (bool diagonal : {false,true}) {
		mask = {0,1,1,0,1,0,0,
		        1,1,1,1,1,1,0,
		        0,0,0,0,0,0,1};
		model.analyze(mask,7,3,2,diagonal,false);
		assert(model.regions.size()==1);
		const auto& r=model.regions[0];
		assert(r.area==9+diagonal && r.left==0 && r.right==5+diagonal);
		assert(r.bottom==0 && r.top==1+diagonal);
		assert(r.sumX==22+6*diagonal && r.sumY==6+2*diagonal);
		assert(model.labels[4]==1 && model.labels.back()==diagonal);
	}
	// Unaligned rows, short tails and nonzero values anywhere in a word.
	for (int width = 7; width <= 25; ++width) {
		for (int x = 0; x < width; ++x) {
			mask.assign(width*3, 0);
			std::fill(mask.begin(), mask.begin()+width, 255);
			mask[width+x] = 128;
			mask[2*width+x] = 1;
			model.analyze(mask,width,3,1,false,false);
			assert(model.regions.size()==1 && model.regions[0].area==width+2);
			assert(model.labels[2*width+x]==1);
		}
	}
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
