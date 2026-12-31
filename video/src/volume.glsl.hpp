R"GLSL(
// Evaluate controls once per ray, including video-rate field modulation.
float k[48];
const float TAU3=6.28318530718;
mat2 turn(float a){float c=cos(a),s=sin(a);return mat2(c,s,-s,c);}
mat3 orientation(vec3 v){
	vec3 c=cos(v),s=sin(v);
	return mat3(c.y,0.,-s.y,0.,1.,0.,s.y,0.,c.y)*
		mat3(1.,0.,0.,0.,c.x,s.x,0.,-s.x,c.x)*mat3(c.z,s.z,0.,-s.z,c.z,0.,0.,0.,1.);
}
float box3(vec3 p,vec3 b){
	vec3 q=abs(p)-b;
	return length(max(q,0.))+min(0.,max(q.x,max(q.y,q.z)));
}
float intersect2(vec2 q){return length(max(q,0.))+min(0.,max(q.x,q.y));}
float solid(vec3 p,int kind,vec3 scale){
	p/=scale;
	vec3 q=abs(p);
	float d=length(p)-1.;
	if(kind==1)d=box3(p,vec3(.8));
	if(kind==2)d=length(vec2(length(p.xz)-.83,p.y))-.27;
	if(kind==3)d=intersect2(vec2(length(p.xz)-.75,q.y-1.));
	if(kind==4)d=length(vec3(p.x,max(q.y-.65,0.),p.z))-.5;
	if(kind==5)d=max((length(p.xz)+.45*p.y-.45)*.91,-p.y-1.);
	if(kind==6)d=(q.x+q.y+q.z-1.4)*.57735;
	if(kind==7)d=intersect2(vec2(max(q.z,dot(q.xz,vec2(.866025,.5)))-.8,q.y-.9));
	if(kind==8)d=max((max(q.x,q.z)+.48*p.y-.48)*.9,-p.y-1.);
	if(kind==9)d=length(vec2(length(vec2(p.x,max(q.y-.52,0.)))-.54,p.z))-.2;
	if(kind==10)d=min(box3(p,vec3(.94,.22,.22)),min(box3(p,vec3(.22,.94,.22)),box3(p,vec3(.22,.22,.94))))-.12;
	if(kind==11){
		float ang=dot(p.xy,p.xy)>1.e-12?atan(p.x,p.y):0.;
		float a=abs(mod(ang+TAU3*.1,TAU3*.2)-TAU3*.1);
		vec2 v=length(p.xy)*vec2(sin(a),cos(a));
		d=intersect2(vec2(dot(v-vec2(0.,1.16),vec2(.927,.375)),q.z-.32));
	}
	if(kind==12){
		vec2 h=vec2(q.x,p.y+.10);
		float face;
		if(h.x+h.y>.9)face=length(h-vec2(.45,.45))-.636396;
		else {
			vec2 edge=h-vec2(0.,-.9);
			face=min(length(h),length(edge-vec2(clamp(.5*(edge.x+edge.y),0.,.9))))*sign(h.x-h.y-.9);
		}
		d=intersect2(vec2(face,q.z-.32));
	}
	if(kind==13)d=intersect2(vec2(max(.866025*q.x+.5*p.y,-p.y)-.57,q.z-.45));
	if(kind==14)d=max(length(p)-1.2,(abs(dot(sin(p*5.),cos(p.yzx*5.)))-.22)*.095);
	return d*min(scale.x,min(scale.y,scale.z));
}
float smoothUnion(float a,float b,float w){
	float t=max(w-abs(a-b),0.)/max(w,.00001);
	return min(a,b)-.25*w*t*t;
}
mat3 rotA,rotB;
float disp,trap,iteration;
float sceneSolid(vec3 p){
	float a=solid(rotA*(p-vec3(k[3],k[4],k[5])),shape,vec3(k[0],k[1],k[2]));
	float d=a;
	int op=signalOptions.z;
	if(op!=0){
		float b=solid(rotB*(p-vec3(k[9],k[10],k[11])),signalOptions.y,vec3(k[6],k[7],k[8]));
		float w=k[46];
		if(op==1)d=smoothUnion(a,b,w);
		if(op==2)d=-smoothUnion(-a,-b,w);
		if(op==3)d=-smoothUnion(-a,b,w);
		if(op==4)d=-smoothUnion(a,-b,w);
		if(op==5)d=max(min(a,b),-max(a,b));
		if(op==6)d=mix(a,b,k[47]);
	}
	trap=length(p.xy)*.6+.25*p.z;
	return d;
}
// Escape-time estimates for power and quaternion maps. Folded systems
// track the accumulated local scale so steps remain in scene units.
float sceneFractal(vec3 p){
	vec3 stretch=vec3(k[15],k[16],k[17]);
	float unit=min(stretch.x,min(stretch.y,stretch.z));
	p=(rotA*p)/stretch;
	float limit=k[2], scale=k[3], rad=k[4], escape=k[5];
	vec3 julia=vec3(k[6],k[7],k[8]);
	vec3 offset=mix(p,julia,k[10]);
	vec3 z=p;
	float dr=1.,w=0.,r=length(p),d=0.;
	// Include the real component in the 3D slice. A purely imaginary
	// starting quaternion would lose its direction on the first square.
	if(shape==5){w=p.x;z=vec3(p.yz,0.);}
	trap=2.;iteration=0.;
	mat2 spin=turn(radians(k[11]));
	if(shape==1||shape==9){
		float foldSize=shape==1?3.65:2.4;
		z*=foldSize;offset*=foldSize;unit/=foldSize;
	}
	if(shape==2)d=box3(p,vec3(limit));
	for(int i=0;i<16;i++){
		if(float(i)>=floor(k[1]+.5))break;
		r=max(.000001,sqrt(dot(z,z)+w*w));
		trap=min(trap,length(z.xy)+.25*abs(z.z));
		iteration=float(i+1)/k[1];
		if(shape!=2 && r>escape*2.)break;
		z.xy=spin*z.xy;
		if(shape==0||shape==4){
			if(r>escape)break;
			float a=acos(clamp(z.z/r,-1.,1.))*k[0], b=(dot(z.xy,z.xy)>1.e-12?atan(z.y,z.x):0.)*k[0];
			float power=pow(r,k[0]-1.);
			dr=k[0]*power*dr+1.;
			z=r*power*vec3(sin(a)*cos(b),sin(a)*sin(b),cos(a))+(shape==4?mix(julia,p,k[10]):offset);
		}else if(shape==5){
			dr=2.*r*dr+1.;
			float nw=w*w-dot(z,z)+k[9];
			z=2.*w*z+mix(julia,p,k[10]);
			w=nw;
		}else if(shape==1||shape==9){
			z.xy=clamp(z.xy,-limit,limit)*2.-z.xy;
			if(shape==1)z.z=clamp(z.z,-limit,limit)*2.-z.z;
			float s=(shape==1?scale: -scale*.72)/clamp(dot(z,z),rad*rad,1.);
			z=z*s+offset;
			dr=dr*abs(s)+1.;
		}else if(shape==2){
			vec3 tile=abs(mod(z+limit,2.*limit)-limit);
			float hole=min(max(tile.x,tile.y),min(max(tile.y,tile.z),max(tile.z,tile.x)));
			d=max(d,(limit/scale-hole)/dr);
			dr*=scale;z=z*scale+julia*k[10];
			if(d>.01||dr>2.e4)break;
		}else if(shape==3||shape==8){
			if(shape==3){
				if(z.x+z.y<0.)z.xy=-z.yx;
				if(z.x+z.z<0.)z.xz=-z.zx;
				if(z.y+z.z<0.)z.yz=-z.zy;
			}else{
				z=abs(z);
				if(z.x<z.y)z.xy=z.yx;
				if(z.x<z.z)z.xz=z.zx;
				if(z.y<z.z)z.yz=z.zy;
				z.xz=turn(.46)*z.xz;
			}
			float s=max(1.05,shape==3?scale*2./3.:scale*.72);
			z=z*s-(s-1.)*limit*(shape==3?vec3(.8):vec3(1.,.34,.16))+julia*k[10];
			dr*=s;
		}else{
			z=mod(z+limit,2.*limit)-limit;
			float s=(shape==6?.93:1.55)*scale/3./max(dot(z,z),rad*rad*.02);
			z*=s;dr*=s;
			if(shape==6)z=vec3(-z.x,1.35-z.y,-z.z);
			z+=julia*k[10];
			if(dr>1.e6)break;
		}
	}
	float endR=max(.000001,length(vec4(z,w)*.01)*100.);
	if(shape==0||shape==4||shape==5)d=.5*max(0.,log(endR))*endR/max(dr,1.);
	else if(shape==1||shape==9)d=endR/dr-.0007;
	else if(shape==3||shape==8)d=(endR-1.)/dr;
	else if(shape==6||shape==7)d=max((length(z.xy)-.14)/max(dr,1.),length(p)-1.38);
	return d*unit;
}
vec3 cell(vec3 p){return mod(p+1.,2.)-1.;}
float geometry(vec3 p){
	bool maze=signalOptions.w==4;
	vec3 local=maze?cell(p):p;
	p=local;

	p.xz=turn(p.y*radians(k[27]))*p.xz;
	p.y-=k[28]*p.x*p.x;
	float d;
	if(signalOptions.x!=0)d=sceneFractal(p);
	else d=sceneSolid(p);
	if(maze){
		vec3 q=abs(local);
		float tunnel=min(max(q.x,q.y),min(max(q.x,q.z),max(q.y,q.z)));
		// Seal the exterior of each repeated object with a perforated frame.
		float radius=.31+.025*min(k[24],6.);
		float room=length(local)-.72;
		float passage=min(tunnel-radius,room);
		float cage=max(max(q.x,q.y),q.z)-.958;
		d=min(max(d,cage),abs(passage-.065)-.018);
		d=max(d,-passage);
	}
	d-=k[42]+disp;
	if(k[43]>0.)d=abs(d)-.5*k[43];
	return d;
}
vec3 paint(float t){
	float a=TAU3*(k[36]+controls.y);
	vec3 rgb=.54+.43*cos(a+t*5.+vec3(.3,1.8,3.8));
	if(controls.z<.5)rgb=.53+.42*cos(a+t*4.+vec3(.2,1.55,3.));
	else if(controls.z<1.5)rgb=.52+.48*cos(a+t*8.+vec3(3.2,1.,0.));
	else if(controls.z<2.5)rgb=vec3(1.,.32,.08)*(.65+.35*cos(a+t*5.));
	else if(controls.z<3.5)rgb=vec3(.86,.91,1.)*(.92+.08*cos(a+t*3.));
	else rgb*=.52+.48*smoothstep(-.28,.28,sin(t*17.+a));
	if(hasImage){vec4 c=texture2D(image,uv);rgb=mix(rgb,c.rgb,c.a);}
	return rgb;
}
void main(){
	for(int j=0;j<4;j++)fieldSample[j]=sampleField(j,uv);
	for(int i=0;i<48;i++)k[i]=knob(i);
	float phase=controls.x*TAU3;
	int path=signalOptions.w;
	float spin=path==3?phase:0.;
	rotA=orientation(-radians(vec3(k[12],k[13],k[14]))-vec3(0.,spin,0.));
	rotB=orientation(-radians(vec3(k[15],k[16],k[17]))-vec3(0.,spin,0.));
	disp=hasMask?k[29]*(dot(texture2D(maskImage,uv).rgb,vec3(.2126,.7152,.0722))-.5):0.;
	mat3 cam=orientation(radians(vec3(-k[22],k[21],k[23]))+vec3(0.,path==0?phase:0.,0.));
	// Linear in stops, with short quadratic ramps at both turnarounds.
	float leg=1.-abs(2.*fract(controls.x)-1.);
	const float ramp=.08;
	float progress=(leg<ramp?.5*leg*leg/ramp:leg>1.-ramp?1.-ramp-.5*(1.-leg)*(1.-leg)/ramp:leg-.5*ramp)/(1.-ramp);
	vec3 target=vec3(k[18],k[19],k[20]);
	vec3 offset=cam[2]*k[24];
	float advance=path==1&&hasFourth?texture2D(fourth,vec2(.5)).r:0.;
	vec3 origin=target+offset*(1.-advance);
	if(path==4){
		vec2 e=vec2(signalValues.w,signalDetails.w);
		vec3 up=vec3(e,1.-abs(e.x)-abs(e.y));
		up.xy-=clamp(-up.z,0.,1.)*(step(vec2(0.),e)*2.-1.);
		vec3 f=normalize(signalDetails.xyz),right=normalize(cross(f,up));
		mat3 frame=mat3(right,cross(right,f),-f);
		origin=signalValues.xyz+frame*target;
		cam=frame*cam;
	}
	float lens=tan(radians(k[25])*.5);
	if(path==2)lens*=exp2(-3.*progress);
	float total=0.,remaining=0.;
	vec3 ray=cam*normalize(vec3((2.*uv-1.)*size/size.y*lens,-1.));
	float travel=.005,eps=.001,ao=1.,orbit=0.,iters=0.;
	int budget=int(k[40]+.5);
	vec3 normal=vec3(0.),point=origin;
	float safety=.82/(1.+abs(k[27])*.012+abs(k[28])*1.5);
	int stage=0;
	vec3 delta=vec3(0.);
	// One distance evaluation site keeps shader compilation tractable on older drivers.
	for(int i=0;i<199;i++){
		if(extra>0.){
			// A single GPU pixel integrates travel time, then inverts it.
			// Re-sample to keep a large lookup array out of the main pixel shader.
			float u=(float(i<96?i:i-96)+.5)/96.;
			point=target+offset*(1.-u);
		}else if(stage==0){
			if(i>=budget||travel>24.)break;
			point=origin+ray*travel;
			eps=max(path==1||path==2?.00001:.00008,k[41]*travel*lens/size.y);
		}else if(stage<=4){
			delta=stage==1?vec3(1.,-1.,-1.):stage==2?vec3(-1.,-1.,1.):stage==3?vec3(-1.,1.,-1.):vec3(1.);
		}else delta=normal;
		float h=geometry(point+delta*(stage>4?.085:eps));
		if(extra>0.){
			float cost=1./(max(.025,.01*k[24])+min(2.,abs(h)));
			if(i<96){
				total+=cost;
				if(i==95)remaining=progress*total;
			}else if(remaining<=cost||i==191){
				gl_FragData[0]=vec4((float(i-96)+clamp(remaining/cost,0.,1.))/96.);
				return;
			}else remaining-=cost;
			continue;
		}
		if(stage==0){
			if(abs(h)<eps){
				orbit=trap;iters=signalOptions.x!=0?iteration:float(i+1)/float(budget);
				stage=1;
			}else travel+=max(abs(h)*safety,.35*eps);
		}else if(stage<=4){
			normal+=delta*h;
			if(stage==4){
				normal=dot(normal,normal)>1.e-16?normalize(normal):-ray;
				if(dot(normal,ray)>0.)normal=-normal;
				if(k[39]<=0.)break;
			}
			stage++;
		}else{
			ao=mix(1.,clamp(h/.085,.08,1.),k[39]);break;
		}
	}
	vec4 bg=hasSecondary?texture2D(secondary,uv):vec4(0.);
	if(stage==0){
		gl_FragData[0]=bg;
		gl_FragData[1]=vec4(0.);
		gl_FragData[2]=vec4(0.);
		return;
	}
	float az=radians(k[30]),el=radians(k[31]);
	vec3 light=vec3(sin(az)*cos(el),sin(el),cos(az)*cos(el));
	if(path==4){
		vec3 lv=origin-point+cam*light*.28;
		light=dot(lv,lv)>1.e-12?normalize(lv):light;
	}
	float diffuse=max(dot(light,normal),0.);
	float shine=pow(max(0.,dot(reflect(-light,normal),-ray)),mix(128.,3.,k[35]));
	float rim=pow(clamp(1.+dot(normal,ray),0.,1.),3.);
	float t=signalOptions.x!=0?orbit*k[46]+iters*.24:orbit;
	vec3 pigment=paint(signalOptions.x!=0?t*k[47]/3.:t);
	vec3 lit=pigment*(k[33]+diffuse*k[32])*ao+k[34]*shine*k[32]+rim*(pigment*k[37]+k[45]);
	if(path==4){
		vec3 q=abs(cell(point));
		float edge=max(q.x,max(q.y,q.z));
		float band=1.-smoothstep(.007,.017,abs(edge-.86));
		float nearLamp=1./(1.+.42*travel*travel);
		vec3 brass=vec3(1.,.51,.115);
		vec3 metal=mix(vec3(.03,.065,.12),pigment,.47);
		metal=mix(metal,brass,.55*smoothstep(.72,.93,edge));
		lit=metal*(k[33]+diffuse*k[32]*nearLamp)*ao+vec3(.9,.95,1.)*shine*k[34]*nearLamp
			+rim*(pigment*k[37]+k[45])*.55+band*brass*(.6+k[37]);
	}
	lit=mix(bg.rgb,lit,exp(-k[38]*travel));
	gl_FragData[0]=vec4(clamp(lit,0.,1.),1.);
	gl_FragData[1]=vec4(.5+.5*normal,ao);
	gl_FragData[2]=vec4(1./(1.+.25*travel),clamp(orbit,0.,1.),iters,1.);
}
)GLSL"
