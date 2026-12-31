// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

// The C++17 wrapper: computes and draws off-screen, so it needs a Vulkan driver but no window.

#include <iaghi/iaghi.hpp>

#include <array>
#include <cstdio>
#include <vector>

using namespace iaghi;

namespace
{
  constexpr std::uint32_t SIZE = 64;

  int failures = 0;

  auto expect(bool ok, const char *what) -> void
  {
    if (ok)
      return;
    std::printf("FAILED: %s\n", what);
    ++failures;
  }

  // The value, or the end of the test with the text of the error.
  template<typename T> auto must(Result<T> result, const char *what)
  {
    if (result.is_err())
    {
      std::printf("FAILED: %s: %s\n", what, result.unwrap_err().describe().c_str());
      std::exit(1);
    }
    return std::move(result).unwrap();
  }

  auto test_compute(Device &device) -> void
  {
    std::vector<std::uint32_t> numbers(4, 9);
    BufferOptions options;
    options.size = 16;
    options.usage = BufferUsage::StaticStorage | BufferUsage::TransferSrc;
    options.is_cpu_visible = true;
    options.data = bytes_of(numbers);
    const Buffer buffer = must(device.create_buffer(options), "create a buffer");

    BindingLayoutEntry entry;
    entry.stages = ShaderStage::Compute;
    entry.type = BindingType::StorageBuffer;
    const BindingLayoutEntry entries[] = {entry};
    const BindingLayout layouts[] = {must(device.create_binding_layout(entries), "a layout")};
    const DescriptorTable table = must(device.create_descriptor_table(layouts[0]), "a table");
    DescriptorUpdate update;
    update.buffer = buffer;
    must(device.update_descriptor_table(table, std::array<DescriptorUpdate, 1>{update}), "update a table");

    ComputePipelineOptions pipeline_options;
    pipeline_options.compute_shader = must(utils::create_shader_from_glsl(device, R"(#version 460
layout(local_size_x = 4) in;
layout(binding = 0) buffer Numbers { uint data[]; } numbers;
layout(push_constant) uniform Push { uint factor; } push;
void main() { numbers.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * push.factor; })",
                                                                          ShaderStage::Compute),
                                           "a compute shader");
    pipeline_options.binding_layouts = layouts;
    const PushConstantRange ranges[] = {{0, 4, ShaderStage::Compute}};
    pipeline_options.push_constant_ranges = ranges;
    const Pipeline pipeline = must(device.create_compute_pipeline(pipeline_options), "a compute pipeline");

    const std::uint32_t factor = 7;
    must(device.execute([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      commands.push_constants(factor);
      commands.dispatch(1);
      BufferBarrier barrier;
      barrier.buffer = buffer;
      const BufferBarrier barriers[] = {barrier};
      commands.barrier(barriers);
      expect(!commands.error(), "no mistake");
    }),
         "compute");
    must(device.read_buffer_into(buffer, writable_bytes_of(numbers)), "read");
    expect(numbers == std::vector<std::uint32_t>{0, 7, 14, 21}, "what the shader wrote");
    std::uint32_t one = 0;
    must(device.write_buffer(buffer, bytes_of(factor), 8), "write one number");
    must(device.read_buffer_into(buffer, writable_bytes_of(one), 8), "read one number");
    expect(one == 7, "one number");

    expect(device.destroy_buffer(buffer) && !device.destroy_buffer(buffer), "destroy a buffer once");
    const auto gone = device.execute([&](Commands &commands) { commands.copy_buffer(buffer, buffer, 4); });
    expect(gone.is_err(), "a buffer that is gone");
  }

  auto test_draw(Device &device) -> void
  {
    GraphicsPipelineOptions options;
    options.vertex_shader = must(utils::create_shader_from_glsl(device, R"(#version 460
void main() { gl_Position = vec4(vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0, 0.0, 1.0); })",
                                                                ShaderStage::Vertex),
                                 "the vertex shader");
    options.fragment_shader = must(utils::create_shader_from_glsl(device, R"(#version 460
layout(location = 0) out vec4 result;
void main() { result = vec4(0, 1, 0, 1); })",
                                                                  ShaderStage::Fragment),
                                   "the fragment shader");
    options.has_depth_test = false;
    options.cull_mode = CullMode::None;
    const Pipeline pipeline = must(device.create_graphics_pipeline(options), "the pipeline");

    for (int i = 0; i < 3; ++i)
    {
      std::optional<Frame> frame = must(device.begin_frame(), "begin a frame");
      if (!frame)
        continue;
      const ColorAttachment colors[1];
      RenderPassOptions pass;
      pass.colors = colors;
      frame->begin_render_pass(pass);
      frame->bind_pipeline(pipeline);
      frame->draw(3);
      frame->end_render_pass();
      expect(frame->index() < device.frame_count(), "the index of the frame");
      if (i > 0) // The first one ends itself.
        must(std::move(*frame).end(), "end a frame");
    }
    const Size size = device.screen_size();
    std::vector<std::uint8_t> picture(static_cast<std::size_t>(size.width) * size.height * 4);
    must(device.read_screen_into(writable_bytes_of(picture)), "read the picture");
    expect(size == Size{SIZE, SIZE} && picture[0] == 0 && picture[1] == 255 && picture[3] == 255, "all green");
  }

  auto test_values(Device &device) -> void
  {
    expect(is_depth_format(device.screen_depth_format()) && !is_depth_format(device.screen_format()), "formats");
    expect(get_format_byte_size(Format::R8G8B8A8Srgb) == 4 && is_compressed_format(Format::Bc5UnormBlock), "sizes");
    expect(get_compressed_format_block_size(Format::Bc5UnormBlock) == 16, "the size of a block");
    expect(mip_level_count_of(800, 600) == 10, "mip levels");
    expect(Buffer{}.is_none(), "an empty id is none");

    const std::array<std::uint8_t, 16> texels{};
    ImageOptions options;
    options.width = options.height = 2;
    options.mip_level_count = 2;
    const Image image = must(device.create_image(options), "an image");
    must(device.upload_image(image, bytes_of(texels), true), "upload with mip maps");
    must(utils::create_image_from_rgba(device, 2, 2, texels), "from RGBA");
    must(utils::create_checkerboard_image(device), "the checkerboard");
    must(device.create_sampler(), "a sampler");
    const auto missing = utils::load_image(device, "there-is-no-such-file.png");
    expect(missing.is_err() && !missing.unwrap_err().describe().empty(), "no such file");
    must(device.resize(SIZE / 2, SIZE), "resize");
    expect(device.screen_size() == Size{SIZE / 2, SIZE}, "the new size");
    device.wait_idle();
  }
} // namespace

auto main() -> int
{
  if (const auto device = Device::create(); device.is_err())
  {
    std::printf("skipped, there is no Vulkan driver: %s\n", device.unwrap_err().describe().c_str());
    return 77;
  }
  DeviceOptions options;
  options.app_name = "IAGHI C++ wrapper";
  options.has_validation = true;
  options.width = SIZE;
  options.height = SIZE;
  {
    Device device = must(Device::create(options), "create a device");
    test_compute(device);
    test_draw(device);
    test_values(device);
  }
  if (failures == 0)
    std::printf("All tests of the C++ wrapper passed\n");
  return failures == 0 ? 0 : 1;
}
