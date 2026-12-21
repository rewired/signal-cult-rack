#pragma once
#include "vector.hpp"
#include "../../../vendor/libtess2/Include/tesselator.h"

namespace scv {
using Mesh = std::vector<Vec>;

inline Mesh triangulate(const Geometry& g, double tolerance) {
    std::unique_ptr<TESStesselator,decltype(&tessDeleteTess)> tess(tessNewTess(nullptr), tessDeleteTess);
    if (!tess) throw std::bad_alloc();
    size_t count = 0;
    for (const auto& path : g.paths) {
        if (!path.closed || path.segments.empty()) continue;
        std::vector<TESSreal> points;
        auto add = [&](Vec p) {
            if (++count > maxPoints) throw std::length_error("Flattening limit");
            points.push_back(p.x);
            points.push_back(p.y);
        };
        Vec start = path.start;
        add(start);
        for (const auto& s : path.segments) {
            // A Bezier curve stays inside its control polygon. Split until both
            // controls are within tolerance of the corresponding chord points.
            auto split = [&](auto& self, Vec a, Vec b, Vec c, Vec d, int depth) -> void {
                auto near = [&](Vec p, Vec q) { return std::hypot(p.x-q.x,p.y-q.y) <= tolerance; };
                if (depth == 12 || (near(b,(a*2+d)*(1./3)) && near(c,(a+d*2)*(1./3)))) {
                    add(d);
                    return;
                }
                Vec e=(a+b)*.5, f=(b+c)*.5, h=(c+d)*.5, i=(e+f)*.5, j=(f+h)*.5, k=(i+j)*.5;
                self(self,a,e,i,k,depth+1);
                self(self,k,j,h,d,depth+1);
            };
            if (s.type == Segment::Type::Line) add(s.end);
            else if (s.type == Segment::Type::Quadratic)
                split(split,start,(start+s.c1*2)*(1./3),(s.end+s.c1*2)*(1./3),s.end,0);
            else split(split,start,s.c1,s.c2,s.end,0);
            start = s.end;
        }
        if (points.size() >= 6)
            tessAddContour(tess.get(),2,points.data(),2*sizeof(TESSreal),int(points.size()/2));
    }
    Mesh result;
    if (!count) return result;
    const auto winding = g.fill == Geometry::Fill::NonZero ? TESS_WINDING_NONZERO : TESS_WINDING_ODD;
    if (!tessTesselate(tess.get(),winding,TESS_POLYGONS,3,2,nullptr))
        throw std::runtime_error("Invalid fill");
    auto vertices=tessGetVertices(tess.get());
    auto indices=tessGetElements(tess.get());
    for (int i=0;i<3*tessGetElementCount(tess.get());++i) {
        const int n=indices[i]*2;
        result.push_back({vertices[n],vertices[n+1]});
    }
    return result;
}
}
