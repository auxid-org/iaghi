// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

// Draws without a canvas, and looks at the pixels. The coordinates, colors and depths must be those of WebGPU.

#include <auxid/macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <utility>

import auxid;
import iaghi;

using namespace au;
using namespace iaghi;

namespace
{
  constexpr u32 SIZE = 64;

  struct Color
  {
    u8 r{0};
    u8 g{0};
    u8 b{0};
    u8 a{0};
  };

  constexpr Color RED{255, 0, 0, 255};
  constexpr Color GREEN{0, 255, 0, 255};
  constexpr Color BLUE{0, 0, 255, 255};
  constexpr Color BLACK{0, 0, 0, 255};

  // The numbers of the frame that the tests change most. In std140, a vec4 takes 16 bytes.
  struct Quad
  {
    f32 rect[4]; // From the left bottom to the right top, in clip space.
    f32 color[4];
    f32 depth[4];
  };

  constexpr StringView QUAD_VERTEX = R"glsl(
uniform u_0_0 { vec4 rect; vec4 color; vec4 depth; };
void main() {
  uint i = iaghi_vertex_index;
  vec2 corner = vec2((i == 1u || i == 2u || i == 4u) ? 1.0 : 0.0, (i == 2u || i == 4u || i == 5u) ? 1.0 : 0.0);
  gl_Position = vec4(mix(rect.xy, rect.zw, corner), depth.x, 1.0);
}
)glsl";

  constexpr StringView QUAD_FRAGMENT = R"glsl(
uniform u_0_0 { vec4 rect; vec4 color; vec4 depth; };
out vec4 result;
void main() { result = color; }
)glsl";

  [[nodiscard]] auto make_device() -> Result<Device>
  {
    return Device::create({.app_name = "tests", .has_validation = true, .width = SIZE, .height = SIZE});
  }

  [[nodiscard]] auto expect(bool is_true, StringView what) -> Result<void>
  {
    if (!is_true)
      return fail("{}", what);
    return {};
  }

  // Row 0 is the top.
  [[nodiscard]] auto expect_pixel(Device &device, u32 x, u32 y, Color wanted, StringView what, int tolerance = 1)
      -> Result<void>
  {
    Vec<u8> picture;
    picture.resize(SIZE * SIZE * 4);
    AU_TRY_DISCARD(device.read_screen_into(picture));
    const u8 *p = picture.data() + (y * SIZE + x) * 4;
    const auto is_near = [&](u8 a, u8 b) { return std::abs(int(a) - int(b)) <= tolerance; };
    if (is_near(p[0], wanted.r) && is_near(p[1], wanted.g) && is_near(p[2], wanted.b) && is_near(p[3], wanted.a))
      return {};
    return fail("{}: the pixel {},{} is {},{},{},{} and not {},{},{},{}", what, x, y, p[0], p[1], p[2], p[3], wanted.r,
                wanted.g, wanted.b, wanted.a);
  }

  struct QuadSetup
  {
    BindingLayout layout{};
    Pipeline pipeline{};
  };

  [[nodiscard]] auto make_quad_pipeline(Device &device, BindingType type, GraphicsPipelineOptions options)
      -> Result<QuadSetup>
  {
    const BindingLayoutEntry entries[] = {
        {.binding = 0, .stages = ShaderStage::Vertex | ShaderStage::Fragment, .type = type}};
    QuadSetup setup;
    setup.layout = AU_TRY(device.create_binding_layout(entries));
    const BindingLayout layouts[] = {setup.layout};
    options.vertex_shader = AU_TRY(device.create_shader_from_glsl_es(QUAD_VERTEX, ShaderStage::Vertex));
    options.fragment_shader = AU_TRY(device.create_shader_from_glsl_es(QUAD_FRAGMENT, ShaderStage::Fragment));
    options.binding_layouts = layouts;
    setup.pipeline = AU_TRY(device.create_graphics_pipeline(options));
    return setup;
  }

  // Draws `quads` one after the other. Each has its own numbers in one buffer, 256 bytes apart.
  [[nodiscard]] auto draw_quads(Device &device, Span<const Quad> quads, GraphicsPipelineOptions options = {})
      -> Result<void>
  {
    const QuadSetup setup = AU_TRY(make_quad_pipeline(device, BindingType::DynamicUniformBuffer, options));
    const auto numbers = AU_TRY(device.create_buffer(
        {.size = 256 * quads.size(), .usage = BufferUsage::DynamicOffsetUniform, .is_cpu_visible = true}));
    for (usize i = 0; i < quads.size(); ++i)
      AU_TRY_DISCARD(device.write_buffer(numbers, bytes_of(quads[i]), i * 256));
    const auto table = AU_TRY(device.create_descriptor_table(setup.layout));
    const DescriptorUpdate updates[] = {{.binding = 0, .buffer = numbers, .buffer_range = sizeof(Quad)}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));

    auto frame = AU_TRY(device.begin_frame());
    const ColorAttachment screen[] = {{.clear_color = {0.0f, 0.0f, 0.0f, 1.0f}}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(setup.pipeline);
    for (u32 i = 0; i < quads.size(); ++i)
    {
      const u32 offsets[] = {i * 256};
      frame->bind_descriptor_table(0, table, offsets);
      frame->draw(6);
    }
    frame->end_render_pass();
    return std::move(*frame).end();
  }

  auto test_top_is_up() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    // y goes up in clip space, so this is the upper left quarter.
    const Quad quads[] = {{{-1, 0, 0, 1}, {1, 0, 0, 1}, {0.5f}}};
    AU_TRY_DISCARD(draw_quads(device, quads, {.blend_mode = BlendMode::Opaque}));
    AU_TRY_DISCARD(expect_pixel(device, 5, 5, RED, "upper left"));
    AU_TRY_DISCARD(expect_pixel(device, 5, 60, BLACK, "lower left"));
    return expect_pixel(device, 60, 5, BLACK, "upper right");
  }

  auto test_culling() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    // The corners go counter-clockwise, and clockwise if left and right change places.
    const Quad quads[] = {{{-1, -1, 0, 1}, {1, 0, 0, 1}, {0.5f}}, {{1, -1, 0, 1}, {0, 1, 0, 1}, {0.5f}}};
    AU_TRY_DISCARD(draw_quads(device, quads, {.cull_mode = CullMode::Back}));
    AU_TRY_DISCARD(expect_pixel(device, 10, 30, RED, "the front stays"));
    AU_TRY_DISCARD(expect_pixel(device, 50, 30, BLACK, "the back goes"));
    AU_TRY_DISCARD(draw_quads(device, quads, {.cull_mode = CullMode::Front}));
    AU_TRY_DISCARD(expect_pixel(device, 10, 30, BLACK, "the front goes"));
    return expect_pixel(device, 50, 30, GREEN, "the back stays");
  }

  auto test_depth() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    // Depths go from 0 to 1. One of 0.2 would be behind 0.6 if they went from -1, and -0.5 is outside.
    const Quad quads[] = {{{-1, -1, 1, 1}, {1, 0, 0, 1}, {0.2f}},
                          {{-1, -1, 1, 1}, {0, 1, 0, 1}, {0.6f}},
                          {{-1, -1, 1, 1}, {0, 0, 1, 1}, {-0.5f}}};
    AU_TRY_DISCARD(draw_quads(device, quads));
    return expect_pixel(device, 30, 30, RED, "the nearest");
  }

  auto test_blending() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const Quad quads[] = {{{-1, -1, 1, 1}, {1, 0, 0, 1}, {0.5f}}, {{-1, -1, 1, 1}, {0, 0, 1, 0.5f}, {0.5f}}};
    AU_TRY_DISCARD(draw_quads(device, quads, {.blend_mode = BlendMode::Alpha}));
    return expect_pixel(device, 30, 30, {128, 0, 128, 255}, "half of each");
  }

  // A write counts for the whole frame, also for what was recorded before it.
  auto test_late_write() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const QuadSetup setup = AU_TRY(make_quad_pipeline(device, BindingType::UniformBuffer, {}));
    const auto numbers = AU_TRY(
        device.create_buffer({.size = sizeof(Quad), .usage = BufferUsage::FrameBoundUniform, .is_cpu_visible = true}));
    const auto table = AU_TRY(device.create_descriptor_table(setup.layout, {.is_frame_bound = true}));
    const DescriptorUpdate updates[] = {{.binding = 0, .buffer = numbers}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));
    auto frame = AU_TRY(device.begin_frame());
    const ColorAttachment screen[] = {{}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(setup.pipeline);
    frame->bind_descriptor_table(0, table);
    frame->draw(6);
    frame->end_render_pass();
    const Quad quad{{-1, -1, 1, 1}, {0, 1, 0, 1}, {0.5f}};
    AU_TRY_DISCARD(device.write_buffer(numbers, bytes_of(quad)));
    // What a frame uses may be destroyed before the frame ends.
    device.destroy_buffer(numbers);
    device.destroy_pipeline(setup.pipeline);
    AU_TRY_DISCARD(std::move(*frame).end());
    return expect_pixel(device, 30, 30, GREEN, "the late write");
  }

  // Base vertex, first index and first instance, attributes for each instance, and a storage buffer with rows.
  auto test_instances(bool is_indirect) -> Result<void>
  {
    auto device = AU_TRY(make_device());
    constexpr StringView VERTEX = R"glsl(
layout(location = 0) in vec2 position;
layout(location = 1) in float shift;
layout(location = 2) in uint color_index;
uniform usampler2D b_0_0;
flat out vec4 color;
void main() {
  color = uintBitsToFloat(iaghi_load(b_0_0, color_index));
  if (iaghi_instance_index < 1u || iaghi_instance_index > 2u || iaghi_vertex_index < 3u) color = vec4(1.0);
  gl_Position = vec4(position.x + shift, position.y, 0.5, 1.0);
}
)glsl";
    constexpr StringView FRAGMENT = R"glsl(
flat in vec4 color;
out vec4 result;
void main() { result = color; }
)glsl";
    const BindingLayoutEntry entries[] = {
        {.binding = 0, .stages = ShaderStage::Vertex, .type = BindingType::StorageBuffer, .is_read_only = true}};
    const BindingLayout layouts[] = {AU_TRY(device.create_binding_layout(entries))};
    const VertexBinding bindings[] = {{.binding = 0, .stride = 8},
                                      {.binding = 1, .stride = 8, .input_rate = InputRate::Instance}};
    const VertexAttribute attributes[] = {
        {.location = 0, .binding = 0, .format = Format::R32G32Float, .offset = 0},
        {.location = 1, .binding = 1, .format = Format::R32Float, .offset = 0},
        {.location = 2, .binding = 1, .format = Format::R32Uint, .offset = 4},
    };
    const auto pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = AU_TRY(device.create_shader_from_glsl_es(VERTEX, ShaderStage::Vertex)),
        .fragment_shader = AU_TRY(device.create_shader_from_glsl_es(FRAGMENT, ShaderStage::Fragment)),
        .cull_mode = CullMode::None,
        .binding_layouts = layouts,
        .vertex_bindings = bindings,
        .vertex_attributes = attributes,
    }));

    // The first three of each are never used.
    const f32 vertices[] = {9, 9, 9, 9, 9, 9, -1, -1, 0, -1, -1, 1, 0, 1};
    const u16 indices[] = {9, 9, 9, 0, 1, 2, 2, 1, 3};

    struct Instance
    {
      f32 shift;
      u32 color_index;
    };

    // 1500 is in the second row of the texture.
    const Instance instances[] = {{9, 0}, {0, 7}, {1, 1500}};
    const auto vertex_buffer = AU_TRY(
        device.create_buffer({.size = sizeof(vertices), .usage = BufferUsage::Vertex, .data = bytes_of(vertices)}));
    const auto index_buffer =
        AU_TRY(device.create_buffer({.size = sizeof(indices), .usage = BufferUsage::Index, .data = bytes_of(indices)}));
    const auto instance_buffer = AU_TRY(
        device.create_buffer({.size = sizeof(instances), .usage = BufferUsage::Vertex, .data = bytes_of(instances)}));
    const auto colors = AU_TRY(device.create_buffer({.size = 2000 * 16, .usage = BufferUsage::StaticStorage}));
    const f32 red[] = {1, 0, 0, 1};
    const f32 blue[] = {0, 0, 1, 1};
    AU_TRY_DISCARD(device.write_buffer(colors, bytes_of(red), 7 * 16));
    AU_TRY_DISCARD(device.write_buffer(colors, bytes_of(blue), 1500 * 16));
    const auto table = AU_TRY(device.create_descriptor_table(layouts[0]));
    const DescriptorUpdate updates[] = {{.binding = 0, .buffer = colors}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));
    const u32 draw[] = {6, 2, 3, 3, 1};
    const auto draw_buffer =
        AU_TRY(device.create_buffer({.size = sizeof(draw), .usage = BufferUsage::Indirect, .data = bytes_of(draw)}));

    auto frame = AU_TRY(device.begin_frame());
    const ColorAttachment screen[] = {{}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(pipeline);
    frame->bind_descriptor_table(0, table);
    frame->bind_vertex_buffer(0, vertex_buffer);
    frame->bind_vertex_buffer(1, instance_buffer);
    frame->bind_index_buffer(index_buffer, IndexType::U16);
    if (is_indirect)
      frame->draw_indexed_indirect(draw_buffer, 0, 1, sizeof(draw));
    else
      frame->draw_indexed(6, 2, 3, 3, 1);
    frame->end_render_pass();
    AU_TRY_DISCARD(std::move(*frame).end());
    AU_TRY_DISCARD(expect_pixel(device, 10, 30, RED, "the first instance"));
    return expect_pixel(device, 50, 30, BLUE, "the second instance");
  }

  // Draws a picture with a red upper half and a depth of 0.25 on images, and then reads both in a shader.
  auto test_render_to_image() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const auto color = AU_TRY(device.create_image({.width = 32,
                                                   .height = 32,
                                                   .format = Format::R8G8B8A8Unorm,
                                                   .usage = ImageUsage::ColorTarget | ImageUsage::Sampled}));
    const auto depth = AU_TRY(device.create_image({.width = 32,
                                                   .height = 32,
                                                   .format = Format::D32Sfloat,
                                                   .usage = ImageUsage::DepthTarget | ImageUsage::Sampled}));
    const Format color_formats[] = {Format::R8G8B8A8Unorm};
    const QuadSetup first = AU_TRY(make_quad_pipeline(
        device, BindingType::UniformBuffer, {.color_formats = color_formats, .depth_format = Format::D32Sfloat}));
    const Quad quad{{-1, 0, 1, 1}, {1, 0, 0, 1}, {0.25f}};
    const auto numbers = AU_TRY(
        device.create_buffer({.size = sizeof(Quad), .usage = BufferUsage::StaticUniform, .data = bytes_of(quad)}));
    const auto first_table = AU_TRY(device.create_descriptor_table(first.layout));
    const DescriptorUpdate first_updates[] = {{.binding = 0, .buffer = numbers}};
    AU_TRY_DISCARD(device.update_descriptor_table(first_table, first_updates));

    const BindingLayoutEntry entries[] = {{.binding = 0, .type = BindingType::SampledImage},
                                          {.binding = 1, .type = BindingType::Sampler},
                                          {.binding = 2, .type = BindingType::SampledImage, .is_depth_image = true}};
    const BindingLayout layouts[] = {AU_TRY(device.create_binding_layout(entries))};
    const auto second = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = AU_TRY(device.create_shader_from_glsl_es(R"glsl(
out vec2 uv;
void main() {
  uv = vec2(iaghi_vertex_index & 1u, iaghi_vertex_index >> 1u) * 2.0;
  gl_Position = vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.5, 1.0);
}
)glsl",
                                                                  ShaderStage::Vertex)),
        .fragment_shader = AU_TRY(device.create_shader_from_glsl_es(R"glsl(
in vec2 uv;
uniform sampler2D t_0_0_s1;
uniform sampler2D t_0_2;
out vec4 result;
void main() {
  float depth = texelFetch(t_0_2, ivec2(uv * vec2(textureSize(t_0_2, 0))), 0).r;
  result = vec4(texture(t_0_0_s1, uv).r, depth, 0.0, 1.0);
}
)glsl",
                                                                    ShaderStage::Fragment)),
        .cull_mode = CullMode::None,
        .binding_layouts = layouts,
    }));
    const auto sampler = AU_TRY(device.create_sampler());
    const auto second_table = AU_TRY(device.create_descriptor_table(layouts[0]));
    const DescriptorUpdate updates[] = {
        {.binding = 0, .image = color}, {.binding = 1, .sampler = sampler}, {.binding = 2, .image = depth}};
    AU_TRY_DISCARD(device.update_descriptor_table(second_table, updates));

    // Twice, because the second frame draws on images that the first has read.
    for (int i = 0; i < 2; ++i)
    {
      auto frame = AU_TRY(device.begin_frame());
      const ColorAttachment image[] = {{.image = color}};
      frame->begin_render_pass(
          {.width = 32, .height = 32, .colors = image, .depth = DepthAttachment{.image = depth, .is_stored = true}});
      frame->bind_pipeline(first.pipeline);
      frame->bind_descriptor_table(0, first_table);
      frame->draw(6);
      frame->end_render_pass();
      const ColorAttachment screen[] = {{}};
      frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
      frame->bind_pipeline(second);
      frame->bind_descriptor_table(0, second_table);
      frame->draw(3);
      frame->end_render_pass();
      AU_TRY_DISCARD(std::move(*frame).end());
    }
    AU_TRY_DISCARD(expect_pixel(device, 30, 5, {255, 64, 0, 255}, "the upper half"));
    return expect_pixel(device, 30, 60, {0, 255, 0, 255}, "the lower half");
  }

  // The first row of an image is its top, sRGB texels become linear, and BGRA comes out in the right order.
  auto test_textures() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const BindingLayoutEntry entries[] = {{.binding = 0, .type = BindingType::CombinedImageSampler}};
    const BindingLayout layouts[] = {AU_TRY(device.create_binding_layout(entries))};
    const auto pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = AU_TRY(device.create_shader_from_glsl_es(R"glsl(
void main() { gl_Position = vec4(vec2(iaghi_vertex_index & 1u, iaghi_vertex_index >> 1u) * 4.0 - 1.0, 0.5, 1.0); }
)glsl",
                                                                  ShaderStage::Vertex)),
        .fragment_shader = AU_TRY(device.create_shader_from_glsl_es(R"glsl(
uniform sampler2D t_0_0;
out vec4 result;
void main() { result = vec4(textureLod(t_0_0, gl_FragCoord.xy / 64.0, gl_FragCoord.x < 32.0 ? 0.0 : 1.0).rgb, 1.0); }
)glsl",
                                                                    ShaderStage::Fragment)),
        .cull_mode = CullMode::None,
        .binding_layouts = layouts,
    }));
    const auto image = AU_TRY(device.create_image({
        .width = 2,
        .height = 2,
        .mip_level_count = 2,
        .format = Format::B8G8R8A8Srgb,
        .usage = ImageUsage::Sampled | ImageUsage::TransferDst | ImageUsage::TransferSrc,
    }));
    // Blue, green, red: a first row of half red, and a second one of blue.
    const u8 texels[] = {0, 0, 128, 255, 0, 0, 128, 255, 255, 0, 0, 255, 255, 0, 0, 255};
    AU_TRY_DISCARD(device.upload_image(image, texels, true));
    const auto sampler = AU_TRY(device.create_sampler({.is_linear = false}));
    const auto table = AU_TRY(device.create_descriptor_table(layouts[0]));
    const DescriptorUpdate updates[] = {{.binding = 0, .image = image, .sampler = sampler}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));
    auto frame = AU_TRY(device.begin_frame());
    const ColorAttachment screen[] = {{}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(pipeline);
    frame->bind_descriptor_table(0, table);
    frame->draw(3);
    frame->end_render_pass();
    AU_TRY_DISCARD(std::move(*frame).end());
    // 128 in sRGB is 0.216.
    AU_TRY_DISCARD(expect_pixel(device, 5, 5, {55, 0, 0, 255}, "the first row"));
    AU_TRY_DISCARD(expect_pixel(device, 5, 60, BLUE, "the second row"));
    // A browser may mix sRGB numbers without making them linear, which gives other shades.
    return expect_pixel(device, 50, 30, {27, 0, 128, 255}, "the second mip level", 90);
  }

  auto test_viewport_and_scissor() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const QuadSetup setup = AU_TRY(make_quad_pipeline(device, BindingType::UniformBuffer, {}));
    const Quad quad{{-1, -1, 1, 1}, {1, 0, 0, 1}, {0.5f}};
    const auto numbers = AU_TRY(
        device.create_buffer({.size = sizeof(Quad), .usage = BufferUsage::StaticUniform, .data = bytes_of(quad)}));
    const auto table = AU_TRY(device.create_descriptor_table(setup.layout));
    const DescriptorUpdate updates[] = {{.binding = 0, .buffer = numbers}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));
    auto frame = AU_TRY(device.begin_frame());
    const ColorAttachment screen[] = {{.clear_color = {0, 0, 0, 1}}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(setup.pipeline);
    frame->bind_descriptor_table(0, table);
    frame->set_viewport(0, 0, 32, 32);
    frame->set_scissor(0, 16, 64, 48);
    frame->draw(6);
    frame->end_render_pass();
    AU_TRY_DISCARD(std::move(*frame).end());
    AU_TRY_DISCARD(expect_pixel(device, 10, 20, RED, "inside of both"));
    AU_TRY_DISCARD(expect_pixel(device, 10, 10, BLACK, "above the scissor"));
    AU_TRY_DISCARD(expect_pixel(device, 40, 20, BLACK, "right of the viewport"));
    return expect_pixel(device, 10, 40, BLACK, "below the viewport");
  }

  auto test_buffers() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const u32 numbers[] = {1, 2, 3, 4};
    const auto source = AU_TRY(device.create_buffer(
        {.size = sizeof(numbers), .usage = BufferUsage::Vertex | BufferUsage::TransferSrc, .data = bytes_of(numbers)}));
    // An index buffer is kept apart from the others, and a storage buffer is a texture.
    for (const BufferUsage usage : {BufferUsage::Vertex, BufferUsage::Index, BufferUsage::StaticStorage})
    {
      const auto target = AU_TRY(device.create_buffer({.size = 16, .usage = usage, .is_cpu_visible = true}));
      AU_TRY_DISCARD(device.execute([&](Commands &commands) { commands.copy_buffer(source, target, 8, 4, 8); }));
      u32 found[4]{};
      AU_TRY_DISCARD(device.read_buffer_into(target, Span<u8>(reinterpret_cast<u8 *>(found), sizeof(found))));
      AU_TRY_DISCARD(expect(found[0] == 0 && found[2] == 2 && found[3] == 3, "a copy has other numbers"));
    }
    return {};
  }

  auto test_mistakes() -> Result<void>
  {
    auto device = AU_TRY(make_device());
    const auto is_refused = [](const auto &result, StringView part, StringView what) -> Result<void> {
      if (result.is_ok())
        return fail("{} was accepted", what);
      const String said = result.unwrap_err().describe();
      if (!StringView(said).contains(part))
        return fail("{} says: {}", what, said);
      return {};
    };
    AU_TRY_DISCARD(is_refused(device.create_shader_from_glsl_es("void main() { nonsense; }", ShaderStage::Vertex),
                              "nonsense", "a wrong shader"));
    AU_TRY_DISCARD(is_refused(device.create_shader_from_wgsl("", ShaderStage::Vertex), "takes no WGSL", "WGSL"));
    AU_TRY_DISCARD(is_refused(device.create_buffer({.size = 4, .usage = BufferUsage::Index | BufferUsage::Vertex}),
                              "index buffer", "a buffer for vertices and indices"));
    const BindingLayoutEntry writable[] = {{.binding = 0, .type = BindingType::StorageBuffer}};
    AU_TRY_DISCARD(is_refused(device.create_binding_layout(writable), "read", "a storage buffer to write"));
    // The shaders use u_0_0, and nobody has it.
    const auto vertex = AU_TRY(device.create_shader_from_glsl_es(QUAD_VERTEX, ShaderStage::Vertex));
    const auto fragment = AU_TRY(device.create_shader_from_glsl_es(QUAD_FRAGMENT, ShaderStage::Fragment));
    AU_TRY_DISCARD(is_refused(device.create_graphics_pipeline({.vertex_shader = vertex, .fragment_shader = fragment}),
                              "uniform blocks", "a pipeline without its layout"));
    const auto lost = AU_TRY(device.create_shader_from_glsl_es(
        "uniform sampler2D my_texture; out vec4 c; void main() { c = texture(my_texture, vec2(0)); }",
        ShaderStage::Fragment));
    const auto plain =
        AU_TRY(device.create_shader_from_glsl_es("void main() { gl_Position = vec4(0); }", ShaderStage::Vertex));
    return is_refused(device.create_graphics_pipeline({.vertex_shader = plain, .fragment_shader = lost}), "my_texture",
                      "a uniform with a name of its own");
  }

  struct Test
  {
    StringView name;
    auto (*run)() -> Result<void>;
  };

  constexpr Test TESTS[] = {
      {"top is up", test_top_is_up},
      {"culling", test_culling},
      {"depth", test_depth},
      {"blending", test_blending},
      {"late write", test_late_write},
      {"instances", [] { return test_instances(false); }},
      {"indirect draw", [] { return test_instances(true); }},
      {"render to image", test_render_to_image},
      {"textures", test_textures},
      {"viewport and scissor", test_viewport_and_scissor},
      {"buffers", test_buffers},
      {"mistakes", test_mistakes},
  };
} // namespace

auto main() -> int
{
  auxid::initialize_main_thread();
  int failed = 0;
  for (const Test &test : TESTS)
  {
    const auto result = test.run();
    if (result.is_err())
      ++failed;
    const String line = result.is_ok() ? String::format("passed {}", test.name)
                                       : String::format("FAILED {}: {}", test.name, result.unwrap_err().describe());
    std::puts(line.c_str());
  }
  return failed == 0 ? 0 : 1;
}
