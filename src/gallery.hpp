#pragma once
#include "geometry.hpp"
#include <numbers>
#include <stdexcept>

namespace lab::gallery {
inline constexpr std::array names{"arch-valley","temple-steps"};
// Material tags are used only when shading the new live meshes.
// Every triangle in this mesh goes through the normal raster shadow pass.
enum Material { Grass=100, Stone, Cap, Roof, Bark, Leaf, LightLeaf, Window, Path, Plaster, Brass };
struct Builder {
    std::vector<Triangle> triangles;
    void face(Vec a, Vec b, Vec c, int m) {triangles.emplace_back(a,b,c,m);}
    void quad(Vec a, Vec b, Vec c, Vec d, int m) {face(a,b,c,m);face(a,c,d,m);}
    void box(double x,double z,double w,double d,double bottom,double top,int m) {
        const double a=x-w*.5,b=x+w*.5,c=z-d*.5,e=z+d*.5;
        Vec A{a,bottom,c},B{b,bottom,c},C{b,bottom,e},D{a,bottom,e};
        Vec E{a,top,c},F{b,top,c},G{b,top,e},H{a,top,e};
        quad(A,B,C,D,m);quad(E,H,G,F,m);
        quad(A,E,F,B,m);quad(B,F,G,C,m);quad(C,G,H,D,m);quad(D,H,E,A,m);
    }
    void column(double x,double z,double r,double t,double y,double h,int n,int m) {
        auto edge=[&](int i,double radius,double height){
            double a=6.283185307179586*(i%n)/n;
            return Vec{x+radius*std::cos(a),height,z+radius*std::sin(a)};
        };
        for(int i=0;i<n;++i){
            auto a=edge(i,r,y),b=edge(i+1,r,y);
            auto c=edge(i,t,h),d=edge(i+1,t,h);
            quad(a,c,d,b,m);face({x,h,z},d,c,m);face({x,y,z},a,b,m);
        }
    }
    void arch(double x,double z,double span,double thickness,double spring,double top) {
        const double front=z+thickness*.5;
        const double r=span*.5;
        for(int i=0;i<24;i++){
            const double a=i*std::numbers::pi/24.,b=(i+1)*std::numbers::pi/24.;
            Vec u{x+r*std::cos(a),spring+r*std::sin(a),front};
            Vec v{x+r*std::cos(b),spring+r*std::sin(b),front};
            Vec p{u.x,top,front},q{v.x,top,front},s{0,0,-thickness};
            quad(u,p,q,v,Stone);quad(u+s,v+s,q+s,p+s,Stone);
            quad(u,v,v+s,u+s,Stone);
            // Radial voussoirs form raised shadow casters on the facing.
            Vec l{x+(r+.55)*std::cos(a),spring+(r+.55)*std::sin(a),front};
            Vec k{x+(r+.55)*std::cos(b),spring+(r+.55)*std::sin(b),front};
            Vec delta{0,0,.115+(i%2)*.034};
            quad(u+delta,l+delta,k+delta,v+delta,i%2?Cap:Plaster);
            quad(u,u+delta,v+delta,v,Cap);quad(l,k,k+delta,l+delta,Cap);
            quad(u,l,l+delta,u+delta,Cap);quad(v,v+delta,k+delta,k,Cap);
        }
        box(x,z,span,thickness,top,top+.06,Cap);
    }
    static double ground(double x,double z,int scene){
        double ridge=std::max(0.,-.196*z-1.);
        double h=.88*std::sin(x*.125+z*.06)+.73*std::cos(z*.22)+.39*std::sin(.46*x+.21*z);
        if(scene==1 && std::abs(x+.16*z)<3.8 && z>2)h*=.4;
        if(scene==2 && std::abs(x)<10 && z<14 && z>-11)h*=.12;
        return h+ridge*(1.00+.29*std::cos(.19*x)+.18*std::sin(.36*x+.25*z));
    }
    void tree(double x,double z,double scale,int scene) {
        const double y=ground(x,z,scene)-.5;
        column(x,z,.16*scale,.11*scale,y,y+2.6*scale,7,Bark);
        for(int k=0;k<4;k++){
            double base=y+(.99+k*.86)*scale;
            column(x,z,(1.39-.22*k)*scale,.012,base,base+(2.67-.19*k)*scale,10,
                   k>1?LightLeaf:Leaf);
        }
    }
    void tower(double x,double z,double base) {
        box(x,z,4.0,4.0,base,base+8.8,Plaster);
        for(double h : {base+5.9,base+8.8})box(x,z,4.36,4.36,h,h+.24,Cap);
        for(int k=-1;k<=1;++k){
            box(x+k*1.03,z+2,.49,.11,base+6.84,base+8.25,Window);
            box(x-2,z+k*1.03,.11,.49,base+6.84,base+8.25,Window);
        }
        column(x,z,3.55,.09,base+9.,base+13.6,4,Roof);
        column(x,z,.104,.045,base+13.57,base+14.52,8,Brass);
    }
    void viaduct(){
        for(int i=-2;i<=2;++i){
            double x=11.*i;
            arch(x,0,9.,4.,4.,9.54);
            for(double side:{-1.,1.})box(x,side*1.85,9.,.38,9.6,10.48,Stone);
        }
        for(int i=0;i<=5;++i){
            double x=11.*(i-2.5);
            box(x,0,2.,4.,-4.,9.62,Stone);
            box(x,0,2.38,4.32,-3.,2.22,Cap);
            box(x,0,2.25,4.37,3.69,4.02,Plaster);
            box(x,0,2.,4.,9.62,10.48,Stone);
            box(x,1.9,.87,.82,10.48,11.,Cap);
        }
        for(double z:{-1.85,1.85})box(0,z,57.,.52,10.48,10.72,Cap);
        tower(16.5,0,9.61);
        // Low masonry on the path into the first arch.
        for(int i=0;i<29;++i){
            const double z=-1.24+i*.92, x=-.15*z;
            box(x,z,4.6,.918,-1.9,ground(x,z,1)+.72,Path);
        }
    }
    void temple(){
        box(0,-2.,17.,11.,-2.,3.55,Stone);
        for(int j=0;j<12;++j){
            double z=10.4-j*.6;
            box(0,z,14.4-.18*j,.60,-.6,.30*(j+1),Path);
            for(int side:{-1,1})box(7.7*side,z,1.06,.6,-.6,1.04+.30*j,Cap);
        }
        box(0,-1.75,17.4,11.44,3.55,3.88,Cap);
        for(int j=0;j<6;++j)for(int k=0;k<4;++k){
            if(j>0&&j<5&&k>0&&k<3)continue;
            double x=(j-2.5)*2.93, z=2.61-k*2.85;
            box(x,z,1.63,1.63,3.88,4.18,Stone);
            column(x,z,.81,.81,4.18,4.52,16,Cap);
            column(x,z,.63,.49,4.52,10.68,16,Plaster);
            column(x,z,.56,.81,10.68,11.04,16,Cap);
            box(x,z,1.73,1.73,11.04,11.38,Stone);
        }
        box(0,-1.76,17.,10.93,11.38,12.25,Plaster);
        box(0,-1.76,17.55,11.47,12.25,12.63,Cap);
        for(int i=-11;i<=11;++i)box(.729*i,3.74,.34,.21,11.56,12.08,Stone);
        for(double z : {4.,-7.52}){
            Vec a{-8.78,12.63,z},b{8.78,12.63,z},c{0,15.92,z};
            if(z>0)face(a,b,c,Plaster);else face(b,a,c,Plaster);
        }
        for(double side : {-1.,1.}){
            Vec a{side*9.15,12.55,4.28},b{0,16.01,4.28},d{0,0,-12.1};
            if(side>0)quad(a+d,b+d,b,a,Roof);else quad(a,b,b+d,a+d,Roof);
        }
        for(double x:{-7.7,7.7}){
            box(x,10.5,1.72,1.72,-1.,2.03,Stone);
            box(x,10.5,1.95,1.95,2.03,2.36,Cap);
            column(x,10.5,.67,.91,2.36,3.24,14,Brass);
        }
    }
};
inline std::vector<Triangle> build(int id){
    if(id<1||id>2)throw std::invalid_argument("Invalid architectural scene");
    Builder mesh;
    mesh.triangles.reserve(75000);
    auto point=[&](double x,double z){return Vec{x,Builder::ground(x,z,id),z};};
    for(int z=-90;z<60;++z)for(int x=-80;x<80;++x)
        mesh.quad(point(x,z),point(x,z+1),point(x+1,z+1),point(x+1,z),Grass);
    for(int i=0;i<121;++i){
        double x=std::remainder(i*17.82,117.),z=-11.-std::abs(std::remainder(i*11.41,72.));
        mesh.tree(x,z,.70+.85*std::abs(std::sin(i*4.62)),id);
    }
    for(int i=0;i<18;++i){
        double x=(i%2?-1.:1.)*((id==1?20.:11.)+4.*std::abs(std::sin(i*9.2)));
        mesh.tree(x,4.+i*.78,1.1+.77*std::sin(i*4.03),id);
    }
    if(id==1)mesh.viaduct();else mesh.temple();
    return std::move(mesh.triangles);
}
}
