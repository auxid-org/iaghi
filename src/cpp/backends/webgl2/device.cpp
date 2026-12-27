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

// Without a canvas in the page, there still must be one to get WebGL from.
EM_JS_DEPS(iaghi_webgl2, "$specialHTMLTargets");
// clang-format off
EM_JS(void, iaghi_webgl2_make_canvas, (), {
  specialHTMLTargets["!iaghi"] =
      typeof OffscreenCanvas !== "undefined" ? new OffscreenCanvas(1, 1) : document.createElement("canvas");
});
EM_JS(void, iaghi_webgl2_forget_canvas, (), { delete specialHTMLTargets["!iaghi"]; });
// clang-format on

namespace iaghi::backend
{
  using namespace au;

  namespace
  {
    constexpr const char *PRESENT_VERTEX = R"glsl(#version 300 es
void main() {
  gl_Position = vec4(vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0, 0.0, 1.0);
}
)glsl";

    // The canvas has its first row at the bottom, and takes sRGB numbers.
    constexpr const char *PRESENT_FRAGMENT = R"glsl(#version 300 es
precision highp float;
uniform highp sampler2D picture;
uniform int height;
out vec4 color;
void main() {
  vec3 c = texelFetch(picture, ivec2(int(gl_FragCoord.x), height - 1 - int(gl_FragCoord.y)), 0).rgb;
  color = vec4(mix(1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, c * 12.92, lessThanEqual(c, vec3(0.0031308))), 1.0);
}
)glsl";

    auto make_present_program() -> Result<GLuint>
    {
      const GLuint program = glCreateProgram();
      for (const auto &[stage, code] :
           {std::pair{GL_VERTEX_SHADER, PRESENT_VERTEX}, std::pair{GL_FRAGMENT_SHADER, PRESENT_FRAGMENT}})
      {
        const GLuint shader = glCreateShader(stage);
        glShaderSource(shader, 1, &code, nullptr);
        glCompileShader(shader);
        glAttachShader(program, shader);
        glDeleteShader(shader);
      }
      glLinkProgram(program);
      GLint is_linked = 0;
      glGetProgramiv(program, GL_LINK_STATUS, &is_linked);
      if (is_linked)
        return program;
      glDeleteProgram(program);
      return fail("WebGL 2 did not take the shader that shows a picture");
    }
  } // namespace

  auto WebGL2Device::create(const InitInfo &init_info) -> Result<WebGL2Device *>
  {
    auto device = make_box<WebGL2Device>();
    device->has_validation = init_info.validation_enabled != 0;

    if (init_info.surface_creation_callback)
    {
      // On WebGL 2, a surface is the CSS selector of a canvas.
      const auto *selector = static_cast<const char *>(
          init_info.surface_creation_callback(nullptr, init_info.surface_creation_callback_user_data));
      if (!selector || !*selector)
        return fail(Status::InvalidArgument, "the surface must be the selector of a canvas, such as #canvas");
      device->canvas = String(selector);
      device->color_format = Format::R8G8B8A8Srgb;
    }

    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.minorVersion = 0;
    attributes.alpha = false;
    attributes.depth = false;
    attributes.stencil = false;
    attributes.antialias = false;
    attributes.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;

    if (device->canvas.empty())
      iaghi_webgl2_make_canvas();
    device->context =
        emscripten_webgl_create_context(device->canvas.empty() ? "!iaghi" : device->canvas.c_str(), &attributes);
    if (device->canvas.empty())
      iaghi_webgl2_forget_canvas();
    if (device->context <= 0)
      return fail(Status::Unsupported, "the browser gives no WebGL 2 for this canvas");

    device->make_current();
    // Only to draw on images with floats. Such an image cannot be made without it.
    emscripten_webgl_enable_extension(device->context, "EXT_color_buffer_float");
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &device->max_texture_size);
    glGenVertexArrays(1, &device->vertex_array);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    const auto finish = [&]() -> Result<void> {
      device->present_program = AU_TRY(make_present_program());
      device->present_height = glGetUniformLocation(device->present_program, "height");
      return device->resize(init_info.surface_width, init_info.surface_height);
    };
    if (auto finished = finish(); finished.is_err())
    {
      device->destroy();
      return fail(std::move(finished).unwrap_err());
    }
    return device.release();
  }

  auto WebGL2Device::destroy() -> void
  {
    make_current();
    destroy_screen();
    glDeleteProgram(present_program);
    glDeleteVertexArrays(1, &vertex_array);
    emscripten_webgl_destroy_context(context);
    context = 0;
  }

  auto WebGL2Device::make_current() const -> void
  {
    emscripten_webgl_make_context_current(context);
  }

  auto WebGL2Device::is_lost() const -> bool
  {
    return emscripten_is_webgl_context_lost(context);
  }

  auto WebGL2Device::check(const char *what) const -> Result<void>
  {
    if (!has_validation)
      return {};
    const GLenum code = glGetError();
    if (code == GL_NO_ERROR)
      return {};
    // The others are of the same call, or would be taken for a mistake of the next one.
    while (glGetError() != GL_NO_ERROR && !is_lost())
    {
    }
    if (code == GL_OUT_OF_MEMORY)
      return fail(Status::OutOfMemory, "the GPU has no memory for {}", what);
    return fail(Status::InvalidArgument, "WebGL 2 found a mistake ({}) in {}. The browser's console says more",
                static_cast<u32>(code), what);
  }

  auto WebGL2Device::destroy_screen() -> void
  {
    glDeleteFramebuffers(1, &screen_framebuffer);
    glDeleteTextures(1, &screen_color);
    glDeleteTextures(1, &screen_depth);
    screen_framebuffer = screen_color = screen_depth = 0;
  }

  auto WebGL2Device::resize(u32 new_width, u32 new_height) -> Result<void>
  {
    if (std::max(new_width, new_height) > static_cast<u32>(max_texture_size))
      return fail(Status::LimitExceeded, "a screen of {} x {} is larger than {}, the most that WebGL 2 has here",
                  new_width, new_height, max_texture_size);
    destroy_screen();
    width = std::max(1u, new_width);
    height = std::max(1u, new_height);
    if (!canvas.empty())
      emscripten_set_canvas_element_size(canvas.c_str(), static_cast<int>(width), static_cast<int>(height));

    const auto make_target = [&](GLenum format) {
      GLuint texture = 0;
      glGenTextures(1, &texture);
      glBindTexture(GL_TEXTURE_2D, texture);
      glTexStorage2D(GL_TEXTURE_2D, 1, format, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      return texture;
    };
    glActiveTexture(GL_TEXTURE0);
    screen_color = make_target(webgl2_format_of(color_format).internal);
    screen_depth = make_target(GL_DEPTH_COMPONENT32F);
    glGenFramebuffers(1, &screen_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, screen_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, screen_color, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, screen_depth, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      return fail("WebGL 2 cannot draw on a screen of {} x {}", width, height);
    AU_TRY_DISCARD(check("the screen"));
    auxid::get_thread_logger().info("configured WebGL 2 screen ({}x{})", width, height);
    return {};
  }

  auto WebGL2Device::present() -> void
  {
    if (canvas.empty())
      return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glUseProgram(present_program);
    glUniform1i(present_height, static_cast<GLint>(height));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, screen_color);
    glBindSampler(0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }

  auto WebGL2Backend::create_device(const InitInfo &init_info) -> Result<Device>
  {
    AU_TRY_VAR(device, WebGL2Device::create(init_info));
    return to_handle<Device>(device);
  }

  // There is nothing to wait for, so this is done before it returns.
  auto WebGL2Backend::create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete)
      -> void
  {
    on_complete(create_device(init_info));
  }

  auto WebGL2Backend::destroy_device(Device device) -> void
  {
    if (is_null(device))
      return;
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->destroy();
    drop(dev);
  }

  auto WebGL2Backend::resize_swapchain(Device device, u32 width, u32 height) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->make_current();
    return dev->resize(width, height);
  }

  auto WebGL2Backend::get_swapchain_format(Device device) -> Format
  {
    return reinterpret_cast<WebGL2Device *>(device)->color_format;
  }

  auto WebGL2Backend::get_swapchain_depth_format(Device device) -> Format
  {
    AU_UNUSED(device);
    return Format::D32Sfloat;
  }

  auto WebGL2Backend::get_swapchain_extent(Device device, u32 &width, u32 &height) -> void
  {
    width = reinterpret_cast<WebGL2Device *>(device)->width;
    height = reinterpret_cast<WebGL2Device *>(device)->height;
  }

  // OpenGL keeps what an older frame still reads, so nothing needs a copy for each frame.
  auto WebGL2Backend::get_swapchain_image_count(Device device) -> u32
  {
    AU_UNUSED(device);
    return 1;
  }

  auto WebGL2Backend::get_active_frame_index(Device device) -> u32
  {
    AU_UNUSED(device);
    return 0;
  }

  auto WebGL2Backend::begin_frame(Device device) -> Result<CommandBuffer>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    if (dev->is_lost())
      return fail(Status::InvalidState, "the browser took WebGL away. Make a new device");
    dev->frame.device = dev;
    dev->frame.commands.clear();
    return to_handle<CommandBuffer>(&dev->frame);
  }

  auto WebGL2Backend::end_frame(Device device) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->make_current();
    AU_TRY_DISCARD(dev->frame.run());
    dev->present();
    return dev->check("showing a frame");
  }

  auto WebGL2Backend::copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    if (out_data.size() < static_cast<u64>(dev->width) * dev->height * 4)
      return fail(Status::InvalidArgument, "Output buffer is too small for backbuffer copy");
    dev->make_current();
    glBindFramebuffer(GL_FRAMEBUFFER, dev->screen_framebuffer);
    glReadPixels(0, 0, static_cast<GLsizei>(dev->width), static_cast<GLsizei>(dev->height), GL_RGBA, GL_UNSIGNED_BYTE,
                 out_data.data());
    return dev->check("reading the screen");
  }

  auto WebGL2Backend::wait_idle(Device device) -> void
  {
    // Destroying something that the GPU still uses is fine on WebGL.
    AU_UNUSED(device);
  }

  auto WebGL2Backend::execute_single_time_commands(Device device,
                                                   const std::function<void(CommandBuffer)> &commands_callback)
      -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    WebGL2CommandBuffer recording{.device = dev};
    commands_callback(to_handle<CommandBuffer>(&recording));
    dev->make_current();
    return recording.run();
  }
} // namespace iaghi::backend
