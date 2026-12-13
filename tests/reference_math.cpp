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
            shadow_count(sample_features(shadow,receiver,1),Method::dynamic,2.0f)!=0) {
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
    return count==0 ? 1 : 0;
}
