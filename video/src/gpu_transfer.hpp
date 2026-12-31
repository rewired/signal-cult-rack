#pragma once
#include <chrono>
#include <map>
#include <memory>
#include <string>

namespace video {
using PerfClock = std::chrono::steady_clock;
inline double millisSince(PerfClock::time_point start) {
	return std::chrono::duration<double,std::milli>(PerfClock::now()-start).count();
}
struct RenderStats {
	uint64_t bytes=0, allocations=0, links=0, reads=0, passes=0, reused=0;
	double linkMs=0, readMs=0;
};
inline thread_local RenderStats stats;
inline thread_local bool profileGpu=false;
struct TargetAccounting {
	inline static thread_local uint64_t* current=nullptr;
	uint64_t* previous=current;
	explicit TargetAccounting(uint64_t& bytes){current=&bytes;}
	~TargetAccounting(){current=previous;}
};

struct PackBinding {
	GLint previous=0;
	explicit PackBinding(GLuint buffer) {
		glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&previous);
		glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
	}
	~PackBinding(){glBindBuffer(GL_PIXEL_PACK_BUFFER,previous);}
};

// Pixel storage belongs to the shared GL client state, outside glPushAttrib.
// CPU fallback needs buffer zero, while PixelRead temporarily binds its PBO.
struct TightPack {
	PackBinding binding{0};
	TightPack() {
		glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glPixelStorei(GL_PACK_SKIP_ROWS, 0);
		glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
		glPixelStorei(GL_PACK_SWAP_BYTES, GL_FALSE);
		glPixelStorei(GL_PACK_LSB_FIRST, GL_FALSE);
	}
	~TightPack() { glPopClientAttrib(); }
};

// The GL thread owns both ends. Never map a live buffer before its fence signals.
struct PixelRead {
	GLuint buffer=0;
	GLsync fence=nullptr;
	size_t capacity=0;
	bool mapped=false;
	bool unmap(){
		if(!mapped)return true;
		PackBinding bind(buffer);
		mapped=false;
		return glUnmapBuffer(GL_PIXEL_PACK_BUFFER)==GL_TRUE;
	}
	PixelRead()=default;
	PixelRead(const PixelRead&)=delete;
	~PixelRead(){release();}
	static bool supported(){return GLEW_VERSION_3_2 || (GLEW_ARB_sync && GLEW_ARB_pixel_buffer_object);}
	void release(){
		if(glfwGetCurrentContext()){
			unmap();
			if(fence) glDeleteSync(fence);
			if(buffer) glDeleteBuffers(1,&buffer);
		} else {
			mapped=false;
		}
		fence=nullptr; buffer=0; capacity=0;
	}
	template<class Issue>
	bool submit(size_t bytes,Issue issue){
		if(mapped || fence || !supported()) return false;
		if(!buffer) glGenBuffers(1,&buffer);
		if(!buffer) return false;
		PackBinding bind(buffer);
		if(capacity!=bytes){
			glBufferData(GL_PIXEL_PACK_BUFFER,bytes,nullptr,GL_STREAM_READ);
			GLint actual=0;
			glGetBufferParameteriv(GL_PIXEL_PACK_BUFFER,GL_BUFFER_SIZE,&actual);
			if(actual<=0 || size_t(actual)!=bytes) { capacity=0; return false; }
			capacity=bytes;
		}
		issue();
		fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
		return fence!=nullptr;
	}
	enum Result { Pending, Ready, Error };
	Result collect(void* dst,size_t bytes,const void** view=nullptr){
		if(!fence || bytes!=capacity) return Error;
		auto status=glClientWaitSync(fence,GL_SYNC_FLUSH_COMMANDS_BIT,0);
		if(status==GL_TIMEOUT_EXPIRED) return Pending;
		glDeleteSync(fence); fence=nullptr;
		if(status==GL_WAIT_FAILED) return Error;
		PackBinding bind(buffer);
		auto start=PerfClock::now();
		if(view && (GLEW_VERSION_3_0 || GLEW_ARB_map_buffer_range)){
			*view=glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,bytes,GL_MAP_READ_BIT);
			mapped=*view!=nullptr;
		}
		if(!mapped)glGetBufferSubData(GL_PIXEL_PACK_BUFFER,0,bytes,dst);
		stats.readMs+=millisSince(start); ++stats.reads;
		return Ready;
	}
};

struct LiveRead {
	PixelRead slots[2];
	int head=0, count=0;
	Size size{};
	void release(){for(auto& slot:slots)slot.release();head=count=0;size={};}
	bool read(Size dims,GLenum format,GLenum type,void* data,size_t bytes,bool async){
		if(size!=dims || (!async && count)) {release();size=dims;}
		TightPack pack;
		auto issue=[&](void* dst){glReadPixels(0,0,dims.width,dims.height,format,type,dst);};
		if(async && PixelRead::supported()){
			bool ready=false;
			if(count){
				auto result=slots[head].collect(data,bytes);
				if(result==PixelRead::Error){release();size=dims;}
				else if(result==PixelRead::Ready){head^=1;--count;ready=true;}
			}
			if(count==2) return ready;
			if(slots[(head+count)%2].submit(bytes,[&]{issue(nullptr);})){
				++count;
				return ready;
			}
			release();
		}
		auto start=PerfClock::now();
		issue(data);
		stats.readMs+=millisSince(start); ++stats.reads;
		return true;
	}
};

// Weak entries let the last widget release the program with its context current.
struct LinkedProgram {
	GLuint id=0;
	~LinkedProgram(){if(id && glfwGetCurrentContext()) glDeleteProgram(id);}
	using Key=std::pair<GLFWwindow*,std::string>;
	inline static thread_local std::map<Key,std::weak_ptr<LinkedProgram>> cache;
	template<class Build>
	static std::shared_ptr<LinkedProgram> acquire(const std::string& name,Build build){
		const Key key{glfwGetCurrentContext(),name};
		auto found=cache.find(key);
		if(found!=cache.end()){
			if(auto existing=found->second.lock())return existing;
		}
		for(auto it=cache.begin();it!=cache.end();){
			if(it->second.expired())it=cache.erase(it);
			else ++it;
		}
		auto owner=std::make_shared<LinkedProgram>();
		auto start=PerfClock::now();
		owner->id=build();
		stats.linkMs+=millisSince(start); ++stats.links;
		if(owner->id) cache.emplace(key,owner);
		return owner;
	}
};
} // namespace video
