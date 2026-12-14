#include "../src/shadow.hpp"
#include "../src/gallery.hpp"

#include <iostream>

int main() {
    using namespace lab;
    for (int a : {0,8,16,32}) {
        for (double p : {-1.0,-0.999,-0.5,0.0,0.4,0.999,1.0}) {
            if (std::abs(unwarp(warp(p,a),a)-p)>1e-12) {
                std::cerr << "Warp round-trip failed.\n";
                return 1;
            }
        }
    }
    for (int id : {1, 2}) {
        const auto triangles = gallery::build(id);
        if (triangles.empty()) return 1;
        for (const auto& t : triangles) {
            const double n2 = dot(t.normal, t.normal);
            if (!std::isfinite(n2) || std::abs(n2 - 1.) > 1e-8 ||
                t.object < gallery::Grass || t.object > gallery::Brass) {
                std::cerr << "Invalid gallery mesh " << gallery::names[id - 1] << '\n';
                return 1;
            }
        }
    }
    const Heightmap flat{2,2,{0.0,0.0,0.0,0.0}};
    const Bvh mesh = make_mesh(flat,false);
    const Light light(18,37);
    const Frame frame = make_frame(mesh,light,96,72,false,1);
    const ShadowMap shadow(mesh,light,128,8,1);
    std::size_t count=0;
    for (const auto& receiver : frame.pixels) {
        if (receiver.category<2) continue;
        ++count;
        if (receiver.category!=2 || shadow_count(sample_features(shadow,receiver,0),Method::full,2.0f)!=0 ||
            shadow_count(sample_features(shadow,receiver,0),Method::dynamic,2.0f)!=0 ||
            shadow_count(sample_features(shadow,receiver,1),Method::dynamic,2.0f)!=0 ||
            shadow_count(sample_features(shadow,receiver,0),Method::surface,1.0f)!=0 ||
            shadow_count(sample_features(shadow,receiver,1),Method::surface,1.0f)!=0) {
            std::cerr << "Dynamic failed the same-plane null test.\n";
            return 1;
        }
    }
    // Verify that the actual inverse-warped tap determines the margin.
    ShadowMap fixture(mesh,light,16,0,1);
    for (auto& t : fixture.texels) t={0.5f,{0.0f,0.0f},no_plane};
    Receiver probe;
    probe.z=0.5f;
    probe.g={0.25f,0.0f};
    for (int a : {0,8,16}) {
        fixture.alpha=a;
        const auto test=sample_features(fixture,probe,0);
        const float expected=0.25f*unwarp(1.0f/16.0f,a);
        if (std::abs(test.taps[0].endpoint-expected)>1e-7f ||
            shadow_count(test,Method::numeric,2.0f)!=1 ||
            shadow_count(test,Method::dynamic,2.0f)!=0) {
            std::cerr << "Inverse-warp endpoint comparison failed.\n";
            return 1;
        }
        probe.z=0.501f;
        if (shadow_count(sample_features(fixture,probe,0),Method::dynamic,2.0f)!=1) return 1;
        probe.z=0.5f;
    }
    fixture.alpha=0;
    fixture.texels[8*16+8].g=probe.g;
    if (sample_features(fixture,probe,0).taps[0].endpoint!=0.0f) return 1;
    // A coplanar caster must not self-shadow; a distinct nearer plane must remain occluding.
    // Test signed sub-texel transport on either side of the centre, with and without warp.
    for(int a:{0,8,16}) for(float sign:{-1.0f,1.0f}) {
        fixture.alpha=a;
        Receiver r; r.z=0.5f; r.g={0.25f*sign,-0.1f};
        r.p={unwarp(0.02f,a),unwarp(0.03f,a)};
        for(int y=0;y<fixture.size;++y) for(int x=0;x<fixture.size;++x) {
            XY t{unwarp((2.0f*x+1)/fixture.size-1,a),unwarp((2.0f*y+1)/fixture.size-1,a)};
            fixture.texels[y*fixture.size+x]={r.z+dot(r.g,t-r.p),r.g,no_plane};
        }
        for(int rad:{0,1}) if(shadow_count(sample_features(fixture,r,rad),Method::surface,1.0f)!=0 || shadow_count(sample_features(fixture,r,rad),Method::surface_curved,1.0f)!=0 || shadow_count(sample_features(fixture,r,rad),Method::surface_bounded,1.0f)!=0) return 1;
        for(auto& t:fixture.texels) t.depth-=0.00005f;
        for(int rad:{0,1}) {
            const auto f=sample_features(fixture,r,rad);
            if(shadow_count(f,Method::surface,1.0f)!=f.tap_count || shadow_count(f,Method::surface_curved,1.0f)!=f.tap_count || shadow_count(f,Method::surface_bounded,1.0f)!=f.tap_count) return 1;
        }
    }
    fixture.alpha=0;
    Receiver qr; qr.p={0.02f,0.0f}; qr.z=0.5f; qr.g={0.08f,0.0f};
    for(int y=0;y<fixture.size;++y) for(int x=0;x<fixture.size;++x) {
        const float u=(2.0f*x+1)/fixture.size-1;
        const float d=u-qr.p.x;
        fixture.texels[y*fixture.size+x]={qr.z+qr.g.x*d+2.0f*d*d,{qr.g.x+4.0f*d,0.0f},no_plane};
    }
    const auto quadratic=sample_features(fixture,qr,0);
    // Offset includes y; use a same-y receiver to make the quadratic test collinear.
    qr.p.y=1.0f/fixture.size;
    const auto collinear=sample_features(fixture,qr,0);
    if(std::abs(collinear.taps[0].curved_delta)>1e-6f || collinear.taps[0].surface_delta<1e-4f) return 1;
    (void)quadratic;
    std::cout << "Surface alignment: signed transport, same-plane and near-blocker tests passed.\n";
    return count==0 ? 1 : 0;
}
