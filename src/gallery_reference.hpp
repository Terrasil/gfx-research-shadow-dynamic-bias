#pragma once
#include "shadow.hpp"
#include <glm/gtc/matrix_inverse.hpp>
#include <span>

namespace lab::gallery {
struct Reference {
    std::vector<std::uint8_t> shadow, valid, nearBlocker;
    std::size_t eligible{}, matched{};
};
// Same consistency test as the raster study. Never use a raster bias method
// to supply missing ray results. Save a separate support map for comparisons.
inline Reference trace(const Bvh& mesh, const Light& sun, const glm::mat4& vp,
                       const glm::vec3& eye, int w, int h, std::span<const glm::vec4> receivers, bool measureNear = false) {
    Reference ref;
    ref.shadow.resize(receivers.size());
    ref.valid.resize(receivers.size());
    if(measureNear) ref.nearBlocker.resize(receivers.size());
    const Vec origin{eye.x,eye.y,eye.z};
    const auto inverse=glm::inverse(glm::dmat4(vp));
    parallel_rows(h, std::clamp(int(std::thread::hardware_concurrency()),1,16), [&](int y){
        for(int x=0;x<w;++x){
            const auto idx=std::size_t(y)*w+x;
            const auto& p=receivers[idx];
            if(p.w<2.f)continue;
            const auto q=inverse*glm::dvec4((2.*x+1.)/w-1.,(2.*y+1.)/h-1.,0.,1.);
            const Vec target{q.x/q.w,q.y/q.w,q.z/q.w};
            const Ray ray(origin,normalized(target-origin));
            const Hit hit=mesh.intersect(ray,.25,1400.);
            if(hit.triangle<0)continue;
            const Vec point=origin+ray.direction*hit.distance, projected=sun.project(point);
            if(std::max({std::abs(projected.x-p.x),std::abs(projected.y-p.y),
                         std::abs(projected.z-p.z)})>5e-5)continue;
            ref.valid[idx]=255;
            const auto blocker=mesh.intersect(Ray(point,sun.to_sun),1e-6,depth_range,hit.triangle);
            if(blocker.triangle>=0) {
                ref.shadow[idx]=255;
                // Separate architectural diagnostic, not the heightfield box-footprint criterion.
                if(measureNear && blocker.distance<=0.25) ref.nearBlocker[idx]=255;
            }
        }
    });
    ref.matched=std::count(ref.valid.begin(),ref.valid.end(),255);
    ref.eligible=std::count_if(receivers.begin(),receivers.end(),[](auto p){return p.w>=2.f;});
    if(ref.eligible<100 || (ref.eligible-ref.matched)*100>ref.eligible)
        throw std::runtime_error("Gallery: too many mismatched camera receivers");
    return ref;
}
}
