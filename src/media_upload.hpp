#pragma once
namespace video {
// Persistent coherent storage permits ReadFile on the decoder thread.
// Keep a reference until the last GPU read finishes, independent of the
// references owned by interpolation, scrub history and recording.
struct MediaUpload {
	struct Flight {
		GLsync fence=nullptr;
		std::shared_ptr<MediaPixels> pin;
		void clear(){
			if(fence)glDeleteSync(fence);
			fence=nullptr;
			pin.reset();
		}
	};
	std::array<Flight,4> flights{};
	std::shared_ptr<DecoderUpload> owner;
	size_t requested=0;

	void poll(){
		for(auto& f:flights)if(f.fence){
			auto result=glClientWaitSync(f.fence,GL_SYNC_FLUSH_COMMANDS_BIT,0);
			if(result==GL_ALREADY_SIGNALED || result==GL_CONDITION_SATISFIED)f.clear();
		}
	}
	void submitted(const MediaPixels& pixels){
		if(!pixels.unpack)return;
		for(size_t i=0;i<flights.size();++i){
			auto& slot=owner->slots[i];
			if(slot.get()!=&pixels)continue;
			auto& f=flights[i];
			f.clear();
			f.pin=slot;
			f.fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
			// A failed fence leaves this slot pinned until teardown.
			break;
		}
	}
	void release(){
		requested=0;
		auto pool=std::move(owner);
		if(!pool)return;
		pool->closing=true;
		std::lock_guard<std::mutex> lock(pool->gate);
		GLint previous=0;
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&previous);
		for(auto& f:flights)f.clear();
		for(auto& slot:pool->slots)if(slot){
			// Frames can outlive a Rack window or GL context.
			if(slot.use_count()>1)slot->bytes.assign(slot->mapped,slot->mapped+pool->capacity);
			glBindBuffer(GL_PIXEL_UNPACK_BUFFER,slot->unpack);
			glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
			glDeleteBuffers(1,&slot->unpack);
			slot->unpack=0;
			slot->mapped=nullptr;
			slot.reset();
		}
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,previous);
		pool->capacity=0;
		pool->closing=false;
	}
	void prepare(const std::shared_ptr<DecoderUpload>& pool,size_t bytes){
		poll();
		if(bytes==requested && pool==owner)return;
		release();
		if(!bytes || bytes>64u*1024*1024 || !(GLEW_VERSION_4_4 || GLEW_ARB_buffer_storage) || !PixelRead::supported())return;
		owner=pool;
		requested=bytes;
		GLint previous=0;
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&previous);
		const GLbitfield flags=GL_MAP_READ_BIT|GL_MAP_WRITE_BIT|GL_MAP_PERSISTENT_BIT|GL_MAP_COHERENT_BIT;
		std::lock_guard<std::mutex> lock(pool->gate);
		for(auto& slot:pool->slots){
			auto frame=std::make_shared<MediaPixels>();
			glGenBuffers(1,&frame->unpack);
			glBindBuffer(GL_PIXEL_UNPACK_BUFFER,frame->unpack);
			glBufferStorage(GL_PIXEL_UNPACK_BUFFER,bytes,nullptr,flags);
			frame->mapped=static_cast<unsigned char*>(glMapBufferRange(GL_PIXEL_UNPACK_BUFFER,0,bytes,flags));
			if(!frame->mapped){
				glDeleteBuffers(1,&frame->unpack);
				break;
			}
			slot=std::move(frame);
		}
		pool->capacity=bytes;
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,previous);
	}
	~MediaUpload(){release();}
};
}
