#pragma once
#include "luma_codec.hpp"

namespace video::luma {

// Render-thread only. The audio callback supplies 27 lines plus the history
// and lookahead for 29 overlapping 384-sample windows. At 48 kHz: 8 ms / 1 ms.
struct Analysis {
	static constexpr int rows = height + 2, stride = 200, bins = 384;
	enum Path { Polar, Carrier, Pulse, Cubic, Bands };
	int path = Polar, group = 0, layers = 1;
	dsp::ComplexFFT forward{bins}, expanded{4*bins};
	alignas(16) float in[2*bins]{}, spectrum[8*bins]{}, samples[8*bins]{};
	float taper[bins]{};
	using Texel = std::array<float, 4>;
	std::vector<Texel> table;
	Analysis() {
		for (int i=0; i<bins; ++i)
			taper[i] = .5f - .5f*std::cos(2.f*M_PI*i/(bins-1));
	}
	const char* name() const {
		static constexpr const char* names[] = {"Phase","Carrier","Pulse","Waveform","Bands"};
		return names[path];
	}

	void prepare(const Window& frame) {
		std::array<int, rows> groups{};
		int binary = 0, wide = 0;
		bool split = frame.mode == Adaptive;
		float highest = 0;
		std::array<int,25> layer{};
		layers = 1;
		table.assign(stride*rows, Texel{});
		for (int y=0; y<rows; ++y) {
			const auto* w = frame.data.data() + y*width;
			float lo = 1, hi = -1;
			bool rails = true;
			for (int i=0; i<bins; ++i) {
				in[2*i] = w[i]*taper[i];
				lo = std::min(lo,w[i]); hi = std::max(hi,w[i]);
				rails &= std::abs(w[i]) > .97f;
			}
			binary += rails && hi-lo>1.9f;
			forward.fft(in,spectrum);
			float power[193], sum=1e-14f, moment=0.f, peak=0.f;
			std::fill(spectrum+386,spectrum+8*bins,0.f);
			for (int i=0; i<=192; ++i) {
				const float gain = (i && i<192) ? 2.f : 1.f;
				float a = spectrum[2*i] *= gain;
				float b = spectrum[2*i+1] *= gain;
				power[i] = a*a+b*b;
				peak = std::max(peak,power[i]);
				sum += power[i]; moment += power[i]*i;
			}
			const float center = moment/sum;
			groups[y] = int(std::round(center/8));
			float variance=0;
			std::vector<int> peaks, gaps;
			for (int i=0; i<=192; ++i) {
				variance += power[i]*(i-center)*(i-center);
				if (i && i<192 && power[i]>.005f*peak && power[i]>power[i-1] && power[i]>=power[i+1]) {
					if (!peaks.empty()) gaps.push_back(i-peaks.back());
					peaks.push_back(i);
				}
			}
			const float weight = std::clamp((std::sqrt(variance/sum)/8-.073f)*19,0.f,1.f);
			highest = std::max(highest,weight);
			expanded.ifft(spectrum,samples);
			for (int j=0; j<192; ++j) {
				int p=672+j;
				float gain=1.f/(bins*crossfade(taper[p/4],taper[p/4+1],float(p%4)*.25f));
				table[y*stride+4+j]={samples[2*p]*gain,samples[2*p+1]*gain,weight,0.f};
			}
			std::sort(gaps.begin(),gaps.end());
			float gap = gaps.empty()?0.f:.5f*(gaps[gaps.size()/2]+gaps[(gaps.size()-1)/2]);
			wide += gap>=6;
			bool harmonic = !peaks.empty() && peaks[0]>2;
			for (int k : peaks) harmonic &= std::abs(std::remainder(float(k)/peaks[0],1.f))<.05f;
			split &= gap>=6 && !rails && !harmonic;
			if (!split) continue;
			// Assign each spectral region to the closest horizontal harmonic.
			const int pivot = int(std::min_element(peaks.begin(),peaks.end(),[&](int a,int b){
				return std::abs(a-center)<std::abs(b-center);
			})-peaks.begin());
			bool comb = peaks.size()>=4 && std::count_if(gaps.begin(),gaps.end(),
				[gap](int g){return std::abs(g-gap)<=1;})>.55f*gaps.size();
			int label[193]{};
			for (int i=0,k=0; i<=192; ++i) {
				if (k+1<int(peaks.size()) && 2*i>peaks[k]+peaks[k+1]) ++k;
				int n = int(std::round(peaks[k]/8.f));
				if (comb) n=int(std::abs(std::round(peaks[pivot]/8.f)+std::round((peaks[k]-peaks[pivot])/gap)*std::round(gap/8)));
				label[i]=std::min(n,24);
				if (!layer[label[i]]) layer[label[i]]=layers++;
			}
			table.resize(layers*stride*rows);
			for (int n=0;n<25;++n) if (layer[n]) {
				std::fill(in,in+2*bins,0.f);
				for (int i=0;i<192;++i) if (label[i]==n) {
					in[2*i]=spectrum[2*i]; in[2*i+1]=spectrum[2*i+1];
				}
				forward.ifft(in,samples);
				for (int j=0;j<48;++j) {
					int p=168+j;
					float a=samples[2*p]/(bins*taper[p]), b=samples[2*p+1]/(bins*taper[p]);
					float phi=2*M_PI*n*j/48;
					float c=std::cos(phi),s=std::sin(phi);
					table[(layer[n]*rows+y)*stride+4+j]={a*c+b*s,b*c-a*s,float(n),0};
				}
			}
			for (int i=1;i<2*bins;i+=2) in[i]=0;
		}
		std::sort(groups.begin(),groups.end());
		group=groups[rows/2];
		path = frame.mode==Waveform ? Cubic : frame.mode==Phase ? Polar :
			binary>rows/2 ? Pulse : highest<.002f ? Polar : split ? Bands : wide>rows/2 ? Cubic : Carrier;
		if (path!=Bands) layers=1;
		// Copy a short guard region so linear filtering crosses scan lines.
		for (int l=0;l<layers;++l) {
			const int span=l?48:192;
			for(int y=0;y<rows;++y) for(int j=0;j<4;++j) {
				auto* row=table.data()+(l*rows+y)*stride;
				row[j]=y ? row[j-stride+span] : row[4];
				row[4+span+j]=y+1<rows ? row[stride+4+j] : row[3+span];
			}
		}
	}
};

inline constexpr char reconstruction[] = R"GLSL(
#version 120
uniform sampler2D image;
uniform int shape;
uniform vec3 controls;
varying vec2 uv;
vec3 lineAt(float x,float y,float layer) {
	return texture2D(image,vec2((x+4.5)/200.0,(clamp(y,0.0,28.0)+0.5+layer*29.0)/(29.0*controls.y))).rgb;
}
float decodeSignal(vec2 p) {
	float y=floor(p.y), f=fract(p.y), x=p.x*4.0;
	if(shape==2) return sign(lineAt(4.0*floor(p.x+.5),floor(p.y+.5),0.0).r);
	float t=p.x+48.0*p.y;
	float row=floor(t/48.0), col=mod(t,48.0);
	if(shape==4) {
		float sum=0.0;
		for(int j=1;j<26;j++) {
			if(float(j)>=controls.y) break;
			vec3 e=lineAt(col,row,float(j));
			float phi=6.28318530718*floor(e.z+.5)*p.x/48.0;
			sum+=dot(e.xy,vec2(cos(phi),-sin(phi)));
		}
		return sum;
	}
	vec3 a=lineAt(x,y,0.0), b=lineAt(x,y+1.0,0.0);
	if(shape==3) {
		float u=lineAt(x,y-1.0,0.0).x, v=lineAt(x,y+2.0,0.0).x;
		return a.x+.5*f*(b.x-u+f*(2.0*u-5.0*a.x+4.0*b.x-v+f*(3.0*(a.x-b.x)+v-u)));
	}
	vec2 z=lineAt(4.0*col,row,0.0).xy;
	float phase=6.28318530718*controls.x*f;
	float carrier=dot(z,vec2(cos(phase),sin(phase)));
	float w=shape==1 ? mix(a.z,b.z,f) : 0.0;
	if(w>=1.0) return carrier;
	float ma=length(a.xy), mb=length(b.xy);
	float start=ma>0.000001 ? atan(a.y,a.x):0.0;
	float delta=min(ma,mb)>0.000001 ? atan(a.x*b.y-a.y*b.x,dot(a.xy,b.xy)):0.0;
	return mix(mix(ma,mb,f)*cos(start+f*delta),carrier,w);
}
void main() {
	vec2 p=vec2(uv.x,1.0-uv.y)*vec2(48.0,27.0)+vec2(-.5,.5);
	gl_FragColor=vec4(vec3(clamp(.5+.5*decodeSignal(p),0.0,1.0)),1.0);
}
)GLSL";
} // namespace video::luma
