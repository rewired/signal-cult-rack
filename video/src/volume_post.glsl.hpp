R"GLSL(
vec4 blurTap(vec2 delta){
	vec4 s=texture2D(image,uv+delta);
	if(shape==0)s.rgb*=s.a;
	return s;
}
void main(){
	// Resolve the requested volume attachment, or run a blur pass.
	if(extra>0.){
		vec4 d=texture2D(maskImage,uv),n=texture2D(secondary,uv);
		if(shape==0)gl_FragColor=texture2D(image,uv);
		else if(shape==2)gl_FragColor=vec4(n.rgb,1.);
		else gl_FragColor=vec4(vec3(shape==1?d.r:shape==3?d.a:shape==4?d.g:shape==5?d.b:n.a),1.);
		return;
	}
	for(int j=0;j<4;j++)fieldSample[j]=sampleField(j,uv);
	float r=knob(0);
	if(shape<0){
		vec4 dry=texture2D(secondary,uv), wet=texture2D(image,uv);
		if(wet.a>.00001)wet.rgb/=wet.a;
		float amount=knob(4)*min(1.,r);
		if(hasMask){
			vec4 m=texture2D(maskImage,uv);
			amount*=clamp(m.a*dot(m.rgb,vec3(.2126,.7152,.0722)),0.,1.);
		}
		gl_FragColor=mix(dry,wet,amount);
		return;
	}
	float a=radians(knob(2)), balance=knob(1);
	vec2 axis=vec2(cos(a),sin(a));
	vec2 x=axis*min(1.,1.+balance)*r*controls.x/size;
	vec2 y=vec2(-axis.y,axis.x)*min(1.,1.-balance)*r*controls.x/size;
	gl_FragColor=.2*(blurTap(x+y)+blurTap(x-y)+blurTap(y-x)+blurTap(-x-y)+blurTap(vec2(0.)));
}
)GLSL"
