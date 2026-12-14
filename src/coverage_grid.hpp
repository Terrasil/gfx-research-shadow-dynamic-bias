#pragma once
#include "shadow.hpp"
#include <span>
#include <bit>
#include <chrono>
#include <stdexcept>

namespace lab {
// Conservative binning of projected triangle AABBs in unwarped light space.
// This is an analytical geometry control, not a depth-only bias correction.
struct CoverageGrid {
    static constexpr int side = 512;
    using Point = std::array<float,4>;
    std::vector<Point> vertices;
    std::vector<std::uint32_t> offsets, indices;
    double base_build_ms{}, compact_build_ms{};

    CoverageGrid(std::span<const Triangle> mesh, const Light& light) {
        using Clock=std::chrono::steady_clock;
        const auto start=Clock::now();
        if (mesh.size() >= 16777215u) throw std::runtime_error("Primitive IDs exceed exact float representation");
        vertices.reserve(mesh.size()*3);
        std::vector<std::array<int,4>> bounds;
        bounds.reserve(mesh.size());
        std::vector<std::uint32_t> counts(side*side);
        std::vector<float> min_depth(side*side, 2.0f);
        const auto cell = [](float x) { return std::clamp(int(std::floor((double(x)*.5+.5)*side)),0,side-1); };
        for (const auto& t: mesh) {
            float lx=1e30f,ly=1e30f,hx=-1e30f,hy=-1e30f,zmin=1e30f;
            for (const auto& p: {t.a,t.a+t.ab,t.a+t.ac}) {
                // The raster input positions are float32. Match that conversion.
                const auto q=light.project({float(p.x),float(p.y),float(p.z)});
                Point v{float(q.x),float(q.y),float(q.z),0};
                vertices.push_back(v);
                zmin=std::min(zmin,v[2]);
                lx=std::min(lx,v[0]); hx=std::max(hx,v[0]); ly=std::min(ly,v[1]); hy=std::max(hy,v[1]);
            }
            // Conservative per-primitive minimum for depth-ordered bins.
            vertices[vertices.size()-3][3]=zmin;
            // Include boundary cells despite float projection uncertainty.
            constexpr float pad=2e-6f;
            if(lx>1+pad||ly>1+pad||hx< -1-pad||hy< -1-pad) {bounds.push_back({0,0,-1,-1});continue;}
            const std::array b{cell(lx-pad),cell(ly-pad),cell(hx+pad),cell(hy+pad)};
            bounds.push_back(b);
            for(int y=b[1];y<=b[3];++y) for(int x=b[0];x<=b[2];++x) { const int bin=y*side+x; ++counts[bin]; min_depth[bin]=std::min(min_depth[bin],zmin); }
        }
        offsets.resize(counts.size()+1);
        for(std::size_t i=0;i<counts.size();++i) {
            if (std::uint64_t(offsets[i])+counts[i]>std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error("Coverage grid index overflow");
            offsets[i+1]=offsets[i]+counts[i];
        }
        indices.resize(offsets.back());
        std::fill(counts.begin(),counts.end(),0);
        for(std::uint32_t i=0;i<bounds.size();++i) {
            const auto& b=bounds[i];
            for(int y=b[1];y<=b[3];++y) for(int x=b[0];x<=b[2];++x) {
                const int cell_id=y*side+x;
                indices[offsets[cell_id]+counts[cell_id]++]=i;
            }
        }
        // Keep the original CSR unchanged for the quality control. The proposed
        // path gets a second, depth-ordered CSR with conservative triangle/box
        // overlap rejection. The extra memory/build cost must be measured.
        const auto base_end=Clock::now();
        base_build_ms=std::chrono::duration<double,std::milli>(base_end-start).count();
        constexpr std::size_t bins=side*side;
        for (float z : min_depth) offsets.push_back(std::bit_cast<std::uint32_t>(z));
        std::vector<std::uint32_t> compact;
        compact.reserve(indices.size());
        std::vector<std::uint32_t> compact_offsets(bins+1);
        const std::uint64_t base=indices.size();
        for(std::size_t bin=0;bin<bins;++bin) {
            const double x=(2.0*(double(bin%side)+0.5)/side)-1.0;
            const double y=(2.0*(double(bin/side)+0.5)/side)-1.0;
            constexpr double h=1.0/side+4e-6;
            const auto first=compact.size();
            for(std::uint32_t i=offsets[bin];i<offsets[bin+1];++i) {
                const auto id=indices[i];
                const auto& a=vertices[id*3]; const auto& b=vertices[id*3+1]; const auto& c=vertices[id*3+2];
                const double area=(double(b[0])-a[0])*(double(c[1])-a[1])-(double(b[1])-a[1])*(double(c[0])-a[0]);
                bool overlap=true;
                if(std::abs(area)>1e-20) {
                    const double sign=area>0?1.0:-1.0;
                    for(int e=0;e<3;++e) {
                        const auto& u=vertices[id*3+e]; const auto& v=vertices[id*3+(e+1)%3];
                        const double dx=double(v[0])-u[0], dy=double(v[1])-u[1];
                        const double center=sign*(dx*(y-u[1])-dy*(x-u[0]));
                        const double reach=h*(std::abs(dx)+std::abs(dy))+std::abs(area)*2e-12+1e-18;
                        if(center+reach<0) {overlap=false;break;}
                    }
                }
                if(overlap) compact.push_back(id);
            }
            std::sort(compact.begin()+first,compact.end(),[&](auto a,auto b){return vertices[a*3][3]<vertices[b*3][3];});
            if(base+compact.size()>std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error("Compact coverage grid index overflow");
            compact_offsets[bin]=static_cast<std::uint32_t>(base+first);
        }
        compact_offsets.back()=static_cast<std::uint32_t>(base+compact.size());
        offsets.insert(offsets.end(),compact_offsets.begin(),compact_offsets.end());
        indices.insert(indices.end(),compact.begin(),compact.end());
        compact_build_ms=std::chrono::duration<double,std::milli>(Clock::now()-base_end).count();
    }
};
} // namespace lab
