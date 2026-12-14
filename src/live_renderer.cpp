#include "live_renderer.hpp"
#include "coverage_grid.hpp"

#include <glad/gl.h>
#include <glm/gtc/matrix_inverse.hpp>

#include <cstddef>
#include <chrono>
#include <type_traits>

namespace lab {
namespace {
using gfx::research::ColorAttachmentDesc;
using gfx::research::Framebuffer;
using gfx::research::Shader;
using gfx::research::ShaderFile;
using gfx::research::ShaderStage;

constexpr ColorAttachmentDesc attachment(unsigned format) {
    return {format, GL_NEAREST, GL_NEAREST};
}

glm::vec3 to_glm(Vec v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

struct Vertex {
    float position[3];
    float normal[3];
    float terrain;
};

void set_light(const Shader& shader, const Light& light) {
    shader.set_vec3("lightU", to_glm(light.u));
    shader.set_vec3("lightV", to_glm(light.v));
    shader.set_vec3("sunDirection", to_glm(light.to_sun));
    shader.set_float("lightHalf", light_half);
    shader.set_float("depthRange", depth_range);
}

void set_texture(const Shader& shader, int unit, const char* name, unsigned texture) {
    glBindTextureUnit(unit, texture);
    shader.set_int(name, unit);
}

template<class Pixel>
std::vector<Pixel> read_texture(unsigned texture, int width, int height, GLenum format, GLenum type) {
    std::vector<Pixel> pixels(static_cast<std::size_t>(width) * height);
    GLint alignment = 0;
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTextureImage(texture, 0, format, type, static_cast<GLsizei>(pixels.size() * sizeof(Pixel)), pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    return pixels;
}

}  // namespace

LiveRenderer::~LiveRenderer() {
    if (coverage_buffers_[0]) glDeleteBuffers(3,coverage_buffers_.data());
    if (vao_) glDeleteVertexArrays(1, &vao_);
    for (auto& mesh : meshes_)
        if (mesh.buffer) glDeleteBuffers(1, &mesh.buffer);
}

void LiveRenderer::load_shaders(const std::filesystem::path& directory) {
    const ShaderFile scene_files[] = {
        {ShaderStage::Vertex, directory / "scene.vert"},
        {ShaderStage::Fragment, directory / "scene.frag"}};
    const ShaderFile light_files[] = {
        {ShaderStage::Vertex, directory / "light.vert"},
        {ShaderStage::Geometry, directory / "light.geom"},
        {ShaderStage::Fragment, directory / "light.frag"}};
    const ShaderFile display_files[] = {
        {ShaderStage::Vertex, directory / "fullscreen.vert"},
        {ShaderStage::Fragment, directory / "live_shade.frag"}};

    const ShaderFile contact_files[] = {
        {ShaderStage::Vertex, directory / "fullscreen.vert"},
        {ShaderStage::Fragment, directory / "contact_check.frag"}};
    Shader scene, light, display, contact;
    if (!contact.load(contact_files)) throw std::runtime_error("Contact shader: " + contact.last_error());
    if (!scene.load(scene_files)) throw std::runtime_error("Scene shader: " + scene.last_error());
    if (!light.load(light_files)) throw std::runtime_error("Light shader: " + light.last_error());
    if (!display.load(display_files)) throw std::runtime_error("Display shader: " + display.last_error());
    pass_.load(directory);
    contact_shader_ = std::move(contact);
    scene_shader_ = std::move(scene);
    light_shader_ = std::move(light);
    display_shader_ = std::move(display);
    map_dirty_ = true;
}

void LiveRenderer::upload(std::span<const Triangle> triangles, MeshSlot slot) {
    std::vector<Vertex> vertices;
    vertices.reserve(triangles.size() * 3);
    for (const auto& tri : triangles) {
        const auto normal = to_glm(tri.normal);
        for (const Vec point : {tri.a, tri.a + tri.ab, tri.a + tri.ac}) {
            const auto p = to_glm(point);
            vertices.push_back({{p.x, p.y, p.z}, {normal.x, normal.y, normal.z}, tri.object >= 100 ? float(tri.object) : (tri.object == 0 ? 1.0f : 0.0f)});
        }
    }
    unsigned next_buffer = 0;
    glCreateBuffers(1, &next_buffer);
    glNamedBufferStorage(next_buffer, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(), 0);
    if (const auto error = glGetError(); error != GL_NO_ERROR) {
        glDeleteBuffers(1, &next_buffer);
        throw std::runtime_error("OpenGL failed to upload the terrain mesh (" + std::to_string(error) + ").");
    }
    if (!vao_) {
        glCreateVertexArrays(1, &vao_);
        constexpr std::array offsets{offsetof(Vertex, position), offsetof(Vertex, normal), offsetof(Vertex, terrain)};
        for (unsigned i = 0; i < offsets.size(); ++i) {
            glEnableVertexArrayAttrib(vao_, i);
            glVertexArrayAttribFormat(vao_, i, i == 2 ? 1 : 3, GL_FLOAT, GL_FALSE, static_cast<unsigned>(offsets[i]));
            glVertexArrayAttribBinding(vao_, i, 0);
        }
    }
    auto& mesh = meshes_[static_cast<int>(slot)];
    if (mesh.buffer) glDeleteBuffers(1, &mesh.buffer);
    mesh = {next_buffer, static_cast<int>(vertices.size()), std::vector<Triangle>(triangles.begin(),triangles.end())};
    if(slot==MeshSlot::scene) figureMesh_=!triangles.empty() && triangles.front().object>=100;
    if (slot == active_mesh_) bind_mesh();
}

void LiveRenderer::use_mesh(MeshSlot slot) {
    if (slot == active_mesh_) return;
    active_mesh_ = slot;
    bind_mesh();
}

void LiveRenderer::bind_mesh() {
    const auto& mesh = meshes_[static_cast<int>(active_mesh_)];
    glVertexArrayVertexBuffer(vao_, 0, mesh.buffer, 0, sizeof(Vertex));
    map_dirty_ = true;
    coverage_dirty_ = true;
}

void LiveRenderer::draw_mesh() const {
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, meshes_[static_cast<int>(active_mesh_)].vertices);
}

void LiveRenderer::resize(int width, int height) {
    if (scene_.width() == width && scene_.height() == height) return;

    constexpr ColorAttachmentDesc surfaces[] = {
        attachment(GL_RGBA32F), attachment(GL_RGBA32F), attachment(GL_RG32F), attachment(GL_RGBA8)};
    constexpr ColorAttachmentDesc visibility[]{attachment(GL_RG8)};
    Framebuffer scene, mask;
    if (!scene.create(width, height, surfaces) || !mask.create(width, height, visibility, false))
        throw std::runtime_error("Cannot allocate the camera targets.");
    scene_ = std::move(scene);
    mask_ = std::move(mask);
}

void LiveRenderer::update_map() {
    const int size = settings_.resolution;
    if (light_map_.width() != size) {
        constexpr ColorAttachmentDesc texels[]{attachment(GL_RGBA32F), attachment(GL_R32UI)};
        Framebuffer map;
        if (!map.create(size, size, texels)) throw std::runtime_error("Cannot allocate the shadow map.");
        light_map_ = std::move(map);
    }

    light_map_.bind();
    glViewport(0, 0, size, size);
    const float empty[]{1.0f, 0.0f, 0.0f, 0.0f};
    const unsigned empty_plane[]{no_plane, 0, 0, 0};
    glClearBufferfv(GL_COLOR, 0, empty);
    glClearBufferuiv(GL_COLOR, 1, empty_plane);
    glClearBufferfv(GL_DEPTH, 0, empty);
    light_shader_.bind();
    set_light(light_shader_, light_);
    light_shader_.set_int("mapSize", size);
    light_shader_.set_float("alpha", static_cast<float>(settings_.warp));
    draw_mesh();
    // The projected grid is independent of map resolution and NDC warp.
    // Rebuild only when the mesh or actual light direction changes.
    if (coverage_dirty_) {
        // Build exact-candidate data only when light or scene changes, not per pixel.
        const CoverageGrid grid(meshes_[static_cast<int>(active_mesh_)].triangles,light_);
        const std::size_t original_refs=grid.offsets[CoverageGrid::side*CoverageGrid::side];
        const std::size_t original_bytes=grid.vertices.size()*sizeof(CoverageGrid::Point)+(CoverageGrid::side*CoverageGrid::side+1+original_refs)*sizeof(std::uint32_t);
        const std::size_t total_bytes=grid.vertices.size()*sizeof(CoverageGrid::Point)+(grid.offsets.size()+grid.indices.size())*sizeof(std::uint32_t);
        const auto upload_start=std::chrono::steady_clock::now();
        if(!coverage_buffers_[0]) glCreateBuffers(3,coverage_buffers_.data());
        GLint64 limit=0; glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&limit);
        const auto upload=[&](unsigned buffer,const auto& values){
            const auto bytes=values.size()*sizeof(typename std::decay_t<decltype(values)>::value_type);
            if(bytes>static_cast<std::uint64_t>(limit)) throw std::runtime_error("Coverage buffer exceeds GPU SSBO limit");
            const std::uint32_t zero=0;
            glNamedBufferData(buffer,static_cast<GLsizeiptr>(bytes?bytes:4),bytes?static_cast<const void*>(values.data()):static_cast<const void*>(&zero),GL_STATIC_DRAW);
        };
        upload(coverage_buffers_[0],grid.vertices); upload(coverage_buffers_[1],grid.offsets); upload(coverage_buffers_[2],grid.indices);
        if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("Coverage geometry upload failed");
        coverage_stats_={grid.base_build_ms,grid.compact_build_ms,
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-upload_start).count(),
            original_bytes,total_bytes-original_bytes,original_refs,grid.indices.size()-original_refs};
        coverage_dirty_ = false;
        ++coverage_revision_;
    }
    map_dirty_ = false;
    ++map_revision_;
}

void LiveRenderer::prepare(int width, int height, const glm::mat4& view_projection, const LightSettings& settings) {
    resize(width, height);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);

    if (settings_ != settings) {
        if(settings_.elevation!=settings.elevation || settings_.azimuth!=settings.azimuth) coverage_dirty_=true;
        settings_ = settings;
        light_ = Light(settings_.elevation, settings_.azimuth);
        map_dirty_ = true;
    }
    if (map_dirty_) update_map();

    scene_.bind();
    glViewport(0, 0, width, height);
    const float zero[]{0, 0, 0, 0};
    const float far_depth = 1.0f;
    for (int i = 0; i < 4; ++i) glClearBufferfv(GL_COLOR, i, zero);
    glClearBufferfv(GL_DEPTH, 0, &far_depth);
    scene_shader_.bind();
    scene_shader_.set_mat4("viewProjection", view_projection);
    set_light(scene_shader_, light_);
    draw_mesh();
}

void LiveRenderer::bind_mask(const Arm& arm, int radius, bool bias_overlay) const {
    mask_.bind();
    glViewport(0, 0, mask_.width(), mask_.height());
    glDisable(GL_DEPTH_TEST);
    if(arm.method==int(Method::coverage) || arm.method==int(Method::surface_normal) || arm.method==int(Method::surface_complete) || arm.method==int(Method::adaptive)) for(unsigned i=0;i<3;++i) glBindBufferBase(GL_SHADER_STORAGE_BUFFER,i,coverage_buffers_[i]);
    pass_.bind(arm, radius, bias_overlay, settings_.resolution, settings_.warp,
        {scene_.color(0), scene_.color(1), scene_.color(2), light_map_.color(0), light_map_.color(1)});
}

void LiveRenderer::render_mask(const std::array<Arm, 2>& arms, int radius, LiveView view, int split_x) const {
    if (view == LiveView::light_depth || view == LiveView::unshadowed || view == LiveView::geometric_normal) return;
    const bool bias = view == LiveView::bias;
    if (split_x < 0) {
        bind_mask(arms[1], radius, bias);
        draw();
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, split_x, mask_.height());
    bind_mask(arms[0], radius, bias);
    draw();
    glScissor(split_x, 0, mask_.width() - split_x, mask_.height());
    bind_mask(arms[1], radius, bias);
    draw();
    glDisable(GL_SCISSOR_TEST);
}

// The comparison pass is optional and excluded from the bias-only timer.
void LiveRenderer::apply_contact_check(const glm::mat4& vp, int left_width) const {
    const auto& shader = contact_shader_;
    if (left_width >= 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0,0,left_width,mask_.height());
    }
    mask_.bind();
    glViewport(0,0,mask_.width(),mask_.height());
    glDisable(GL_DEPTH_TEST);
    shader.bind();
    set_light(shader,light_);
    shader.set_mat4("viewProjection",vp);
    set_texture(shader,0,"positions",scene_.color(0));
    // Union the binary occlusion masks without sampling the active draw target.
    glEnable(GL_BLEND);
    glBlendEquation(GL_MAX);
    draw();
    glDisable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    if (left_width >= 0) glDisable(GL_SCISSOR_TEST);
}

void LiveRenderer::display(const glm::mat4& view_projection, const glm::vec3& eye,
                           LiveView view, int split_x, const Framebuffer* photo) const {
    if(photo)photo->bind();else Framebuffer::bind_default();
    glViewport(0, 0, scene_.width(), scene_.height());
    glDisable(GL_DEPTH_TEST);
    display_shader_.bind();
    display_shader_.set_mat4("inverseViewProjection", glm::inverse(view_projection));
    display_shader_.set_vec3("eye", eye);
    display_shader_.set_vec3("sunDirection", to_glm(light_.to_sun));
    display_shader_.set_vec3("lightU", to_glm(light_.u));
    display_shader_.set_vec3("lightV", to_glm(light_.v));
    display_shader_.set_vec2("resolution", {static_cast<float>(scene_.width()), static_cast<float>(scene_.height())});
    display_shader_.set_int("displayMode", static_cast<int>(view));
    display_shader_.set_int("splitX", split_x);
    display_shader_.set_int("figureScene", figureMesh_ && active_mesh_==MeshSlot::scene ? 1 : 0);
    set_texture(display_shader_, 4, "cameraDepth", scene_.depth());
    set_texture(display_shader_, 0, "positions", scene_.color(0));
    set_texture(display_shader_, 1, "surface", scene_.color(3));
    set_texture(display_shader_, 2, "visibility", mask_.color());
    set_texture(display_shader_, 3, "depthSlope", light_map_.color(0));
    set_texture(display_shader_, 5, "gradients", scene_.color(1));
    draw();
}

void LiveRenderer::upload_figure_mask(std::span<const std::uint8_t> pixels) {
    if(pixels.size()!=std::size_t(mask_.width())*mask_.height())
        throw std::invalid_argument("Figure mask dimensions do not match");
    GLint alignment=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTextureSubImage2D(mask_.color(),0,0,0,mask_.width(),mask_.height(),GL_RED,GL_UNSIGNED_BYTE,pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
}

std::vector<std::uint8_t> LiveRenderer::read_mask() const {
    return read_texture<std::uint8_t>(mask_.color(), mask_.width(), mask_.height(), GL_RED, GL_UNSIGNED_BYTE);
}

std::vector<float> LiveRenderer::read_depth() const {
    return read_texture<float>(light_map_.color(), light_map_.width(), light_map_.height(), GL_RED, GL_FLOAT);
}

std::vector<glm::vec4> LiveRenderer::read_receivers() const {
    return read_texture<glm::vec4>(scene_.color(0), scene_.width(), scene_.height(), GL_RGBA, GL_FLOAT);
}

}  // namespace lab
