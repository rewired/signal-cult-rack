#include "../src/typography.hpp"
#include "../vector/include/scv/mesh.hpp"
#include <cassert>
#include <iostream>

using namespace scv;
using namespace typography;

static double area(const Mesh& mesh) {
    double sum=0;
    for (size_t i=0;i<mesh.size();i+=3) {
        auto a=mesh[i],b=mesh[i+1],c=mesh[i+2];
        sum+=.5*std::abs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x));
    }
    return sum;
}

int main() {
    using T=Segment::Type;
    Path square{{0,0},{{T::Line,{4,0}},{T::Line,{4,4}},{T::Line,{0,4}}},true};
    Path inside{{1,1},{{T::Line,{3,1}},{T::Line,{3,3}},{T::Line,{1,3}}},true};
    Geometry g{{square,inside}};
    assert(area(triangulate(g,.01))==16);
    g.fill=Geometry::Fill::EvenOdd;
    assert(area(triangulate(g,.01))==12);
    Path elbow{{0,0},{{T::Line,{3,0}},{T::Line,{3,1}},{T::Line,{1,1}},
        {T::Line,{1,3}},{T::Line,{0,3}}},true};
    assert(area(triangulate({{elbow}},.01))==5);
    assert(std::abs(area(triangulate(circle(1),.001))-3.14159)<.01);
    auto face=inspect("res/brand/Oxanium-SemiBold.ttf","Bundled").at(0);
    Layout layout;
    Document d;
    Settings s;
    d.text="A\xcc\x81 A";
    assert(layout.make(face,d,s).size()==2);
    d.text="OBO AB\nCC";
    auto full=layout.make(face,d,s);
    assert(full.size()==7);
    assert(full.find("text.word")->at(0)==full.find("text.word")->at(2));
    assert(full.find("text.word")->at(0)!=full.find("text.word")->at(3));
    auto twice=full.replicate(2,42,[](size_t i){return Affine::translate({double(i),0});});
    assert(twice.topology().text->utf8==d.text && twice.topology().text->face==face.id);
    assert(twice.size()==14 && twice.topology().rows[7].parts==full.topology().rows[0].parts);
    assert(twice.find("text.line")->at(12)==1);
    s.reveal=1./7;
    s.offset=1./7;
    auto one=layout.make(face,d,s);
    assert(one.size()==1 && one.topology().rows[0].id==full.topology().rows[1].id);
    assert(one.world()[0].x==full.world()[1].x);
    d.reflow=true;
    assert(layout.make(face,d,s).world()[0].x!=one.world()[0].x);
    s.reveal=0;
    assert(!layout.make(face,d,s).size());
    s={};
    d.text="\xd7\x90\xd7\x91";
    auto rtl=layout.make(face,d,s);
    assert(rtl.size()==2 && rtl.world()[0].x>rtl.world()[1].x);
    d.text="";
    assert(!layout.make(face,d,s).size());
    std::cout<<"Fill, Unicode, RTL, instancing, grouping and reveal passed\n";
}
