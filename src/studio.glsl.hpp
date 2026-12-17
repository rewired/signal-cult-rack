R"GLSL(
vec4 historySample(float age) {
	float index=mod(signalValues.x-age+signalValues.y,signalValues.y);
	vec2 grid=signalDetails.xy;
	vec2 tile=vec2(mod(index,grid.x),floor(index/grid.x));
	vec2 margin=.5/signalDetails.zw;
	return texture2D(secondary,(tile+clamp(uv,margin,1.-margin))/grid);
}
vec4 historyAt(float normalized,float span){
	float t=clamp(normalized,0.,1.)*span;
	if(knob(5)<.5)return historySample(floor(t+.5));
	return mixRgba(historySample(floor(t)),historySample(ceil(t)),fract(t));
}
vec4 timeFieldFrame(){
	float angle=radians(knob(3));
	vec2 v=vec2(cos(angle),sin(angle));
	float scan=.5+dot(uv-.5,v)/(abs(v.x)+abs(v.y));
	if(shape==1)scan=min(1.,length((uv-.5)*vec2(size.x/size.y,1.))*2.);
	if(shape==2)scan=length(uv-.5)<1.e-6?0.:.5+atan(uv.y-.5,uv.x-.5)/6.2831853;
	if(hasMask){
		vec4 map=texture2D(maskImage,uv);
		scan=luminance(map.rgb)*map.a;
	}
	float t=knob(1)+knob(2)*pow(clamp(scan,0.,1.),exp2(knob(4)));
	float span=min(signalValues.z,floor(knob(0)+.5))-1.;
	vec4 result=historyAt(t,span);
	if(knob(7)!=0.)result.r=historyAt(t+knob(7),span).r;
	if(knob(8)!=0.)result.g=historyAt(t+knob(8),span).g;
	if(knob(9)!=0.)result.b=historyAt(t+knob(9),span).b;
	return mixRgba(texture2D(image,uv),result,knob(10));
}

vec4 gaussianAxis(vec2 axis,float radius){
	vec4 accum=vec4(0.);
	float total=0.;
	int taps=int(min(12.,ceil(radius)));
	for(int i=-taps;i<=taps;i++){
		float u=float(i)/max(1.,float(taps));
		float w=exp(-4.*u*u);
		vec4 c=texture2D(image,uv+axis*(u*radius)/size);
		accum+=w*vec4(c.rgb*c.a,c.a);
		total+=w;
	}
	return vec4(accum.rgb/max(.000001,accum.a),accum.a/total);
}
vec4 filterFrame(){
	float radius=knob(0),angle=radians(knob(2));
	vec2 dir=vec2(cos(angle),sin(angle));
	if(controls.x==1.)return gaussianAxis(dir,radius);
	vec4 src=hasSecondary?texture2D(secondary,uv):texture2D(image,uv);
	vec4 result=src;
	float gain=knob(1);
	if(shape<3){
		vec4 blurred=gaussianAxis(vec2(-dir.y,dir.x),radius*knob(3));
		if(shape==0)result=blurred;
		if(shape==1)result.rgb+=gain*(src.rgb-blurred.rgb);
		if(shape==2)result.rgb=.5+gain*(src.rgb-blurred.rgb);
	}
	if(shape==3){
		vec3 gx=vec3(0.),gy=vec3(0.);
		for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
			vec3 c=texture2D(image,uv+vec2(float(i),float(j))*radius/size).rgb;
			gx+=c*float(i)*(j==0?2.:1.);
			gy+=c*float(j)*(i==0?2.:1.);
		}
		result.rgb=max(vec3(0.),sqrt(gx*gx+gy*gy)*.25-knob(4))*gain;
	}
	if(shape==4){
		vec2 h=dir*radius/size;
		result.rgb=.5+gain*(texture2D(image,uv+h).rgb-texture2D(image,uv-h).rgb);
	}
	if(shape==5){
		vec3 sorted[9];
		for(int k=0;k<9;k++){
			vec2 off=vec2(mod(float(k),3.),floor(float(k)/3.))-1.;
			vec3 cur=texture2D(image,uv+off*radius/size).rgb;
			for(int j=0;j<k;j++){
				vec3 prev=sorted[j];sorted[j]=min(prev,cur);cur=max(prev,cur);
			}
			sorted[k]=cur;
		}
		result.rgb=sorted[4];
	}
	if(shape==6)result=gaussianAxis(dir,radius);
	if(shape==0||shape==5||shape==6)result=mixRgba(src,result,min(1.,gain));
	result.rgb=clamp(result.rgb,0.,1.);
	return mixRgba(src,result,knob(5));
}

float lineRandom(vec2 p){return fract(sin(dot(mod(p,4096.),vec2(12.9898,78.233)))*4375.5453);}
vec3 videoYuv(vec3 c){
	float y=dot(c,vec3(.299,.587,.114));
	return vec3(y,.492*(c.b-y),.877*(c.r-y));
}
// Spatial carrier in output pixels. PAL alternates the V phase on adjacent lines.
vec4 compositeFrame(){
	float row=floor(uv.y*size.y);
	float parity=mod(row,2.)*2.-1.;
	float flip=shape==0?parity:1.;
	float tick=controls.x;
	float carrier=shape==0?1.57079633:1.3962634;
	float phase=uv.x*size.x*carrier+row*3.14159265+mod(tick,4.)*1.57079633*knob(5);
	float drift=sin(uv.y*8.+tick*.027)*knob(8);
	float jitter=(lineRandom(vec2(row,tick))-.5)*knob(9);
	vec2 p=uv+vec2((drift+jitter)/size.x,0.);
	vec4 source=texture2D(image,uv);
	float y=0.,ys=0.,cs=0.;
	vec2 chroma=vec2(0.);
	vec2 previous=vec2(0.);
	float lb=knob(0),cb=knob(1),err=radians(knob(3));
	for(int i=-8;i<=8;i++){
		float f=float(i);
		vec2 q=p+vec2(f/size.x,0.);
		vec3 c=videoYuv(texture2D(image,q).rgb);
		vec2 uvColor=videoYuv(texture2D(image,q-vec2(knob(2)/size.x,0.)).rgb).yz;
		float phi=phase+carrier*f;
		vec2 wave=vec2(cos(phi),flip*sin(phi));
		float modulated=dot(uvColor,wave);
		float wy=exp(-f*f*lb*lb*2.);
		float wc=exp(-f*f*cb*cb*.6);
		y+=wy*(c.x+knob(7)*modulated);
		vec2 demod=vec2(cos(phi+err),flip*sin(phi+err));
		chroma+=2.*wc*(modulated+knob(6)*(c.x-.5))*demod;
		if(shape==0)previous+=wc*videoYuv(texture2D(image,q-vec2(knob(2),1.)/size).rgb).yz;
		ys+=wy;cs+=wc;
	}
	y=y/ys+(lineRandom(vec2(floor(p.x*size.x),row+tick*13.))-.5)*knob(10);
	chroma/=cs;
	if(shape==0)chroma=mix(chroma,previous/cs,.35);
	chroma*=knob(4);
	vec3 decoded=vec3(y+1.14025*chroma.y,y-.39473*chroma.x-.58081*chroma.y,y+2.03252*chroma.x);
	return mix(source,vec4(clamp(decoded,0.,1.),texture2D(image,p).a),knob(11));
}
)GLSL"