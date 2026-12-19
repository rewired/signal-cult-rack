#pragma once
namespace video {
// The pipe carries three tightly packed top-down planes. Flip during
// conversion so downstream modules see the usual bottom-up RGB texture.
struct MediaPlanes {
	RenderTarget planes[3];
	std::shared_ptr<LinkedProgram> shader;
	void release(){
		for(auto& t:planes)t.release();
		shader.reset();
	}
	bool upload(RenderTarget& target,const MediaPixels& pixels){
		if(!shader)shader=LinkedProgram::acquire("limited709",[]{
			return VideoProgram::link(vertexSource,R"GLSL(
#version 120
uniform sampler2D luma,cb,cr;
uniform vec2 dimensions;
uniform float scale;
uniform bool interleaved;
varying vec2 uv;
void main(){
	vec2 p=vec2(uv.x,1.-uv.y);
	vec2 c=p+vec2(.5/dimensions.x,0.);
	float y=(texture2D(luma,p).r*scale-16.)/219.;
	vec2 channels=interleaved?texture2D(cb,c).rg:vec2(texture2D(cb,c).r,texture2D(cr,c).r);
	vec2 chroma=(channels*scale-128.)/224.;
	gl_FragColor=vec4(clamp(y+vec3(1.5748*chroma.y,-.187324*chroma.x-.468124*chroma.y,1.8556*chroma.x),0.,1.),1.);
}
)GLSL");
		});
		if(!shader->id || !target.resize(pixels.size,GL_RGBA16))return false;
		bool packed=pixels.format==MediaPixels::P010;
		bool ten=packed || pixels.format==MediaPixels::YUV420_10;
		int count=packed?2:3;
		if(packed)planes[2].release();
		Size full=pixels.size,half{full.width/2,full.height/2};
		for(int i=0;i<count;i++)if(!planes[i].resize(i?half:full,packed && i?GL_RG16:ten?GL_R16:GL_R8))return false;
		GLint alignment=0;
		glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
		glPixelStorei(GL_UNPACK_ALIGNMENT,1);
		auto* data=pixels.bytes.data();
		auto id=shader->id;
		glUseProgram(id);
		const char* names[]={"luma","cb","cr"};
		for(int i=0;i<count;i++){
			Size dims=planes[i].texture.size;
			glActiveTexture(GL_TEXTURE0+i);
			glBindTexture(GL_TEXTURE_2D,planes[i].texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,dims.width,dims.height,packed && i?GL_RG:GL_RED,ten?GL_UNSIGNED_SHORT:GL_UNSIGNED_BYTE,data);
			data+=size_t(dims.width)*dims.height*(ten?2:1);
			glUniform1i(glGetUniformLocation(id,names[i]),i);
		}
		glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
		glUniform2f(glGetUniformLocation(id,"dimensions"),full.width,full.height);
		glUniform1i(glGetUniformLocation(id,"interleaved"),packed);
		glUniform1f(glGetUniformLocation(id,"scale"),packed?65535.f/256:ten?65535.f/4:255.f);
		glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		glViewport(0,0,full.width,full.height);
		glRectf(-1,-1,1,1);
		++stats.passes;
		return true;
	}
};
} // namespace video
