#include "../src/luma_codec.hpp"
#include <cassert>
#include <cstdio>

int main() {
	using namespace video::luma;
	std::array<bool,count*16> seen{};
	for (int i=0;i<count;++i) {
		for (int delay=0;delay<=64;++delay)
			assert(phaseIndex(i+1+delay,1+delay)==i);
		for (int c=0;c<16;++c) {
			int pos=offset(i,c);
			assert(pos>=0 && pos<count*16 && !seen[pos]);
			seen[pos]=true;
		}
	}
	float worst=0;
	for (unsigned pattern=0;pattern<65536;++pattern) {
		Block input;
		float avg=0, checker=0;
		auto sign=[](int j){return ((j^(j>>2))&1) ? -1.f : 1.f;};
		for (int j=0;j<16;++j) {
			input[j]=(pattern>>j)&1 ? 5.f : -5.f;
			avg+=input[j]/16;
			checker+=sign(j)*input[j]/16;
		}
		auto wire=codec.encode(input);
		float sum=0;
		for (float v : wire) {
			assert(std::abs(v)<5.00001f);
			sum+=v;
		}
		assert(wire[0]==avg);
		worst=std::max(worst,std::abs(sum-avg));
		auto result=codec.decode(wire);
		for (int j=0;j<16;++j)
			assert(std::abs(result[j]-input[j]+sign(j)*checker)<.00001f);
	}
	assert(worst<.00001f);
	std::printf("PASS 65536 blocks, max mono sum error %.8g V\n",worst);
}
