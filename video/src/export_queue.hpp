#pragma once
#include <condition_variable>
#include <mutex>
#include <thread>

namespace video::performance {

// A slot stays paired with its audio through GPU submission, readback and encode.
// Only the UI touches GL. Only the worker touches the open encoder.
struct ExportQueue {
	struct Slot {
		PixelRead transfer;
		const void* view=nullptr;
		double copyMs=0;
		std::vector<uint16_t> pixels;
		std::vector<float> audio;
	};
	std::array<Slot,3> slots;
	VideoEncoder encoder;
	std::thread worker;
	std::mutex mutex;
	std::condition_variable changed;
	uint64_t submitted=0, ready=0, consumed=0, retired=0, mappedReads=0;
	bool stopping=false, final=false, finished=false, planar=false;
	std::exception_ptr failure;
	bool blocked=false;

	int depth(){
		std::lock_guard<std::mutex> lock(mutex);
		return int(submitted-consumed);
	}
	~ExportQueue(){
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping=true;
			encoder.cancel();
		}
		changed.notify_one();
		if(worker.joinable())worker.join();
	}
	void open(const std::string& path,RecordingFormat format,size_t words,bool planes){
		planar=planes;
		for(auto& slot:slots)slot.pixels.resize(words);
		std::string err;
		if(!encoder.open(path,format,err))throw std::runtime_error(err);
		worker=std::thread([this]{
			try{
				std::string error;
				for(;;){
					std::unique_lock<std::mutex> lock(mutex);
					changed.wait(lock,[&]{return stopping || ready>consumed || final;});
					if(stopping)return;
					if(consumed==ready)break;
					auto& slot=slots[consumed%slots.size()];
					lock.unlock();
					if(slot.view){
						auto start=PerfClock::now();
						std::memcpy(slot.pixels.data(),slot.view,slot.transfer.capacity);
						slot.copyMs=millisSince(start);
					}
					if(!(planar?encoder.writePlanes(slot.pixels,error):encoder.write(slot.pixels,error))
						|| !encoder.writeAudio(slot.audio.data(),slot.audio.size()/2,error))
						throw std::runtime_error(error);
					lock.lock();
					++consumed;
				}
				if(!encoder.finish(error))throw std::runtime_error(error);
				std::lock_guard<std::mutex> lock(mutex);
				finished=true;
			}catch(...){
				std::lock_guard<std::mutex> lock(mutex);
				failure=std::current_exception();
			}
		});
	}
	// Drain in issue order even when a later fence is already ready.
	bool poll(bool end){
		while(ready<submitted){
			auto& slot=slots[ready%slots.size()];
			if(slot.transfer.fence){
				auto result=slot.transfer.collect(slot.pixels.data(),slot.pixels.size()*2,&slot.view);
				if(result==PixelRead::Pending)break;
				check(result==PixelRead::Ready && glGetError()==GL_NO_ERROR,"Export readback failed");
			}
			std::lock_guard<std::mutex> lock(mutex);
			++ready;
			changed.notify_one();
		}
		std::lock_guard<std::mutex> lock(mutex);
		if(failure)std::rethrow_exception(failure);
		// The worker relinquishes the view at consumed. Validate it before
		// the next submission or before letting finish publish the file.
		while(retired<consumed){
			auto& slot=slots[retired++%slots.size()];
			if(slot.view){
				check(slot.transfer.unmap(),"Invalid export buffer");
				slot.view=nullptr;
				++mappedReads;
				stats.readMs+=slot.copyMs;
			}
		}
		if(end && retired==submitted && !final){final=true;changed.notify_one();}
		blocked=end || submitted-consumed==slots.size();
		return finished;
	}
	template<class Issue>
	void push(std::vector<float>& audio,Issue issue){
		TightPack pack;
		auto& slot=slots[submitted%slots.size()];
		slot.audio.swap(audio);
		if(!slot.transfer.submit(slot.pixels.size()*2,[&]{issue(nullptr);})){
			auto start=PerfClock::now();
			issue(slot.pixels.data());
			stats.readMs+=millisSince(start); ++stats.reads;
		}
		check(glGetError()==GL_NO_ERROR,"OpenGL export error");
		++submitted;
	}
};

// Match VideoEncoder::write exactly, including both integer roundings for
// black compositing. FFmpeg still receives GBR(A) at the requested precision.
inline GLuint linkPacker(){
	return VideoProgram::link("#version 130\nvoid main(){gl_Position=gl_Vertex;}",R"GLSL(
#version 130
uniform sampler2D image;
uniform int height, maximum, alpha;
float channel(int x,int y,int plane){
	uvec4 rgba=uvec4(floor(clamp(texelFetch(image,ivec2(x,y),0),0.,1.)*65535.+.5));
	uint value=plane==0?rgba.g:plane==1?rgba.b:plane==2?rgba.r:rgba.a;
	if(alpha==0)value=(value*rgba.a+32767u)/65535u;
	return float((value*uint(maximum)+32767u)/65535u)/65535.;
}
void main(){
	int x=int(gl_FragCoord.x)*4, row=int(gl_FragCoord.y);
	int plane=row/height, y=height-1-row%height;
	gl_FragColor=vec4(channel(x,y,plane),channel(x+1,y,plane),channel(x+2,y,plane),channel(x+3,y,plane));
}
)GLSL");
}
} // namespace video::performance
