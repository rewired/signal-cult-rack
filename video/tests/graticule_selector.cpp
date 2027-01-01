#include "../src/graticule_selector.hpp"
#include <cassert>
#include <limits>

int main() {
	using video::GraticuleSelector;
	for(bool skip : {false,true}) {
		int first=skip?1:0, bins=5-first;
		const float step=10.f/bins;
		for(int base=0;base<=4;++base) {
			GraticuleSelector s;
			assert(s.process(base,false,skip,1.f,8.f)==base);
			assert(s.process(base,true,skip,0.f,8.f)==base);
			assert(s.process(base,true,skip,1.f,0.f)==std::max(first,base));
			assert(s.process(base,true,skip,1.f,std::numeric_limits<float>::quiet_NaN())==base);
		}
		for(int i=1;i<bins;i++) {
			GraticuleSelector s;
			float threshold=i*step;
			auto select=[&](float v){return s.process(0,true,skip,1.f,v);};
			assert(select(threshold-.05f)==first+i-1);
			assert(select(threshold+.01f)==first+i-1);
			assert(select(threshold+.05f)==first+i);
			assert(select(threshold-.01f)==first+i);
			assert(select(threshold-.05f)==first+i-1);
			assert(select(12.f)==4);
			assert(select(-12.f)==first);
			assert(s.process(4,true,skip,-1.f,threshold+.05f)==4-i);
		}
	}
	GraticuleSelector s;
	assert(s.process(0,true,false,1,1.99f)==0);
	assert(s.process(0,true,true,1,1.99f)==1);
	assert(s.process(4,true,true,-1,10)==1);
	assert(s.process(0,true,true,.5f,10)==3);
	assert(s.process(2,true,false,1,-5)==0);
}
