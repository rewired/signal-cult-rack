#pragma once
namespace video {
namespace gallery {
struct V {
 double x,y,z;
 V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
 V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
 V operator*(double s)const{return {x*s,y*s,z*s};}
 double dot(V b)const{return x*b.x+y*b.y+z*b.z;}
 V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
 V unit()const{return *this*(1./std::sqrt(dot(*this)));}
};
struct Pose {V p,f,u;};
// Quadratic B-spline through the midpoints of adjacent passageways.
// Each turn has the same duration; its chord shortens as the walls close in.
struct Route {
 static constexpr V nodes[]={
  {0,0,0},{0,0,-1},{0,0,-2},{1,0,-2},{1,1,-2},{1,1,-1},
  {2,1,-1},{3,1,-1},{3,0,-1},{3,0,0},{3,-1,0},{2,-1,0},
  {2,-1,1},{2,-1,2},{1,-1,2},{1,0,2},{1,1,2},{0,1,2},
  {-1,1,2},{-1,1,1},{-2,1,1},{-2,0,1},{-2,0,0},{-1,0,0}
 };
 static constexpr int count=sizeof(nodes)/sizeof(V), n=count*64;
 std::array<V,n+1> up{};
 double seam=0;
 static V point(double phase){
  double a=(phase-std::floor(phase))*count;
  int i=int(a)%count;
  double u=a-std::floor(a);
  return nodes[(i+count-1)%count]*((1-u)*(1-u))+nodes[i]*(1+2*u*(1-u))+nodes[(i+1)%count]*(u*u);
 }
 static V forward(double phase){return (point(phase+.011)-point(phase-.004)).unit();}
 Route(){
  // Parallel transport survives vertical shafts. Spread the closing roll
  // over the whole cycle to make the frame periodic even after a reset.
  up[0]={0,1,0};
  for(int i=1;i<=n;i++){
   V f=forward(double(i)/n),p=up[i-1];
   up[i]=(p-f*p.dot(f)).unit();
  }
  seam=std::atan2(forward(0).dot(up[n].cross(up[0])),up[n].dot(up[0]));
 }
 Pose sample(double t)const{
  t-=std::floor(t);
  int i=int(t*n);
  V f=forward(t),p=up[i]+(up[i+1]-up[i])*(t*n-i);
  V u=(p-f*f.dot(p)).unit();
  return {point(t),f,u*std::cos(seam*t)+f.cross(u)*std::sin(seam*t)};
 }
};
inline void camera(SignalDraw& sig,float t){
 static const Route route;
 auto a=route.sample(t);
 V u=a.u*(1./(std::abs(a.u.x)+std::abs(a.u.y)+std::abs(a.u.z)));
 // Octahedral unit vector encoding in the two spare uniform components.
 double x=u.z<0?std::copysign(1-std::abs(u.y),u.x):u.x;
 double y=u.z<0?std::copysign(1-std::abs(u.x),u.y):u.y;
 sig.values={float(a.p.x),float(a.p.y),float(a.p.z),float(x)};
 sig.details={float(a.f.x),float(a.f.y),float(a.f.z),float(y)};
}
}
}

