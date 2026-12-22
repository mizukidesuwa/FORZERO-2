#pragma once
#include "core/math.hpp"
#include <array>
#include <string>
#include <vector>

namespace forzero {
namespace skin {
using V = Vec3;
inline V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V operator*(V a,double b){return {a.x*b,a.y*b,a.z*b};}
inline V lerp(V a,V b,double t){return a+(b-a)*t;}
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double len(V a){return std::hypot(a.x,a.y,a.z);}
inline V unit(V a){return a*(1/std::max(len(a),1e-8));}
inline V rotate(V p,double roll,double yaw){
    double x=p.x*std::cos(roll)-p.y*std::sin(roll);
    return {x*std::cos(yaw)+p.z*std::sin(yaw),p.x*std::sin(roll)+p.y*std::cos(roll),p.z*std::cos(yaw)-x*std::sin(yaw)};
}
struct Motion { int axis; V pivot; double amount, phase; };
struct Triangle { int a,b,c; V color; };
struct Part {
    std::string id, primitive, anchor, bind;
    int role = -1; // Left hand, right hand, left foot, right foot
    V center, size, color, from, to;
    double radius=0, radius2=0, yaw=0, roll=0;
    int sides=10, finish=0;
    double intensity=.375;
    std::vector<Motion> chain;
    std::vector<V> points, tint;
    std::vector<Triangle> faces;
    int triangle_count() const {
        if(primitive=="ellipsoid")return 2*sides*(int(std::ceil(sides*.6))-1);
        if(primitive=="tube")return 4*sides;
        if(primitive=="box")return 12;
        if(primitive=="bevel-box")return 44;
        return int(faces.size());
    }
};
}
struct SkinGeometry { std::vector<skin::Part> parts; };
} // namespace forzero
