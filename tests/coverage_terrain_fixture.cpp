// Export actual Ridge geometry, camera-ray G-buffer and ray-sampled shadow map.
// This is an offline software-GL regression fixture, not a native raster benchmark.
#include "../src/coverage_grid.hpp"
#include <iostream>
#include <fstream>

int main(int argc, char** argv) {
    using namespace lab;
    if(argc!=4 && argc!=5) return 2;
    const Bvh mesh=make_mesh(load_heightmap(argv[1]),true);
    const Light light(18,37);
    const CoverageGrid grid(mesh.triangles,light);
    const int alpha=std::stoi(argv[3]);
    constexpr int width=256,height=144;
    const int size=argc==5?std::stoi(argv[4]):256;
    if(size<16 || size>2048) return 2;
    std::vector<std::array<float,14>> pixels(width*height);
    const Vec forward=normalized(Vec{-0.48,-0.81,-0.33});
    const Vec camera=Vec{0,4,0}-forward*350.;
    const Vec horizontal=normalized(cross(forward,{0,1,0}));
    const Vec vertical=cross(horizontal,forward);
    parallel_rows(height,4,[&](int y){for(int x=0;x<width;++x){
        auto& dst=pixels[y*width+x];
        const Vec origin=camera+horizontal*((2.*x+1.-width)*132./height)+vertical*((2.*y+1.-height)*132./height);
        const auto hit=mesh.intersect(Ray(origin,forward),0.,1000.);
        if(hit.triangle<0) continue;
        const auto& tri=mesh.triangles[hit.triangle];
        const auto pos=origin+forward*hit.distance;
        const auto p=light.project(pos);
        if(dot(tri.normal,light.to_sun)<0.05 || std::max(std::abs(p.x),std::abs(p.y))>=0.995 || p.z<=0 || p.z>=1) continue;
        Receiver r; receiver_plane(r,light,tri.normal);
        const auto block=mesh.intersect(Ray(pos,light.to_sun),1e-6,depth_range,hit.triangle);
        const float input=lab::gamma(8.0f)*(0.5f+float(std::abs(dot(pos,light.to_sun))/depth_range))
            +lab::gamma(8.0f)*(1.f+float(std::abs(p.x)))*std::abs(r.g.x)+lab::gamma(8.0f)*(1.f+float(std::abs(p.y)))*std::abs(r.g.y);
        dst={float(p.x),float(p.y),float(p.z),2.f,r.g.x,r.g.y,r.error.x,r.error.y,input,float(hit.triangle+1),block.triangle>=0?1.f:0.f};
        // Independent physical rays from the actual receiver. Match only sample
        // directions, never the projected-triangle intersection implementation.
        const auto inv=[](float q,int a){return unwarp(std::clamp(q,-1.f,1.f),a);};
        const float u=warp(float(p.x),alpha),v=warp(float(p.y),alpha);
        const auto target=[&](int x,int y){return XY{inv(u+2.f*x/size,alpha),inv(v+2.f*y/size,alpha)};};
        const auto ray_blocked=[&](double sx,double sy){
            const Vec direction=normalized(light.to_sun+light.u*(sx*light_half/depth_range)+light.v*(sy*light_half/depth_range));
            const double max_distance=p.z*depth_range/dot(direction,light.to_sun);
            return mesh.intersect(Ray(pos,direction),1e-6,max_distance,hit.triangle).triangle>=0;
        };
        int count=0;
        for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x){
            const auto t=target(x,y);
            count+=x==0&&y==0 ? block.triangle>=0 : ray_blocked((t.x-p.x)/p.z,(t.y-p.y)/p.z);
        }
        dst[11]=float(count)/9.f;
        for(int mode=2;mode<=3;++mode){
            double ex=4.*.00464261,ey=ex;
            if(mode==3){
                const auto lo=target(-1,-1),hi=target(1,1);
                ex=std::max(ex,std::max(std::abs(lo.x-p.x),std::abs(hi.x-p.x))/p.z);
                ey=std::max(ey,std::max(std::abs(lo.y-p.y),std::abs(hi.y-p.y))/p.z);
            }
            count=0;
            for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) if(x*x+y*y<=4)
                count+=ray_blocked(x*.5*ex,y*.5*ey);
            dst[10+mode]=float(count)/13.f;
        }

    }});
    std::vector<std::array<float,4>> texels(size*size);
    parallel_rows(size,4,[&](int y){for(int x=0;x<size;++x){
        const auto p=light.near_point(unwarp((2.*x+1.)/size-1.,alpha),unwarp((2.*y+1.)/size-1.,alpha));
        const auto hit=mesh.intersect(Ray(p,light.to_sun*(-1.)),0.,depth_range);
        auto& dst=texels[y*size+x]; dst={1.f,0.f,0.f,0.f};
        if(hit.triangle>=0){const auto g=gradient(light.normal_in_light(mesh.triangles[hit.triangle].normal));dst={float(hit.distance/depth_range),g.x,g.y,float(hit.triangle+1)};}
    }});
    // Check that interior and edge points of every projected primitive are in its bin.
    std::size_t checks=0;
    for(std::uint32_t id=0;id<mesh.triangles.size();++id){
        const auto a=grid.vertices[id*3],b=grid.vertices[id*3+1],c=grid.vertices[id*3+2];
        for(int i=0;i<=4;++i) for(int j=0;j<=4-i;++j){
            const float x=float((a[0]*(4-i-j)+b[0]*i+c[0]*j)/4.0),y=float((a[1]*(4-i-j)+b[1]*i+c[1]*j)/4.0);
            if(std::max(std::abs(x),std::abs(y))>1) continue;
            const auto cell=[](float q){return std::clamp(int(std::floor((q*.5f+.5f)*CoverageGrid::side)),0,CoverageGrid::side-1);};
            const int bin=cell(y)*CoverageGrid::side+cell(x);
            if(std::find(grid.indices.begin()+grid.offsets[bin],grid.indices.begin()+grid.offsets[bin+1],id)==grid.indices.begin()+grid.offsets[bin+1]){
                std::cerr<<"Missing triangle in conservative bin: "<<id<<'\n';return 1;
            }
            const auto compact_base=2*CoverageGrid::side*CoverageGrid::side+1;
            const auto first=grid.indices.begin()+grid.offsets[compact_base+bin], last=grid.indices.begin()+grid.offsets[compact_base+bin+1];
            if(std::find(first,last,id)==last) {std::cerr<<"Missing triangle in compact bin: "<<id<<'\n';return 1;}
            ++checks;
        }
    }
    const std::uint32_t header[]={width,height,std::uint32_t(size),CoverageGrid::side,std::uint32_t(grid.vertices.size()),std::uint32_t(grid.offsets.size()),std::uint32_t(grid.indices.size())};
    std::ofstream out(argv[2],std::ios::binary);
    out.write(reinterpret_cast<const char*>(header),sizeof(header));
    auto write=[&](const auto& data){out.write(reinterpret_cast<const char*>(data.data()),data.size()*sizeof(data[0]));};
    write(grid.vertices);write(grid.offsets);write(grid.indices);write(pixels);write(texels);
    std::size_t occupied=0;unsigned largest=0;for(std::size_t i=1;i<=CoverageGrid::side*CoverageGrid::side;++i){auto n=grid.offsets[i]-grid.offsets[i-1];occupied+=n>0;largest=std::max(largest,n);}
    std::cout<<"Ridge: "<<mesh.triangles.size()<<" triangles, "<<checks<<" bin-membership checks, "<<grid.offsets[CoverageGrid::side*CoverageGrid::side]<<" original references, "<<(grid.indices.size()-grid.offsets[CoverageGrid::side*CoverageGrid::side])<<" compact references, "<<occupied<<" occupied bins, "<<double(grid.offsets[CoverageGrid::side*CoverageGrid::side])/occupied<<" mean candidates per occupied bin, max "<<largest<<'\n';
    std::cout<<"CPU grid build: original="<<grid.base_build_ms<<" ms, additional compact="<<grid.compact_build_ms<<" ms\n";
    return out?0:1;
}
