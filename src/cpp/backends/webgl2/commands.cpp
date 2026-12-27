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
    [[nodiscard]] auto list_of(CommandBuffer cmd) -> Vec<std::function<void(WebGL2State &)>> &
    {
      return reinterpret_cast<WebGL2CommandBuffer *>(cmd)->commands;
    }

    auto set_enabled(GLenum what, bool is_enabled) -> void
    {
      if (is_enabled)
        glEnable(what);
      else
        glDisable(what);
    }

    auto set_blending(BlendMode mode) -> void
    {
      set_enabled(GL_BLEND, mode != BlendMode::Opaque);
      glBlendEquation(GL_FUNC_ADD);
      switch (mode)
      {
      case BlendMode::Opaque:
        return;
      case BlendMode::Alpha:
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        return;
      case BlendMode::Premultiplied:
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        return;
      case BlendMode::Additive:
        glBlendFunc(GL_ONE, GL_ONE);
        return;
      case BlendMode::Multiply:
        glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_DST_ALPHA, GL_ZERO);
        return;
      case BlendMode::Modulate:
        glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_SRC_ALPHA);
        return;
      }
    }

    auto use_pipeline(WebGL2State &state, const WebGL2Pipeline &pipeline) -> void
    {
      state.pipeline = &pipeline;
      state.are_attributes_set = false;
      glUseProgram(pipeline.program);
      set_enabled(GL_DEPTH_TEST, pipeline.has_depth_test);
      glDepthMask(pipeline.has_depth_test ? GL_TRUE : GL_FALSE);
      glDepthFunc(GL_LEQUAL);
      set_enabled(GL_CULL_FACE, pipeline.cull_mode != CullMode::None);
      glCullFace(pipeline.cull_mode == CullMode::Front ? GL_FRONT : GL_BACK);
      // Counter-clockwise is clockwise upside down.
      glFrontFace(GL_CW);
      set_blending(pipeline.blend_mode);
    }

    auto bind_texture(u32 unit, GLenum target, GLuint texture, GLuint sampler) -> void
    {
      glActiveTexture(GL_TEXTURE0 + unit);
      glBindTexture(target, texture);
      glBindSampler(unit, sampler);
    }

    auto bind_table(WebGL2State &state, u32 set, const Vec<WebGL2BoundEntry> &entries) -> void
    {
      if (!state.pipeline)
        return;
      const auto find = [&](u32 binding) -> const WebGL2BoundEntry * {
        for (const WebGL2BoundEntry &entry : entries)
        {
          if (entry.binding == binding)
            return &entry;
        }
        return nullptr;
      };
      for (const WebGL2Slot &slot : state.pipeline->slots)
      {
        if (slot.set != set)
          continue;
        const WebGL2BoundEntry *entry = find(slot.binding);
        if (!entry || (!entry->buffer && !entry->image))
        {
          state.stop(fail(Status::InvalidState, "the table for set {} has no binding {}", set, slot.binding));
          continue;
        }
        if (slot.is_block)
        {
          if (entry->offset >= entry->buffer->allocated_size)
          {
            state.stop(fail(Status::InvalidArgument, "an offset is outside of the buffer in binding {}", slot.binding));
            continue;
          }
          const u64 most = entry->buffer->allocated_size - entry->offset;
          const u64 size = entry->range == 0 ? most : std::min<u64>((entry->range + 15) & ~15ULL, most);
          glBindBufferRange(GL_UNIFORM_BUFFER, slot.unit, entry->buffer->handle, static_cast<GLintptr>(entry->offset),
                            static_cast<GLsizeiptr>(size));
        }
        else if (entry->buffer)
        {
          if (entry->buffer->texture == 0 || entry->offset != 0)
          {
            state.stop(
                fail(Status::Unsupported, "binding {} needs a storage buffer from its start on WebGL 2", slot.binding));
            continue;
          }
          bind_texture(slot.unit, GL_TEXTURE_2D, entry->buffer->texture, 0);
          entry->buffer->update_texture();
        }
        else
        {
          GLuint sampler = 0;
          if (slot.sampler_binding.has_value())
          {
            const WebGL2BoundEntry *with = find(*slot.sampler_binding);
            if (!with || !with->sampler)
            {
              state.stop(
                  fail(Status::InvalidState, "the table for set {} has no sampler {}", set, *slot.sampler_binding));
              continue;
            }
            sampler = with->sampler->handle;
          }
          bind_texture(slot.unit, entry->image->target, entry->image->handle, sampler);
        }
      }
    }

    // What begin_rendering() needs later, when the caller's lists are gone.
    struct Pass
    {
      Vec<ColorAttachment> colors{};
      Option<DepthAttachment> depth{};
    };

    [[nodiscard]] auto image_of(Image image) -> const WebGL2Image *
    {
      return reinterpret_cast<const WebGL2Image *>(image);
    }

    auto attach(GLenum place, const WebGL2Image *image, GLuint screen) -> void
    {
      const GLuint texture = image ? image->handle : screen;
      const GLenum target = image ? image->target : GL_TEXTURE_2D;
      if (target == GL_TEXTURE_2D)
        glFramebufferTexture2D(GL_FRAMEBUFFER, place, GL_TEXTURE_2D, texture, 0);
      else if (target == GL_TEXTURE_CUBE_MAP)
        glFramebufferTexture2D(GL_FRAMEBUFFER, place, GL_TEXTURE_CUBE_MAP_POSITIVE_X, texture, 0);
      else
        glFramebufferTextureLayer(GL_FRAMEBUFFER, place, texture, 0, 0);
    }

    [[nodiscard]] auto depth_place_of(const WebGL2Image *image) -> GLenum
    {
      const bool has_stencil =
          image && (image->format == Format::D16UnormS8Uint || image->format == Format::D24UnormS8Uint ||
                    image->format == Format::D32SfloatS8Uint);
      return has_stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
    }

    auto begin_pass(WebGL2State &state, const Pass &pass) -> void
    {
      const bool is_screen = pass.colors.size() == 1 && is_null(pass.colors[0].texture) && pass.depth.has_value() &&
                             is_null(pass.depth->texture);
      state.discarded.clear();
      if (is_screen)
      {
        glBindFramebuffer(GL_FRAMEBUFFER, state.device->screen_framebuffer);
      }
      else
      {
        glGenFramebuffers(1, &state.framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, state.framebuffer);
        Vec<GLenum> places;
        for (usize i = 0; i < pass.colors.size(); ++i)
        {
          places.push_back(static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i));
          attach(places[i], image_of(pass.colors[i].texture), state.device->screen_color);
        }
        if (pass.depth.has_value())
          attach(depth_place_of(image_of(pass.depth->texture)), image_of(pass.depth->texture),
                 state.device->screen_depth);
        glDrawBuffers(static_cast<GLsizei>(places.size()), places.data());
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
          state.stop(fail(Status::Unsupported, "WebGL 2 cannot draw on these images together"));
      }

      glDisable(GL_SCISSOR_TEST);
      glDepthMask(GL_TRUE);
      for (usize i = 0; i < pass.colors.size(); ++i)
      {
        const ColorAttachment &color = pass.colors[i];
        const WebGL2Image *image = image_of(color.texture);
        const auto place = static_cast<GLint>(i);
        if (color.load_op_clear && image && image->format == Format::R32Uint)
        {
          const GLuint number[4] = {static_cast<GLuint>(color.clear_color[0]), 0, 0, 0};
          glClearBufferuiv(GL_COLOR, place, number);
        }
        else if (color.load_op_clear)
        {
          glClearBufferfv(GL_COLOR, place, color.clear_color);
        }
        if (!color.store_op_store)
          state.discarded.push_back(static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i));
      }
      if (pass.depth.has_value())
      {
        if (pass.depth->load_op_clear)
          glClearBufferfv(GL_DEPTH, 0, &pass.depth->clear_depth);
        if (!pass.depth->store_op_store)
          state.discarded.push_back(depth_place_of(image_of(pass.depth->texture)));
      }
      glEnable(GL_SCISSOR_TEST);
    }

    auto end_pass(WebGL2State &state) -> void
    {
      if (!state.discarded.empty())
        glInvalidateFramebuffer(GL_FRAMEBUFFER, static_cast<GLsizei>(state.discarded.size()), state.discarded.data());
      state.discarded.clear();
      glDeleteFramebuffers(1, &state.framebuffer);
      state.framebuffer = 0;
    }

    // Each of the draws in an indirect buffer, which the CPU still knows.
    template<usize COUNT, typename Draw>
    auto draw_from(const WebGL2Buffer &buffer, u64 offset, u32 draw_count, u32 stride, Draw draw) -> void
    {
      for (u32 i = 0; i < draw_count; ++i)
      {
        u32 numbers[COUNT]{};
        std::memcpy(numbers, buffer.bytes.data() + offset + static_cast<u64>(i) * stride, sizeof(numbers));
        draw(numbers);
      }
    }
  } // namespace

  auto WebGL2State::stop(Unexpected<Error> mistake) -> void
  {
    if (!error.has_value())
      error = std::move(mistake).take();
  }

  auto WebGL2State::prepare_draw(i64 vertex, u32 instance) -> bool
  {
    if (!pipeline || error.has_value())
      return false;
    if (are_attributes_set && base_vertex == vertex && first_instance == instance)
      return true;

    u32 enabled = 0;
    for (const WebGL2Attribute &attribute : pipeline->attributes)
    {
      const VertexBuffer &from = vertex_buffers[attribute.binding];
      if (!from.buffer)
      {
        stop(fail(Status::InvalidState, "there is no vertex buffer {}", attribute.binding));
        return false;
      }
      // WebGL 2 cannot start at another vertex or instance, so the buffer does.
      const i64 first = attribute.is_per_instance ? static_cast<i64>(instance) : vertex;
      const i64 offset = static_cast<i64>(from.offset + attribute.offset) + first * attribute.stride;
      if (offset < 0)
      {
        stop(fail(Status::InvalidArgument, "a base vertex of {} is before the start of the vertex buffer", vertex));
        return false;
      }
      glBindBuffer(GL_ARRAY_BUFFER, from.buffer->handle);
      const auto *start = reinterpret_cast<const void *>(static_cast<std::uintptr_t>(offset));
      const auto stride = static_cast<GLsizei>(attribute.stride);
      if (attribute.is_integer)
        glVertexAttribIPointer(attribute.location, attribute.component_count, attribute.type, stride, start);
      else
        glVertexAttribPointer(attribute.location, attribute.component_count, attribute.type,
                              attribute.is_normalized ? GL_TRUE : GL_FALSE, stride, start);
      glVertexAttribDivisor(attribute.location, attribute.is_per_instance ? 1 : 0);
      glEnableVertexAttribArray(attribute.location);
      enabled |= 1u << attribute.location;
    }
    for (u32 location = 0; location < 16; ++location)
    {
      if ((enabled_attributes & ~enabled & (1u << location)) != 0)
        glDisableVertexAttribArray(location);
    }
    enabled_attributes = enabled;
    if (pipeline->first_instance >= 0)
      glUniform1i(pipeline->first_instance, static_cast<GLint>(instance));
    if (pipeline->base_vertex >= 0)
      glUniform1i(pipeline->base_vertex, static_cast<GLint>(vertex));
    base_vertex = vertex;
    first_instance = instance;
    are_attributes_set = true;
    return true;
  }

  auto WebGL2State::draw(u32 vertex_count, u32 instance_count, u32 first_vertex, u32 instance) -> void
  {
    if (prepare_draw(0, instance))
      glDrawArraysInstanced(pipeline->topology, static_cast<GLint>(first_vertex), static_cast<GLsizei>(vertex_count),
                            static_cast<GLsizei>(instance_count));
  }

  auto WebGL2State::draw_indexed(u32 index_count, u32 instance_count, u32 first_index, i32 vertex, u32 instance) -> void
  {
    if (!prepare_draw(vertex, instance))
      return;
    const u64 offset = index_offset + static_cast<u64>(first_index) * (index_type == GL_UNSIGNED_INT ? 4 : 2);
    glDrawElementsInstanced(pipeline->topology, static_cast<GLsizei>(index_count), index_type,
                            reinterpret_cast<const void *>(static_cast<std::uintptr_t>(offset)),
                            static_cast<GLsizei>(instance_count));
  }

  auto WebGL2CommandBuffer::run() -> Result<void>
  {
    // A command may write into a buffer, which unbinds the vertex array.
    WebGL2State state{.device = device};
    glBindVertexArray(device->vertex_array);
    for (GLuint location = 0; location < 16; ++location)
      glDisableVertexAttribArray(location);
    for (const auto &command : commands)
      command(state);
    commands.clear();
    glDeleteFramebuffers(1, &state.framebuffer);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    if (state.error.has_value())
      return fail(std::move(*state.error));
    return device->check("the commands of a frame");
  }

  auto WebGL2Backend::cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset,
                                      u64 dst_offset) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &state) {
      const auto &from = *reinterpret_cast<const WebGL2Buffer *>(src);
      auto &to = *reinterpret_cast<WebGL2Buffer *>(dst);
      const bool is_index = from.target == GL_ELEMENT_ARRAY_BUFFER;
      if (from.handle != 0 && to.handle != 0 && to.bytes.empty() &&
          is_index == (to.target == GL_ELEMENT_ARRAY_BUFFER) && from.handle != to.handle)
      {
        glBindBuffer(GL_COPY_READ_BUFFER, from.handle);
        glBindBuffer(GL_COPY_WRITE_BUFFER, to.handle);
        glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(src_offset),
                            static_cast<GLintptr>(dst_offset), static_cast<GLsizeiptr>(size));
        // An index buffer must not stay in a place for others.
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
        return;
      }
      // Through the CPU, because WebGL keeps index buffers and others apart.
      Vec<u8> bytes;
      bytes.resize(static_cast<usize>(size));
      from.read(src_offset, Span<u8>(bytes.data(), bytes.size()));
      to.write(dst_offset, Span<const u8>(bytes.data(), bytes.size()));
      glBindVertexArray(state.device->vertex_array);
    });
  }

  auto WebGL2Backend::cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                                              Span<const u64> offsets) -> void
  {
    for (u32 i = 0; i < buffers.size(); ++i)
    {
      list_of(cmd).push_back(
          [binding = first_binding + i, buffer = buffers[i], offset = offsets[i]](WebGL2State &state) {
            if (binding >= WEBGL2_MAX_VERTEX_BUFFERS)
            {
              state.stop(fail(Status::LimitExceeded, "WebGL 2 has no vertex buffer {}", binding));
              return;
            }
            state.vertex_buffers[binding] = {reinterpret_cast<const WebGL2Buffer *>(buffer), offset};
            state.are_attributes_set = false;
          });
    }
  }

  auto WebGL2Backend::cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices)
      -> void
  {
    list_of(cmd).push_back([=](WebGL2State &state) {
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, reinterpret_cast<const WebGL2Buffer *>(buffer)->handle);
      state.index_type = use_32_bit_indices ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
      state.index_offset = offset;
    });
  }

  auto WebGL2Backend::cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    list_of(cmd).push_back(
        [=](WebGL2State &state) { use_pipeline(state, *reinterpret_cast<const WebGL2Pipeline *>(pipeline)); });
  }

  auto WebGL2Backend::cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    AU_UNUSED(cmd);
    AU_UNUSED(pipeline);
  }

  auto WebGL2Backend::cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void
  {
    AU_UNUSED(device);
    Pass pass;
    for (const ColorAttachment &color : info.color_attachments)
      pass.colors.push_back(color);
    if (info.depth_attachment)
      pass.depth = *info.depth_attachment;
    list_of(cmd).push_back([pass = std::move(pass)](WebGL2State &state) { begin_pass(state, pass); });
  }

  auto WebGL2Backend::cmd_end_rendering(CommandBuffer cmd) -> void
  {
    list_of(cmd).push_back([](WebGL2State &state) { end_pass(state); });
  }

  auto WebGL2Backend::cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data)
      -> void
  {
    // The device never makes a pipeline with them.
    AU_UNUSED(cmd);
    AU_UNUSED(pipeline);
    AU_UNUSED(offset);
    AU_UNUSED(size);
    AU_UNUSED(data);
  }

  auto WebGL2Backend::cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                            DescriptorTable table) -> void
  {
    cmd_bind_descriptor_table(cmd, set_index, pipeline, table, {});
  }

  auto WebGL2Backend::cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                DescriptorTable table, Span<const u32> offsets) -> void
  {
    AU_UNUSED(pipeline);
    // What is in the table now counts, also if it changes before the frame ends.
    Vec<WebGL2BoundEntry> entries = reinterpret_cast<const WebGL2DescriptorTable *>(table)->entries;
    usize next = 0;
    for (WebGL2BoundEntry &entry : entries)
    {
      if (entry.type == BindingType::DynamicUniformBuffer && next < offsets.size())
        entry.offset += offsets[next++];
    }
    list_of(cmd).push_back(
        [set_index, entries = std::move(entries)](WebGL2State &state) { bind_table(state, set_index, entries); });
  }

  auto WebGL2Backend::cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &) {
      glViewport(static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(w), static_cast<GLsizei>(h));
    });
  }

  auto WebGL2Backend::cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &) { glScissor(x, y, std::max(0, w), std::max(0, h)); });
  }

  auto WebGL2Backend::cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex,
                               u32 first_instance) -> void
  {
    list_of(cmd).push_back(
        [=](WebGL2State &state) { state.draw(vertex_count, instance_count, first_vertex, first_instance); });
  }

  auto WebGL2Backend::cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index,
                                       u32 first_vertex, u32 first_instance) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &state) {
      state.draw_indexed(index_count, instance_count, first_index, static_cast<i32>(first_vertex), first_instance);
    });
  }

  auto WebGL2Backend::cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                        u32 stride) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &state) {
      draw_from<4>(*reinterpret_cast<const WebGL2Buffer *>(indirect_buffer), offset, draw_count, stride,
                   [&](const u32 *n) { state.draw(n[0], n[1], n[2], n[3]); });
    });
  }

  auto WebGL2Backend::cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                                u32 stride) -> void
  {
    list_of(cmd).push_back([=](WebGL2State &state) {
      draw_from<5>(*reinterpret_cast<const WebGL2Buffer *>(indirect_buffer), offset, draw_count, stride,
                   [&](const u32 *n) { state.draw_indexed(n[0], n[1], n[2], static_cast<i32>(n[3]), n[4]); });
    });
  }

  auto WebGL2Backend::cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void
  {
    // There is no pipeline for it.
    AU_UNUSED(cmd);
    AU_UNUSED(group_count_x);
    AU_UNUSED(group_count_y);
    AU_UNUSED(group_count_z);
  }

  auto WebGL2Backend::cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                           Span<const ImageBarrier> image_barriers) -> void
  {
    // OpenGL does this itself.
    AU_UNUSED(cmd);
    AU_UNUSED(buffer_barriers);
    AU_UNUSED(image_barriers);
  }
} // namespace iaghi::backend
