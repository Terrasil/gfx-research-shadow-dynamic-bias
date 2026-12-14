#pragma once

#include "shadow_pass.hpp"

#include <gfx/research/framebuffer.hpp>
#include <cstddef>

namespace lab {

struct LightSettings {
    int elevation = 18;
    int azimuth = 37;
    int resolution = 512;
    int warp = 8;

    bool operator==(const LightSettings&) const = default;
};

struct CoverageStats { double base_build_ms{}, compact_build_ms{}, upload_ms{}; std::size_t original_bytes{}, added_bytes{}, original_references{}, compact_references{}; };

enum class LiveView { shaded, visibility, bias, light_depth, unshadowed, geometric_normal, excluded };
enum class MeshSlot { scene, study };

class LiveRenderer {
public:
    LiveRenderer() = default;
    LiveRenderer(const LiveRenderer&) = delete;
    LiveRenderer& operator=(const LiveRenderer&) = delete;
    ~LiveRenderer();

    void load_shaders(const std::filesystem::path& directory);
    void upload(std::span<const Triangle> triangles, MeshSlot slot = MeshSlot::scene);
    void use_mesh(MeshSlot slot);
    void prepare(int width, int height, const glm::mat4& view_projection, const LightSettings& settings);
    void bind_mask(const Arm& arm, int radius, bool bias_overlay) const;
    void draw() const { pass_.draw(); }
    void render_mask(const std::array<Arm, 2>& arms, int radius, LiveView view, int split_x) const;
    void display(const glm::mat4& view_projection, const glm::vec3& eye, LiveView view, int split_x,
                 const gfx::research::Framebuffer* photo=nullptr) const;
    void apply_contact_check(const glm::mat4& vp, int left_width = -1) const;
    void upload_figure_mask(std::span<const std::uint8_t> pixels);

    int triangle_count() const { return meshes_[static_cast<int>(active_mesh_)].vertices / 3; }
    unsigned map_revision() const { return map_revision_; }
    unsigned coverage_revision() const { return coverage_revision_; }
    const CoverageStats& coverage_stats() const { return coverage_stats_; }
    std::vector<std::uint8_t> read_mask() const;
    std::vector<float> read_depth() const;
    std::vector<glm::vec4> read_receivers() const;

private:
    void update_map();
    void resize(int width, int height);
    void draw_mesh() const;
    void bind_mesh();

    struct Mesh {
        unsigned buffer = 0;
        int vertices = 0;
        std::vector<Triangle> triangles;
    };

    gfx::research::Shader scene_shader_, light_shader_, display_shader_, contact_shader_;
    gfx::research::Framebuffer scene_, light_map_, mask_;
    ShadowPass pass_;
    LightSettings settings_;
    Light light_{settings_.elevation, settings_.azimuth};
    std::array<Mesh, 2> meshes_;
    bool figureMesh_=false;
    MeshSlot active_mesh_ = MeshSlot::scene;
    unsigned vao_ = 0, map_revision_ = 0, coverage_revision_ = 0;
    std::array<unsigned,3> coverage_buffers_{};
    CoverageStats coverage_stats_{};
    bool map_dirty_ = true, coverage_dirty_ = true;
};

}  // namespace lab
