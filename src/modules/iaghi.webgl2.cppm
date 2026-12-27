// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

// IAGHI: WebGL 2 backend (library-internal module), for browsers and web views without WebGPU.
module;

#include <functional>

#include <GLES3/gl3.h>
#include <emscripten/html5_webgl.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

export module iaghi.webgl2;

import auxid;
import iaghi.backend;
export import iaghi.types;

AU_PROFILE(trusted, "it calls the C functions of WebGL, and only Device and Commands use it, which check first");

// How this looks like WebGPU from the outside:
// - Commands are kept, and run when the frame ends. So a write into a buffer counts for the whole frame.
// - Every picture is drawn upside down for OpenGL, so that the first row of an image is its top. The vertex shader gets
//   a few lines for that, and for depths from 0 to 1. The last step of a frame turns the picture around for the canvas.
// - A storage buffer is a texture of whole numbers, and shaders can only read it.
export namespace iaghi::backend
{
  // How many groups of 16 bytes a row of a storage buffer's texture has. The shaders know this number too.
  inline constexpr u32 WEBGL2_STORAGE_WIDTH = 1024;
  inline constexpr u32 WEBGL2_MAX_VERTEX_BUFFERS = 16;

  class WebGL2Backend
  {
public:
    static constexpr bool HAS_PUSH_CONSTANTS = false;

    static auto create_device(const InitInfo &init_info) -> Result<Device>;
    static auto create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete) -> void;
    static auto destroy_device(Device device) -> void;

    static auto create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
        -> Result<void>;
    static auto destroy_buffers(Device device, Span<const Buffer> handles) -> void;
    static auto write_buffer(Device device, Buffer buffer, u64 offset, Span<const u8> bytes) -> Result<bool>;
    static auto read_buffer(Device device, Buffer buffer, u64 offset, Span<u8> out) -> Result<void>;

    static auto create_images(Device device, Span<const ImageDesc> descs, Span<Image *const> out_handles)
        -> Result<void>;
    static auto destroy_images(Device device, Span<const Image> handles) -> void;
    static auto upload_image_data(Device device, Span<const Image> handles, Span<const u8 *const> image_data,
                                  bool generate_mip_maps) -> Result<void>;

    static auto create_samplers(Device device, Span<const SamplerDesc> descs, Span<Sampler *const> out_handles)
        -> Result<void>;
    static auto destroy_samplers(Device device, Span<const Sampler> handles) -> void;

    static auto create_binding_layouts(Device device, Span<const Span<const BindingLayoutEntry>> entry_sets,
                                       Span<BindingLayout *const> out_layouts) -> Result<void>;
    static auto destroy_binding_layouts(Device device, Span<const BindingLayout> layouts) -> void;

    static auto create_descriptor_tables(Device device, bool is_frame_bound, BindingLayout layout,
                                         Span<DescriptorTable *const> out_tables) -> Result<void>;
    static auto destroy_descriptor_table(Device device, DescriptorTable table) -> void;
    static auto update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void;

    static auto create_shader(Device device, const void *spirv_code, usize size, ShaderStage stage) -> Result<Shader>;
    static auto create_shader_from_wgsl(Device device, StringView wgsl_code, ShaderStage stage,
                                        const char *entry_point = "main") -> Result<Shader>;
    static auto create_shader_from_glsl_es(Device device, StringView code, ShaderStage stage) -> Result<Shader>;
    static auto destroy_shaders(Device device, Span<const Shader> shaders) -> void;

    static auto create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>;
    static auto create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>;
    static auto destroy_pipeline(Device device, Pipeline pipeline) -> void;

    static auto resize_swapchain(Device device, u32 width, u32 height) -> Result<void>;
    static auto get_swapchain_format(Device device) -> Format;
    static auto get_swapchain_depth_format(Device device) -> Format;
    static auto get_swapchain_extent(Device device, u32 &width, u32 &height) -> void;
    static auto get_swapchain_image_count(Device device) -> u32;

    static auto begin_frame(Device device) -> Result<CommandBuffer>;
    static auto end_frame(Device device) -> Result<void>;
    static auto get_active_frame_index(Device device) -> u32;

    static auto copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>;

    static auto wait_idle(Device device) -> void;

    static auto execute_single_time_commands(Device device, const std::function<void(CommandBuffer)> &commands_callback)
        -> Result<void>;

    static auto cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset = 0,
                                u64 dst_offset = 0) -> void;

    static auto cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                                        Span<const u64> offsets) -> void;
    static auto cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices) -> void;

    static auto cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void;
    static auto cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void;

    static auto cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void;
    static auto cmd_end_rendering(CommandBuffer cmd) -> void;

    static auto cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data)
        -> void;

    static auto cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                      DescriptorTable table) -> void;
    static auto cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline, DescriptorTable table,
                                          Span<const u32> offsets) -> void;

    static auto cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void;
    static auto cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void;

    static auto cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex, u32 first_instance)
        -> void;
    static auto cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index,
                                 u32 first_vertex, u32 first_instance) -> void;
    static auto cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count, u32 stride)
        -> void;
    static auto cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                          u32 stride) -> void;
    static auto cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void;

    static auto cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                     Span<const ImageBarrier> image_barriers) -> void;
  };

  // What a format is for the functions of OpenGL. `internal` is 0 if WebGL 2 has no such image.
  struct WebGL2Format
  {
    GLenum internal{0};
    GLenum layout{0};
    GLenum type{0};
    bool has_mip_map_maker{false};
    // OpenGL has no such order, so the bytes are swapped on their way in and out.
    bool is_bgra{false};
  };

  [[nodiscard]] auto webgl2_format_of(Format format) -> WebGL2Format;

  class WebGL2Device;

  struct AU_TRUSTED("the backend destroys what it names") WebGL2Buffer
  {
    u64 size{0};
    // With what is added to the end, because uniform blocks come in groups of 16 bytes.
    u64 allocated_size{0};
    // 0 if nothing but a storage or indirect buffer.
    GLuint handle{0};
    GLenum target{GL_ARRAY_BUFFER};
    // Only a storage buffer has it.
    GLuint texture{0};
    // Storage and indirect buffers are kept here too.
    Vec<u8> bytes{};
    // The bytes that the texture does not have yet.
    u64 dirty_begin{0};
    u64 dirty_end{0};

    auto write(u64 offset, Span<const u8> source) -> void;
    auto read(u64 offset, Span<u8> out) const -> void;
    auto update_texture() -> void;
    auto destroy() -> void;
  };

  struct AU_TRUSTED("the backend destroys what it names") WebGL2Image
  {
    GLuint handle{0};
    GLenum target{GL_TEXTURE_2D};
    Format format{Format::Undefined};
    u32 width{1};
    u32 height{1};
    u32 depth_or_layers{1};
    u32 mip_level_count{1};
  };

  struct WebGL2Sampler
  {
    GLuint handle{0};
  };

  struct WebGL2Shader
  {
    GLuint handle{0};
    ShaderStage stage{ShaderStage::Vertex};
  };

  struct WebGL2BindingLayout
  {
    // In the order of their numbers, which is also that of the dynamic offsets.
    Vec<BindingLayoutEntry> entries{};
  };

  struct AU_TRUSTED("the device layer keeps everything that is in a table") WebGL2BoundEntry
  {
    u32 binding{0};
    BindingType type{BindingType::UniformBuffer};
    WebGL2Buffer *buffer{nullptr};
    u64 offset{0};
    u64 range{0};
    const WebGL2Image *image{nullptr};
    const WebGL2Sampler *sampler{nullptr};
  };

  struct WebGL2DescriptorTable
  {
    Vec<WebGL2BoundEntry> entries{};
  };

  struct WebGL2Attribute
  {
    u32 location{0};
    u32 binding{0};
    u32 stride{0};
    u32 offset{0};
    GLint component_count{0};
    GLenum type{GL_FLOAT};
    bool is_normalized{false};
    bool is_integer{false};
    bool is_per_instance{false};
  };

  // Where one resource goes: a uniform block, or a texture with or without a sampler.
  struct WebGL2Slot
  {
    u32 set{0};
    u32 binding{0};
    bool is_block{false};
    Option<u32> sampler_binding{};
    // Of the uniform blocks, or of the textures.
    u32 unit{0};
  };

  struct WebGL2Pipeline
  {
    GLuint program{0};
    GLint first_instance{-1};
    GLint base_vertex{-1};
    Vec<WebGL2Attribute> attributes{};
    Vec<WebGL2Slot> slots{};
    GLenum topology{GL_TRIANGLES};
    CullMode cull_mode{CullMode::None};
    BlendMode blend_mode{BlendMode::Opaque};
    bool has_depth_test{false};
  };

  // What OpenGL is set to while the commands of a frame run.
  struct AU_TRUSTED("the device layer keeps what a frame uses until the next one") WebGL2State
  {
    struct VertexBuffer
    {
      const WebGL2Buffer *buffer{nullptr};
      u64 offset{0};
    };

    WebGL2Device *device{nullptr};
    const WebGL2Pipeline *pipeline{nullptr};
    VertexBuffer vertex_buffers[WEBGL2_MAX_VERTEX_BUFFERS]{};
    GLenum index_type{GL_UNSIGNED_SHORT};
    u64 index_offset{0};
    u32 enabled_attributes{0};
    bool are_attributes_set{false};
    i64 base_vertex{0};
    u32 first_instance{0};
    // Only for a pass that does not draw on the screen.
    GLuint framebuffer{0};
    Vec<GLenum> discarded{};
    // The first mistake.
    Option<Error> error{};

    auto stop(Unexpected<Error> mistake) -> void;
    [[nodiscard]] auto prepare_draw(i64 vertex, u32 instance) -> bool;
    auto draw(u32 vertex_count, u32 instance_count, u32 first_vertex, u32 instance) -> void;
    auto draw_indexed(u32 index_count, u32 instance_count, u32 first_index, i32 vertex, u32 instance) -> void;
  };

  struct AU_TRUSTED("it belongs to the device") WebGL2CommandBuffer
  {
    WebGL2Device *device{nullptr};
    Vec<std::function<void(WebGL2State &)>> commands{};

    // Runs and forgets them.
    auto run() -> Result<void>;
  };

  class AU_TRUSTED("it owns what it names") WebGL2Device
  {
public:
    static auto create(const InitInfo &init_info) -> Result<WebGL2Device *>;
    auto destroy() -> void;

    // OpenGL's functions work on the current context, and there may be several devices.
    auto make_current() const -> void;
    [[nodiscard]] auto is_lost() const -> bool;
    // The mistakes that OpenGL found. Asking takes time, so only with validation.
    [[nodiscard]] auto check(const char *what) const -> Result<void>;

    auto resize(u32 width, u32 height) -> Result<void>;
    auto present() -> void;

    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context{0};
    // The canvas, or empty without one.
    String canvas{};
    bool has_validation{false};
    u32 width{1};
    u32 height{1};
    Format color_format{Format::R8G8B8A8Unorm};
    GLuint vertex_array{0};
    GLuint screen_color{0};
    GLuint screen_depth{0};
    GLuint screen_framebuffer{0};
    GLuint present_program{0};
    GLint present_height{-1};
    WebGL2CommandBuffer frame{};
    GLint max_texture_size{0};

private:
    auto destroy_screen() -> void;
  };

  static_assert(IAGHI_BACKEND<WebGL2Backend>, "Each backend must satisfy the IAGHI_BACKEND concept");
} // namespace iaghi::backend
