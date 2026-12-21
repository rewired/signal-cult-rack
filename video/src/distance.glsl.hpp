R"GLSL(
vec2 borderUV(vec2 p){
	if(signalOptions.x==1)return fract(p);
	if(signalOptions.x==2)return 1.-abs(2.*fract(.5*p)-1.);
	return clamp(p,0.,1.);
}
vec4 warpRead(vec2 p){
	if(signalOptions.x==3 && any(greaterThan(abs(p-.5),vec2(.5))))return vec4(0.);
	return texture2D(image,borderUV(p));
}
float signedMap(sampler2D tex,vec2 p){
	vec4 s=texture2D(tex,borderUV(p));
	return (luminance(s.rgb)-.5)*s.a;
}
vec2 warpVector(vec2 p){
	return vec2(hasSecondary?signedMap(secondary,p):0.,hasMask?signedMap(maskImage,p):0.);
}
vec4 warpFrame(){
	vec2 aspect=vec2(size.x/size.y,1.);
	vec2 p=(uv-vec2(knob(3),knob(4)))*aspect;
	float r=length(p),t=r/knob(5);
	float weight=knob(6)>0.?1.-smoothstep(1.-knob(6),1.,t):step(t,1.);
	vec2 amount=vec2(knob(0),knob(1));
	float angle=radians(knob(2));
	float m=hasSecondary?signedMap(secondary,uv):.5;
	vec2 delta=vec2(0);
	if(shape==0)delta=rotate(vec2(m*amount.x,0.),angle);
	else if(shape==1)delta=rotate(warpVector(uv)*amount,angle);
	else if(shape==2){
		vec4 v=texture2D(secondary,uv);
		delta=rotate((v.rg-.5)*v.a*amount,angle);
	}
	else if(shape<=6){
		vec2 dir=p/max(.000001,r);
		if(shape==3)delta=dir*m;
		if(shape==4)delta=rotate(p,6.2831853*m*(1.-min(t,1.)))-p;
		if(shape==5)delta=dir*m*.18*sin(6.2831853*(r*knob(7)+knob(8)));
		if(shape==6)delta=-p*m*2.*max(0.,1.-t*t);
		delta=rotate(delta*amount,angle)/aspect;
	}
	else if(shape<=8){
		vec2 h=1./size;
		vec2 g=vec2(signedMap(secondary,uv+vec2(h.x,0))-signedMap(secondary,uv-vec2(h.x,0)),
			signedMap(secondary,uv+vec2(0,h.y))-signedMap(secondary,uv-vec2(0,h.y)));
		if(shape==8)g=vec2(-g.y,g.x);
		delta=rotate(g/max(.02,length(g))*.28*amount,angle)/aspect;
	}
	else{
		int steps=int(floor(knob(9)+.5));
		for(int i=0;i<steps;i++)delta+=rotate(warpVector(uv+delta*weight)*amount,angle)/float(steps);
	}
	delta*=weight;
	vec4 source=texture2D(image,uv);
	if(knob(11)<=0.||dot(delta,delta)<1e-16)return source;
	vec4 warped=warpRead(uv+delta);
	float spread=knob(10);
	if(spread>0.){
		warped.r=warpRead(uv+delta*(1.+spread)).r;
		warped.b=warpRead(uv+delta*(1.-spread)).b;
	}
	return mixRgba(source,warped,knob(11));
}

float seedValue(vec2 p){
	vec4 px=texture2D(image,p);
	float v=luminance(px.rgb)*px.a;
	if(shape==1||shape==6)v=px.a;
	if(shape==2)v=px.r;
	if(shape==3)v=px.g;
	if(shape==4)v=px.b;
	if(shape>=5)v=1.-v;
	vec4 params=fieldParams[0];
	return v-clamp(params.x+params.y*dot(sampleField(fieldSource[0],p),fieldWeights[0]),params.z,params.w);
}
vec4 distancePass(){
	float stride=controls.x;
	vec4 center=texture2D(secondary,uv);
	if(stride<0.){
		vec2 v=(uv-center.xy)*size;
		float side=center.a>.5?-1.:1.;
		float dist=center.b>.5?length(v):8192.;
		float d=side*dist-knob(2);
		float value=.5+.5*d/knob(1);
		if(controls.y==1.)value=-d/knob(1);
		if(controls.y==2.)value=d/knob(1);
		if(controls.y==3.)value=1.-smoothstep(.5,.501+knob(3),abs(d));
		if(controls.y>=4.)value=.5+.5*side*(controls.y==4.?v.x:v.y)/max(dist,.00001)*center.b;
		return vec4(vec3(clamp(value,0.,1.)),1.);
	}
	vec4 best=vec4(0,0,0,center.a);
	float cost=1.e20;
	if(stride==0.){
		float a=seedValue(uv);
		best.a=step(0.,a);
		for(int i=0;i<4;i++){
			vec2 dir=i==0?vec2(1,0):i==1?vec2(-1,0):i==2?vec2(0,1):vec2(0,-1);
			float b=seedValue(uv+dir/size);
			if(step(0.,b)==best.a)continue;
			float k=a/(a-b);
			if(k<cost){best.xyz=vec3(uv+k*dir/size,1.);cost=k;}
		}
		return best;
	}
	for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
		vec2 q=uv+vec2(float(i),float(j))*stride/size;
		if(any(greaterThan(abs(q-.5),vec2(.5))))continue;
		vec3 seed=texture2D(secondary,q).xyz;
		vec2 dv=(seed.xy-uv)*size;
		float c=dot(dv,dv);
		if(seed.z>.5&&c<cost){cost=c;best.xyz=seed;}
	}
	return best;
}
float segmentDistance(vec2 p,vec2 a,vec2 b){
	vec2 ab=b-a;
	return length(p-a-ab*clamp(dot(p-a,ab)/max(dot(ab,ab),1.e-9),0.,1.));
}
float wedge(vec2 a,vec2 b){return a.x*b.y-a.y*b.x;}
float triangleDistance(vec2 p,vec2 a,vec2 b,vec2 c){
	float d=min(segmentDistance(p,a,b),min(segmentDistance(p,b,c),segmentDistance(p,c,a)));
	vec3 e=vec3(wedge(b-a,p-a),wedge(c-b,p-b),wedge(a-c,p-c));
	return (abs(wedge(b-a,c-a))>1.e-7&&(all(greaterThanEqual(e,vec3(0)))||all(lessThanEqual(e,vec3(0)))))?-d:d;
}
float softMin(float a,float b,float k){
	float h=max(k-abs(a-b),0.);
	return min(a,b)-.25*h*h/max(.000001,k);
}
float signedShape(vec2 p,int kind,float n,int base){
	float r=length(p);
	float a=r<.000001?0.:atan(p.y,p.x);
	float sector=6.2831853/n;
	float u=mod(a+.5*sector,sector)-.5*sector;
	vec2 q=abs(p);
	vec2 start=vec2(knob(base),-knob(base+1));
	vec2 endPt=vec2(knob(base+2),-knob(base+3));
	vec2 apex=vec2(knob(base+4),-knob(base+5));
	float w=knob(base+6),b=knob(base+7);
	float thick=.025+.42*w;
	float d=r-1.;
	if(kind==1)d=signedBox(rotate(p,.78539816),vec2(.70710678));
	if(kind==2)d=signedBox(p,vec2(1.));
	if(kind==3){
		vec2 f=r*vec2(cos(u),sin(u));
		float edge=cos(.5*sector);
		d=length(vec2(f.x-edge,max(abs(f.y)-sin(.5*sector),0.)))*sign(f.x-edge);
	}
	if(kind==4||kind==36){
		vec2 f=r*vec2(cos(u),abs(sin(u)))-vec2(1,0);
		vec2 edge=(kind==4?.45:.2+.65*b)*vec2(cos(.5*sector),sin(.5*sector))-vec2(1,0);
		d=length(f-edge*clamp(dot(f,edge)/dot(edge,edge),0.,1.))*-sign(wedge(edge,f));
		if(kind==36)d-=.2*w;
	}
	if(kind==5)d=r-.67-.33*cos(n*a);
	if(kind==6)d=min(signedBox(p,vec2(1,.33)),signedBox(p,vec2(.33,1)));
	if(kind==7)d=pow(dot(pow(min(q,vec2(100.)),vec2(n)),vec2(1)),1./n)-1.;
	if(kind==8)d=length(vec2(max(q.x-.55,0.),p.y))-.45;
	if(kind==9){
		// Fold about the vertical axis and rotate into the square's local frame.
		// The right lobe caps its far edge. The exposed side ends at the tip.
		const float diagonal=0.7071067811865476;
		const float halfSide=diagonal/1.1;
		vec2 local=vec2(q.x-p.y,q.x+p.y)*diagonal;
		vec2 cap=local-vec2(halfSide,0.);
		if(cap.x>=0.)d=length(cap)-halfSide;
		else {
			float side=segmentDistance(local,vec2(-halfSide,halfSide),vec2(halfSide));
			float notch=length(local-vec2(halfSide,-halfSide));
			d=min(side,notch)*(local.y>halfSide?1.:-1.);
		}
	}
	if(kind==10)d=max(r-1.,(abs(fract(r*n-a/6.2831853)-.5)-.16)/n);
	if(kind==11)d=max(.25-r,r-.8-.18*smoothstep(-.25,.25,cos(n*a)));
	if(kind==12||kind==13){
		float span=b*3.14159265;
		vec2 e=vec2(sin(span),cos(span));
		vec2 v=vec2(q.x,p.y);
		float theta=abs(mod(a-1.57079633+3.14159265,6.2831853)-3.14159265);
		if(kind==12)d=(theta<=span?abs(r-(1.-thick)):length(v-e*(1.-thick)))-thick;
		else d=max(r-1.,segmentDistance(v,vec2(0),e)*(theta<=span?-1.:1.));
	}
	if(kind==14)d=abs(r-(1.-thick))-thick;
	if(kind==15)d=signedBox(p,vec2(1.,.4+.6*b)-w*.4)-w*.4;
	if(kind==16)d=triangleDistance(p,start,endPt,apex);
	if(kind==17){
		vec2 bot=vec2(.25+.95*b,.75),top=vec2(.1+.9*w,-.75);
		vec2 v=vec2(q.x,p.y);
		d=min(segmentDistance(v,top,bot),min(length(vec2(max(0.,q.x-top.x),p.y+.75)),length(vec2(max(0.,q.x-bot.x),p.y-.75))));
		if(q.y<.75&&q.x<mix(top.x,bot.x,(p.y+.75)/1.5))d=-d;
	}
	if(kind==18||kind==19||kind==26){
		vec2 axis=endPt-start;
		float len=max(length(axis),.00001);
		vec2 v=vec2(dot(p-start,axis),wedge(axis,p-start))/len;
		float t=clamp(v.x/len,0.,1.);
		d=segmentDistance(p,start,endPt)-thick;
		if(kind==19)d=segmentDistance(p,start,endPt)-mix(thick,.01+.45*b,t);
		if(kind==26){
			float h=len*(1.-.7*b);
			d=min(signedBox(v-vec2(.5*h,0),vec2(.5*h,thick)),triangleDistance(v,vec2(h,-2.5*thick),vec2(h,2.5*thick),vec2(len,0)));
		}
	}
	if(kind==20)d=abs(p.y-b*sin(n*p.x))*.65-thick*.55;
	if(kind==21)d=length(vec2(q.x+1.-b,p.y))-1.;
	if(kind==22)d=max(r-1.,(.5+b*.6)-length(p-vec2(.12+w,0)));
	if(kind==23)d=length(vec2(p.x*(1.1-.6*(1.-b)*clamp(p.y,-1.,1.)),p.y))-.93;
	if(kind==24||kind==25){
		vec2 v=vec2(q.x,min(p.y,0.));
		float radius=.3+.65*b;
		d=length(vec2(length(v)-radius,max(0.,p.y-.82)))-thick;
		if(kind==25)d=max(length(v)-radius,p.y-.8);
	}
	if(kind==27){
		vec2 v=vec2(mod(p.x+floor(p.y+.5)+1.,2.)-1.,mod(p.y+.5,1.)-.5);
		d=abs(length(v+vec2(0,.5))-1.)-thick*.6;
	}
	if(kind==28){
		vec2 v=abs(mod(p+1.,2.)-1.);
		d=min(max(max(v.x,v.y)-.88,(v.x+v.y-1.24)*.7071),length(1.-v)-.6*w);
	}
	if(kind==29||kind==33){
		vec2 prev=kind==29?start:vec2(.6+.58*b,0.);
		d=100.;
		int samples=kind==29?24:int(n)*14;
		for(int i=1;i<=samples;i++){
			float t=float(i)/float(samples);
			vec2 next=mix(mix(start,apex,t),mix(apex,endPt,t),t);
			if(kind==33){
				float phi=t*6.2831853;
				next=.6*vec2(cos(phi),sin(phi))+.58*b*vec2(cos((n-1.)*phi),-sin((n-1.)*phi));
			}
			d=min(d,segmentDistance(p,prev,next));prev=next;
		}
		d-=kind==29?thick:thick*.4;
	}
	if(kind==30){
		d=softMin(softMin(length(p-.63*start),length(p-.63*endPt),b),length(p-.63*apex),b)-.23-.5*w;
	}
	if(kind==31){
		float m=1.+7.*w;
		vec2 v=abs(vec2(cos(n*a*.25),sin(n*a*.25)));
		d=r-.66*pow(max(dot(pow(v,vec2(m)),vec2(1)),.0001),-1./(.7+4.*b));
	}
	if(kind==32)d=r-.15*w-(.45+.45*b)*abs(cos(.5*n*a));
	if(kind==34)d=min(length(p-vec2(0,.32))-.62,triangleDistance(p,vec2(-.56,.07),vec2(.56,.07),vec2(w-.36,-.55-.68*b)));
	if(kind==35)d=r-.69-w*(.34*sin(n*a)+.28*sin(3.*a+6.*b)+.16*cos(7.*a-3.*b)+.09*sin(11.*a));
	return d;
}
float roundedField(vec2 p,int kind,float n,int base){
	float k=knob(9)*.95;
	return signedShape(p/(1.-k),kind,n,base)*(1.-k)-k;
}
// Both shapes start from the same canvas and return distances in half-height units.
float canvasField(vec2 canvas, int kind, int base, vec2 position, vec2 axes, float angle, float count){
	float scale=min(axes.x,axes.y);
	if(scale<=0.)return 4.;
	vec2 p=canvas-vec2(position.x,-position.y);
	vec2 repeatCount=floor(vec2(knob(20),knob(21))+.5);
	if(repeatCount.x>1.)p.x=fract((p.x+.5)*repeatCount.x)-.5;
	if(repeatCount.y>1.)p.y=fract((p.y+.5)*repeatCount.y)-.5;
	p.x*=size.x/size.y;
	p=rotate(p,angle)*exp2(vec2(-knob(1),knob(1)))*2./axes;
	p.x+=knob(23)*p.y;
	p=rotate(p,knob(24)*6.2831853*length(p));
	float copies=floor(knob(22)+.5);
	if(copies>1.){
		float stepAngle=6.2831853/copies;
		float theta=length(p)>1.e-6?atan(p.y,p.x):0.;
		p=rotate(p,-stepAngle*floor(theta/stepAngle+.5));
		p=(p-vec2(.68,0.))*max(2.5,copies*.45);
	}
	return roundedField(p,kind,floor(count+.5),base)*scale;
}
float combineField(float a,float b,int op,float morph,float k){
	if(op==0)return mix(a,b,morph);
	if(op==1)return min(a,b);
	if(op==2)return max(a,b);
	if(op==3)return max(a,-b);
	if(op==4)return max(min(a,b),-max(a,b));
	if(op==5)return softMin(a,b,k);
	if(op==6)return -softMin(-a,b,k);
	return -softMin(-a,-b,k);
}

// Reduce 8x8 tiles to normalized lower/upper bounds, then repeat to 1x1.
vec4 sdfBounds(){
	vec2 src=controls.xy;
	vec2 origin=floor(gl_FragCoord.xy)*8.;
	vec4 box=vec4(1.,1.,0.,0.);
	for(int y=0;y<8;y++)for(int x=0;x<8;x++){
		vec2 p=origin+vec2(float(x),float(y));
		if(p.x>=src.x||p.y>=src.y)continue;
		vec4 v=texture2D(image,(p+.5)/src);
		if(shape==0){
			if(v.r>.5)continue;
			v=vec4(p/src,(p+1.)/src);
		}
		box.xy=min(box.xy,v.xy);
		box.zw=max(box.zw,v.zw);
	}
	return box;
}

// Inverse mapping: fit the contour first, then scale and rotate about the pivot.
vec2 outputPoint(vec2 p,int base,out float factor){
	factor=1.;
	if(signalOptions.x==4)return p;
	vec2 fit=vec2(1.),center=vec2(0.);
	if(signalHasAux.x!=0){
		vec4 bounds=texture2D(fifth,vec2(.5));
		vec2 extent=bounds.zw-bounds.xy;
		if(min(extent.x,extent.y)>0.){
			center=(bounds.xy+bounds.zw)*.5-.5;
			fit=1./extent;
			if(signalValues.w==1.)fit.y=fit.x;
			if(signalValues.w==2.)fit.x=fit.y;
		}
	}
	vec2 scale=vec2(knob(base),knob(base+1));
	vec2 offset=vec2(knob(base+2),-knob(base+3));
	vec2 pivot=vec2(knob(base+5),-knob(base+6));
	float a=radians(knob(base+4));
	factor=min(scale.x*fit.x,scale.y*fit.y);
	if(a==0. && all(equal(scale,vec2(1.))))return center+(p-offset)/fit;
	vec2 aspect=vec2(size.x/size.y,1.);
	vec2 local=rotate((p-offset-pivot)*aspect,a)/aspect;
	return center+(pivot+local/max(scale,vec2(.000001)))/fit;
}

float fieldOutput(float d,float factor,float expand,float shell,float feather,float inner,float outer,float bevel,float rings){
	d-=expand;
	if(shell>0.)d=abs(d)-shell*.5;
	d=factor>0.?d*factor:4.;
	if(signalOptions.x>=3)return clamp(.5+d*.5,0.,1.);
	if(signalOptions.x==1)return bevel>0.?smoothstep(0.,bevel,-d):clamp(-d,0.,1.);
	float soft=.4*feather+.00001;
	float key=1.-smoothstep(-soft-inner,soft+outer,d);
	if(bevel>0.)key*=smoothstep(0.,bevel,-d);
	if(signalOptions.x==0)return key;
	return key*(1.-smoothstep(.23-soft*.55,.23+soft*.55,abs(fract((d+1.)*floor(rings+.5)+.5)-.5)));
}

float booleanOutput(){
	float factor;
	vec2 st=outputPoint(uv-.5,13,factor)+.5;
	if(any(lessThan(st,vec2(0.)))||any(greaterThan(st,vec2(1.))))return signalOptions.x>=3?1.:0.;
	bool found=hasImage;
	float d=hasImage?texture2D(image,st).r*2.-1.:1.;
	if(hasSecondary){
		float b=texture2D(secondary,st).r*2.-1.;
		d=found?combineField(d,b,signalOptions.y,knob(1),knob(0)):b;
		found=true;
	}
	if(hasMask){
		float c=texture2D(maskImage,st).r*2.-1.;
		d=found?combineField(d,c,signalOptions.z,knob(3),knob(2)):c;
		found=true;
	}
	if(hasFourth){
		float e=texture2D(fourth,st).r*2.-1.;
		d=found?combineField(d,e,signalOptions.w,knob(5),knob(4)):e;
		found=true;
	}
	if(!found)return signalOptions.x>=3?1.:0.;
	return fieldOutput(d,factor,knob(6),knob(7),knob(8),knob(9),knob(10),knob(11),knob(12));
}
float shapeOutput(){
	vec2 canvas=vec2(hasImage?videoLevel(image,uv):uv.x,hasSecondary?1.-videoLevel(secondary,uv):uv.y)-.5;
	float factor;
	canvas=outputPoint(canvas,46,factor);
	int op=signalOptions.z;
	float morph=knob(13);
	float d=0.;
	if(op!=0||morph<1.)
		d=canvasField(canvas,shape,26,vec2(knob(6),knob(7)),vec2(knob(0),knob(42)),radians(knob(4))+signalDetails.y,knob(3));
	if(op!=0||morph>0.){
		float b=canvasField(canvas,signalOptions.y,34,vec2(knob(15),knob(16)),vec2(knob(14),knob(43)),radians(knob(25))+signalDetails.z,knob(44));
		d=combineField(d,b,op,morph,knob(17));
	}
	return fieldOutput(d,factor,knob(18),knob(10),knob(2),knob(11),knob(12),knob(19),knob(8));
}
)GLSL"