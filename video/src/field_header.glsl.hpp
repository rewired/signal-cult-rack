R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D image;
uniform sampler2D secondary;
uniform sampler2D maskImage;
uniform sampler2D fourth;
uniform int mode;
uniform int shape;
uniform bool hasImage;
uniform bool hasSecondary;
uniform bool hasMask;
uniform bool hasFourth;
uniform vec2 size;
uniform vec3 controls;
uniform float extra;
uniform vec2 pmTexel;
uniform ivec4 pmModes;
uniform vec4 pmModulation;
uniform vec4 pmPhase;
uniform vec4 pmCarrier;
uniform vec4 pmGrade;
uniform vec3 pmWaveform;
uniform vec4 pmFm;
uniform vec3 pmAudio;
uniform sampler2D fifth;
uniform sampler2D sixth;
uniform sampler2D seventh;
uniform ivec3 signalHasAux;
uniform vec4 signalValues;
uniform vec4 signalDetails;
uniform ivec4 signalOptions;
uniform sampler2D fieldImage,fieldB,fieldC,fieldD, waveTable, audioTable;
uniform bool hasTable,hasAudioTable;
uniform ivec4 fieldActive;
uniform int fieldSource[53];
vec4 sampleField(int channel,vec2 coord){
	if(channel==1)return fieldActive.y!=0?texture2D(fieldB,coord):vec4(0.);
	if(channel==2)return fieldActive.z!=0?texture2D(fieldC,coord):vec4(0.);
	if(channel==3)return fieldActive.w!=0?texture2D(fieldD,coord):vec4(0.);
	return fieldActive.x!=0?texture2D(fieldImage,coord):vec4(0.);
}
uniform vec4 fieldParams[53], fieldWeights[53];
vec4 fieldSample[4];
float knob(int i) {
	vec4 p=fieldParams[i];
	return clamp(p.x+p.y*dot(fieldSample[fieldSource[i]],fieldWeights[i]),p.z,p.w);
}
)GLSL"
