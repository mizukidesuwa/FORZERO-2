#pragma once

#include "core/math.hpp"

namespace forzero::contact {

// World x,z in metres, positive angular speed turns +x towards +z.
struct Body {
    Vec2 center, velocity;
    double spin, mass, inertia;
    static double rectangle(double kg, double half_length, double half_width) {
        return kg * (half_length*half_length + half_width*half_width) / 3.;
    }
};

struct Impulse {
    double approach, normal, tangent; // m/s (positive closing), N s, N s
};

// Shared projected impulse sequence. Each adapter supplies the point
// velocity and inverse effective mass for its own degrees of freedom.
template<class Relative, class Apply>
inline Impulse solve_axes(Vec2 normal, double bounce, double friction, Relative relative, Apply apply) {
    const double closing=-relative(normal);
    if (closing<=0) return {closing,0,0};
    double j=apply(normal,(1+bounce)*closing,0,INFINITY);
    const Vec2 tangent{-normal.z,normal.x};
    const double jt=apply(tangent,-relative(tangent),-friction*j,friction*j);
    // Friction at an eccentric point can close the normal again.
    j+=apply(normal,-relative(normal),0,INFINITY);
    return {closing,j,jt};
}

// Unit normal points from b to a. All components act at the same contact
// point. Positional projection and tyre forces belong to the caller.
inline Impulse solve(Body& a, Body& b, Vec2 point, Vec2 normal, double bounce, double friction) {
    auto arm = [&](const Body& body, Vec2 axis) {
        return (point.x-body.center.x)*axis.z - (point.z-body.center.z)*axis.x;
    };
    auto relative = [&](Vec2 axis) {
        return (a.velocity.x-b.velocity.x)*axis.x + (a.velocity.z-b.velocity.z)*axis.z
             + a.spin*arm(a,axis) - b.spin*arm(b,axis);
    };
    auto apply = [&](Vec2 axis, double delta, double lo, double hi) {
        const double ra=arm(a,axis), rb=arm(b,axis);
        const double j=clamp(delta/(1/a.mass+1/b.mass+ra*ra/a.inertia+rb*rb/b.inertia),lo,hi);
        a.velocity.x+=axis.x*j/a.mass;
        a.velocity.z+=axis.z*j/a.mass;
        a.spin+=ra*j/a.inertia;
        b.velocity.x-=axis.x*j/b.mass;
        b.velocity.z-=axis.z*j/b.mass;
        b.spin-=rb*j/b.inertia;
        return j;
    };
    return solve_axes(normal,bounce,friction,relative,apply);
}

} // namespace forzero::contact
