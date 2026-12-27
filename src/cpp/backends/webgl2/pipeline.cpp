// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <algorithm>
#include <cstring>
#include <functional>
#include <utility>

// The extensions need the types of the first.
#include <GLES3/gl3.h>

#include <GLES2/gl2ext.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <webgl/webgl2.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

module iaghi.webgl2;

import auxid;
import iaghi.types;
import iaghi.backend;

AU_PROFILE(trusted, "it calls the C functions of WebGL, and only Device and Commands use it, which check first");

namespace iaghi::backend
{
  using namespace au;

  namespace
  {
    // Before the code of every shader. README.md says how the names of its resources must look.
    constexpr StringView PRELUDE = R"glsl(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp usampler2D;
layout(std140) uniform;
uvec4 iaghi_load(usampler2D data, uint index) {
  return texelFetch(data, ivec2(index & 1023u, index >> 10u), 0);
}
)glsl";

    // The same numbers as WGSL's. OpenGL's own do not count from the first instance and base vertex.
    constexpr StringView VERTEX_PRELUDE = R"glsl(uniform highp int iaghi_first_instance;
uniform highp int iaghi_base_vertex;
#define iaghi_instance_index uint(gl_InstanceID + iaghi_first_instance)
#define iaghi_vertex_index uint(gl_VertexID + iaghi_base_vertex)
#define main iaghi_main
#line 1
)glsl";

    // From WebGPU's clip space to one that is upside down, with depths from -1 to 1.
    constexpr StringView VERTEX_END = R"glsl(
#undef main
void main() {
  gl_PointSize = 1.0;
  iaghi_main();
  gl_Position.y = -gl_Position.y;
  gl_Position.z = 2.0 * gl_Position.z - gl_Position.w;
}
)glsl";

    static_assert(WEBGL2_STORAGE_WIDTH == 1024, "iaghi_load() has this number");

    [[nodiscard]] auto to_attribute(const VertexAttribute &attribute, const VertexBinding &binding)
        -> Result<WebGL2Attribute>
    {
      WebGL2Attribute made{
          .location = attribute.location,
          .binding = attribute.binding,
          .stride = binding.stride,
          .offset = attribute.offset,
          .is_per_instance = binding.input_rate == InputRate::Instance,
      };
      switch (attribute.format)
      {
      case Format::R32Uint:
        made.component_count = 1;
        made.type = GL_UNSIGNED_INT;
        made.is_integer = true;
        return made;
      case Format::R32Float:
        made.component_count = 1;
        return made;
      case Format::R32G32Float:
        made.component_count = 2;
        return made;
      case Format::R32G32B32Float:
        made.component_count = 3;
        return made;
      case Format::R32G32B32A32Float:
        made.component_count = 4;
        return made;
      case Format::R8G8B8A8Unorm:
        made.component_count = 4;
        made.type = GL_UNSIGNED_BYTE;
        made.is_normalized = true;
        return made;
      default:
        return fail(Status::Unsupported, "Unsupported vertex attribute format for WebGL 2");
      }
    }

    [[nodiscard]] auto topology_of(PrimitiveType type) -> GLenum
    {
      switch (type)
      {
      case PrimitiveType::PointList:
        return GL_POINTS;
      case PrimitiveType::LineList:
        return GL_LINES;
      case PrimitiveType::LineStrip:
        return GL_LINE_STRIP;
      case PrimitiveType::TriangleList:
        return GL_TRIANGLES;
      case PrimitiveType::TriangleStrip:
        return GL_TRIANGLE_STRIP;
      }
      return GL_TRIANGLES;
    }

    // Gives each resource that the program uses a place, and remembers which one is there.
    auto find_slots(WebGL2Pipeline &pipeline, Span<const BindingLayout> layouts) -> Result<void>
    {
      const GLuint program = pipeline.program;
      u32 block_count = 0;
      u32 texture_count = 0;
      glUseProgram(program);
      const auto add_texture = [&](const String &name, u32 set, u32 binding, Option<u32> sampler) {
        const GLint location = glGetUniformLocation(program, name.c_str());
        if (location < 0)
          return;
        glUniform1i(location, static_cast<GLint>(texture_count));
        pipeline.slots.push_back({.set = set, .binding = binding, .sampler_binding = sampler, .unit = texture_count++});
      };
      for (u32 set = 0; set < layouts.size(); ++set)
      {
        const auto &entries = reinterpret_cast<const WebGL2BindingLayout *>(layouts[set])->entries;
        for (const BindingLayoutEntry &entry : entries)
        {
          switch (entry.type)
          {
          case BindingType::UniformBuffer:
          case BindingType::DynamicUniformBuffer: {
            const String name = String::format("u_{}_{}", set, entry.binding);
            const GLuint index = glGetUniformBlockIndex(program, name.c_str());
            if (index == GL_INVALID_INDEX)
              break;
            glUniformBlockBinding(program, index, block_count);
            pipeline.slots.push_back({.set = set, .binding = entry.binding, .is_block = true, .unit = block_count++});
            break;
          }
          case BindingType::StorageBuffer:
            add_texture(String::format("b_{}_{}", set, entry.binding), set, entry.binding, {});
            break;
          case BindingType::SampledImage:
            add_texture(String::format("t_{}_{}", set, entry.binding), set, entry.binding, {});
            for (const BindingLayoutEntry &sampler : entries)
            {
              if (sampler.type == BindingType::Sampler)
                add_texture(String::format("t_{}_{}_s{}", set, entry.binding, sampler.binding), set, entry.binding,
                            sampler.binding);
            }
            break;
          case BindingType::CombinedImageSampler:
            add_texture(String::format("t_{}_{}", set, entry.binding), set, entry.binding, entry.binding);
            break;
          case BindingType::Sampler:
          case BindingType::StorageImage:
          case BindingType::DynamicStorageBuffer:
            break;
          }
        }
      }

      // A name that no layout has would silently read zeros.
      GLint used_block_count = 0;
      glGetProgramiv(program, GL_ACTIVE_UNIFORM_BLOCKS, &used_block_count);
      if (static_cast<u32>(used_block_count) != block_count)
        return fail(Status::InvalidArgument,
                    "the shaders have {} uniform blocks, and the layouts know {} of them. The "
                    "block of set 0 and binding 1 must be called u_0_1",
                    used_block_count, block_count);
      GLint uniform_count = 0;
      glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &uniform_count);
      for (GLuint i = 0; i < static_cast<GLuint>(uniform_count); ++i)
      {
        GLint block = -1;
        glGetActiveUniformsiv(program, 1, &i, GL_UNIFORM_BLOCK_INDEX, &block);
        if (block >= 0)
          continue;
        char name[128]{};
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(program, i, sizeof(name), nullptr, &size, &type, name);
        const StringView found(name);
        const auto is_known = [&](const WebGL2Slot &slot) {
          if (slot.is_block)
            return false;
          const String plain = String::format("{}_{}", slot.set, slot.binding);
          return found == StringView(String::format("t_{}", plain)) ||
                 found == StringView(String::format("b_{}", plain)) ||
                 (slot.sampler_binding.has_value() &&
                  found == StringView(String::format("t_{}_s{}", plain, *slot.sampler_binding)));
        };
        if (found != "iaghi_first_instance" && found != "iaghi_base_vertex" &&
            std::none_of(pipeline.slots.begin(), pipeline.slots.end(), is_known))
          return fail(Status::InvalidArgument, "no layout has the uniform {} of a shader", found);
      }

      GLint texture_limit = 0;
      glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &texture_limit);
      if (texture_count > static_cast<u32>(texture_limit))
        return fail(Status::LimitExceeded, "the shaders use {} textures and storage buffers, and WebGL 2 has {} places",
                    texture_count, texture_limit);
      return {};
    }

    auto fill_pipeline(WebGL2Pipeline &pipeline, const GraphicsPipelineDesc &desc) -> Result<void>
    {
      for (const VertexAttribute &attribute : desc.vertex_attributes)
      {
        const auto binding =
            std::find_if(desc.vertex_bindings.begin(), desc.vertex_bindings.end(),
                         [&](const VertexBinding &there) { return there.binding == attribute.binding; });
        if (binding == desc.vertex_bindings.end() || attribute.binding >= WEBGL2_MAX_VERTEX_BUFFERS)
          return fail(Status::InvalidArgument, "vertex attribute {} has no vertex binding {}", attribute.location,
                      attribute.binding);
        // WebGL 2 promises 16 of them.
        if (attribute.location >= 16)
          return fail(Status::LimitExceeded, "WebGL 2 has no vertex attribute {}", attribute.location);
        pipeline.attributes.push_back(AU_TRY(to_attribute(attribute, *binding)));
      }

      const auto *vertex = reinterpret_cast<const WebGL2Shader *>(desc.vertex_shader);
      const auto *fragment = reinterpret_cast<const WebGL2Shader *>(desc.fragment_shader);
      glAttachShader(pipeline.program, vertex->handle);
      glAttachShader(pipeline.program, fragment->handle);
      glLinkProgram(pipeline.program);
      GLint is_linked = 0;
      glGetProgramiv(pipeline.program, GL_LINK_STATUS, &is_linked);
      if (!is_linked)
      {
        char log[1024]{};
        glGetProgramInfoLog(pipeline.program, sizeof(log), nullptr, log);
        return fail(Status::InvalidArgument, "the shaders do not fit together: {}", StringView(log));
      }
      pipeline.first_instance = glGetUniformLocation(pipeline.program, "iaghi_first_instance");
      pipeline.base_vertex = glGetUniformLocation(pipeline.program, "iaghi_base_vertex");
      return find_slots(pipeline, desc.binding_layouts);
    }
  } // namespace

  auto WebGL2Backend::create_binding_layouts(Device device, Span<const Span<const BindingLayoutEntry>> entry_sets,
                                             Span<BindingLayout *const> out_layouts) -> Result<void>
  {
    for (const Span<const BindingLayoutEntry> entries : entry_sets)
    {
      for (const BindingLayoutEntry &entry : entries)
      {
        if (entry.is_bindless || entry.count != 1)
          return fail(Status::Unsupported, "WebGL 2 has no arrays of resources (binding {})", entry.binding);
        if (entry.type == BindingType::StorageImage || entry.type == BindingType::DynamicStorageBuffer)
          return fail(Status::Unsupported,
                      "WebGL 2 has no storage images, and no dynamic offsets for storage buffers "
                      "(binding {})",
                      entry.binding);
        if (entry.type == BindingType::StorageBuffer && !entry.is_read_only)
          return fail(Status::Unsupported,
                      "on WebGL 2, shaders can only read a storage buffer. Set is_read_only for "
                      "binding {}",
                      entry.binding);
        if ((entry.stages & ShaderStage::Compute) != ShaderStage{})
          return fail(Status::Unsupported, "WebGL 2 has no compute shaders (binding {})", entry.binding);
      }
    }
    AU_UNUSED(device);
    for (usize i = 0; i < entry_sets.size(); ++i)
    {
      WebGL2BindingLayout layout;
      layout.entries.reserve(entry_sets[i].size());
      for (const BindingLayoutEntry &entry : entry_sets[i])
        layout.entries.push_back(entry);
      std::sort(layout.entries.begin(), layout.entries.end(),
                [](const BindingLayoutEntry &a, const BindingLayoutEntry &b) { return a.binding < b.binding; });
      *out_layouts[i] = to_handle<BindingLayout>(keep(std::move(layout)));
    }
    return {};
  }

  auto WebGL2Backend::destroy_binding_layouts(Device device, Span<const BindingLayout> layouts) -> void
  {
    AU_UNUSED(device);
    for (const BindingLayout layout : layouts)
    {
      if (!is_null(layout))
        drop(reinterpret_cast<WebGL2BindingLayout *>(layout));
    }
  }

  auto WebGL2Backend::create_descriptor_tables(Device device, bool is_frame_bound, BindingLayout layout,
                                               Span<DescriptorTable *const> out_tables) -> Result<void>
  {
    AU_UNUSED(device);
    AU_UNUSED(is_frame_bound);
    for (DescriptorTable *const out : out_tables)
    {
      WebGL2DescriptorTable table;
      for (const BindingLayoutEntry &entry : reinterpret_cast<const WebGL2BindingLayout *>(layout)->entries)
        table.entries.push_back({.binding = entry.binding, .type = entry.type});
      *out = to_handle<DescriptorTable>(keep(std::move(table)));
    }
    return {};
  }

  auto WebGL2Backend::destroy_descriptor_table(Device device, DescriptorTable table) -> void
  {
    AU_UNUSED(device);
    if (!is_null(table))
      drop(reinterpret_cast<WebGL2DescriptorTable *>(table));
  }

  auto WebGL2Backend::update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void
  {
    AU_UNUSED(device);
    for (const DescriptorUpdate &update : updates)
    {
      for (WebGL2BoundEntry &entry : reinterpret_cast<WebGL2DescriptorTable *>(update.table)->entries)
      {
        if (entry.binding != update.binding)
          continue;
        entry.buffer = reinterpret_cast<WebGL2Buffer *>(update.buffer);
        entry.offset = update.buffer_offset;
        entry.range = update.buffer_range;
        entry.image = reinterpret_cast<const WebGL2Image *>(update.image);
        entry.sampler = reinterpret_cast<const WebGL2Sampler *>(update.sampler);
      }
    }
  }

  auto WebGL2Backend::create_shader(Device device, const void *spirv_code, usize size, ShaderStage stage)
      -> Result<Shader>
  {
    AU_UNUSED(device);
    AU_UNUSED(spirv_code);
    AU_UNUSED(size);
    AU_UNUSED(stage);
    return fail(Status::Unsupported, "WebGL 2 takes no SPIR-V. Use create_shader_from_glsl_es()");
  }

  auto WebGL2Backend::create_shader_from_wgsl(Device device, StringView wgsl_code, ShaderStage stage,
                                              const char *entry_point) -> Result<Shader>
  {
    AU_UNUSED(device);
    AU_UNUSED(wgsl_code);
    AU_UNUSED(stage);
    AU_UNUSED(entry_point);
    return fail(Status::Unsupported, "WebGL 2 takes no WGSL. Use create_shader_from_glsl_es()");
  }

  auto WebGL2Backend::create_shader_from_glsl_es(Device device, StringView code, ShaderStage stage) -> Result<Shader>
  {
    if (stage != ShaderStage::Vertex && stage != ShaderStage::Fragment)
      return fail(Status::Unsupported, "WebGL 2 has only vertex and fragment shaders");
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    const bool is_vertex = stage == ShaderStage::Vertex;
    const StringView parts[] = {PRELUDE, is_vertex ? VERTEX_PRELUDE : StringView("#line 1\n"), code,
                                is_vertex ? VERTEX_END : StringView("\n")};
    const char *texts[4]{};
    GLint sizes[4]{};
    for (usize i = 0; i < 4; ++i)
    {
      texts[i] = parts[i].data();
      sizes[i] = static_cast<GLint>(parts[i].size());
    }
    const GLuint handle = glCreateShader(is_vertex ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
    glShaderSource(handle, 4, texts, sizes);
    glCompileShader(handle);
    GLint is_compiled = 0;
    glGetShaderiv(handle, GL_COMPILE_STATUS, &is_compiled);
    if (!is_compiled)
    {
      char log[1024]{};
      glGetShaderInfoLog(handle, sizeof(log), nullptr, log);
      glDeleteShader(handle);
      return fail(Status::InvalidArgument, "a shader has a mistake: {}", StringView(log));
    }
    return to_handle<Shader>(keep(WebGL2Shader{handle, stage}));
  }

  auto WebGL2Backend::destroy_shaders(Device device, Span<const Shader> shaders) -> void
  {
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    for (const Shader handle : shaders)
    {
      if (is_null(handle))
        continue;
      auto *shader = reinterpret_cast<WebGL2Shader *>(handle);
      glDeleteShader(shader->handle);
      drop(shader);
    }
  }

  auto WebGL2Backend::create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>
  {
    if (desc.polygon_mode != PolygonMode::Fill)
      return fail(Status::Unsupported, "WebGL 2 only has PolygonMode::Fill");
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->make_current();
    WebGL2Pipeline pipeline{
        .program = glCreateProgram(),
        .topology = topology_of(desc.primitive_type),
        .cull_mode = desc.cull_mode,
        .blend_mode = desc.blend_mode,
        .has_depth_test = desc.enable_depth_test,
    };
    auto filled = fill_pipeline(pipeline, desc);
    if (filled.is_ok())
      filled = dev->check("making a pipeline");
    if (filled.is_err())
    {
      glDeleteProgram(pipeline.program);
      return fail(std::move(filled).unwrap_err());
    }
    return to_handle<Pipeline>(keep(std::move(pipeline)));
  }

  auto WebGL2Backend::create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>
  {
    AU_UNUSED(device);
    AU_UNUSED(desc);
    return fail(Status::Unsupported, "WebGL 2 has no compute shaders");
  }

  auto WebGL2Backend::destroy_pipeline(Device device, Pipeline pipeline) -> void
  {
    if (is_null(pipeline))
      return;
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    auto *made = reinterpret_cast<WebGL2Pipeline *>(pipeline);
    glDeleteProgram(made->program);
    drop(made);
  }
} // namespace iaghi::backend
