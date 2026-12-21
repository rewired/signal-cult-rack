#pragma once
#include "grid_parameters.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace grid_rot {
constexpr int motion = int(ParameterId::Count);
constexpr int controls = motion + 1;
using Values = std::array<float,controls>;
constexpr int operators[] = {41,46,50,54,58,62,66,70,74,77,81,85,89};
static_assert(motion==93 && int(ParameterId::OpSmearEnabled)==operators[12]);

// Match the unsigned hash and birth-time cluster sampling in Grid Rot's params.js.
struct Areas {
	int cols=1, rows=1, count=0;
	float rect[16][4]{}, traits[16][2]{};
	static double hash(uint32_t n) {
		++n;
		for (int i=0;i<2;++i) n=(n^(n>>16))*0x45d9f3bu;
		return double(n^(n>>16))/4294967296.;
	}
	static int wrap(int x,int n) { return (x%n+n)%n; }
	void add(int x,int y,int w,int h,double level,uint32_t tick) {
		auto& r=rect[count];
		r[0]=x; r[1]=y;
		r[2]=std::clamp(w,1,cols); r[3]=std::clamp(h,1,rows);
		traits[count][0]=level; traits[count][1]=tick%65536;
		++count;
	}
	void update(int width,int height,const Values& v,double time) {
		double error=1e30;
		count=0;
		for (int y=1;y<=24;++y) for (int x=1;x<=24;++x) {
			double e=std::abs(std::log(double(x)*height/(double(y)*width)));
			if (e<error-1e-10) { cols=x*v[0]; rows=y*v[0]; error=e; }
		}
		constexpr double tau=6.283185307179586;
		int mode=int(v[motion]);
		if (mode!=4) {
			double phase=time*v[3];
			int n=cols*rows, tick=int(std::floor(phase)), idx=wrap(mode==1?-tick:tick,n);
			if (mode==2) idx=int(hash(tick)*n);
			if (mode==3) idx=int(std::round((1.-std::cos(phase*tau/n))*.5*(n-1)));
			add(idx%cols,idx/cols,v[1],v[2],1.,tick);
			return;
		}
		double life=v[5], spread=v[6];
		for (int i=0;i<v[4];++i) {
			uint32_t lane=uint32_t(v[7])*131+i*977;
			double period=life*(1.+spread*(hash(lane)-.5)), phase=time/period+hash(lane+1);
			uint32_t cycle=uint32_t(phase), key=lane+cycle*7919u;
			if (phase-cycle>=1.-spread*(.1+hash(key+2)*.3)) continue;
			int x=int(hash(key+3)*cols), y=int(hash(key+4)*rows);
			if (hash(key+20)<v[8]) {
				double birth=(cycle-hash(lane+1))*period;
				int epoch=int(std::floor(birth/(life*4.)));
				uint32_t center=uint32_t(v[7])*313+(i%int(v[9]))*3571+uint32_t(epoch)*104729u;
				double angle=hash(key+21)*tau, radius=std::sqrt(hash(key+22))*v[10];
				x=wrap(int(hash(center+51)*cols)+int(std::floor(.5+std::cos(angle)*radius)),cols);
				y=wrap(int(hash(center+52)*rows)+int(std::floor(.5+std::sin(angle)*radius)),rows);
			}
			add(x,y,int(std::round(v[1]*(1.-spread*hash(key+5)*.8))),
				int(std::round(v[2]*(1.-spread*hash(key+6)*.8))),1.-spread*hash(key+7)*.7,key);
		}
	}
};
}
