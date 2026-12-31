/*
 * IAGHI: IA Graphics Hardware Interface
 *
 * Copyright (C) 2026 I-A-S (ias@iasoft.dev)
 * Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
 *
 * This source code is licensed under the Apache License, Version 2.0.
 * A copy of this license is included in the LICENSE file at the root of this project,
 * and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.
 */

/* Uses the functions of iaghi.h, right and wrong. Draws off-screen, so it needs a Vulkan driver but no window. */

#include <iaghi/iaghi.h>

#include <stdio.h>
#include <string.h>

#define SIZE 64

static int failures = 0;

static void expect(bool ok, const char *what)
{
  if (!ok)
  {
    printf("FAILED: %s\n", what);
    ++failures;
  }
}

/* A call that must work. Prints the text of the error, and frees it. */
static bool works(IaghiStatus status, IaghiError **error, const char *what)
{
  if (status == IAGHI_STATUS_OK && *error == NULL)
    return true;
  printf("FAILED: %s: %s: %s\n", what, iaghi_status_name(status), iaghi_error_get_message(*error).data);
  iaghi_error_destroy(*error);
  *error = NULL;
  ++failures;
  return false;
}

/* A call that must fail with a text. Takes the address of the error, because a compiler may read the arguments before
 * the call that sets it. */
static void fails(IaghiStatus status, IaghiError **error, const char *what)
{
  const IaghiText text = iaghi_error_get_message(*error);
  expect(status != IAGHI_STATUS_OK && iaghi_error_get_status(*error) == status, what);
  expect(text.size > 0 && text.size == strlen(text.data), what);
  iaghi_error_destroy(*error);
  *error = NULL;
}

static const char *const DOUBLE_NUMBERS =
    "#version 460\n"
    "layout(local_size_x = 4) in;\n"
    "layout(binding = 0) buffer Numbers { uint data[]; } numbers;\n"
    "layout(push_constant) uniform Push { uint factor; } push;\n"
    "void main() { numbers.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * push.factor; }\n";

static const char *const VERTEX =
    "#version 460\n"
    "layout(location = 0) in vec2 position;\n"
    "layout(location = 0) out vec2 uv;\n"
    "void main() { uv = position * 0.5 + 0.5; gl_Position = vec4(position, 0.0, 1.0); }\n";

static const char *const FRAGMENT = "#version 460\n"
                                    "layout(location = 0) in vec2 uv;\n"
                                    "layout(location = 0) out vec4 result;\n"
                                    "layout(binding = 0) uniform sampler2D picture;\n"
                                    "void main() { result = texture(picture, uv); }\n";

typedef struct Compute
{
  IaghiPipeline pipeline;
  IaghiDescriptorTable table;
  IaghiBuffer buffer;
  uint32_t factor;
} Compute;

static void record_compute(IaghiCommands *commands, void *user_data)
{
  const Compute *compute = (const Compute *) user_data;
  IaghiBufferBarrier barrier = iaghi_buffer_barrier_init();
  barrier.buffer = compute->buffer;
  iaghi_commands_bind_pipeline(commands, compute->pipeline);
  iaghi_commands_bind_descriptor_table(commands, 0, compute->table, NULL, 0);
  iaghi_commands_push_constants(commands, &compute->factor, sizeof(compute->factor), 0);
  iaghi_commands_dispatch(commands, 1, 1, 1);
  iaghi_commands_barrier(commands, &barrier, 1, NULL, 0);
}

typedef struct Copy
{
  IaghiBuffer from;
  IaghiBuffer to;
} Copy;

static void record_copy(IaghiCommands *commands, void *user_data)
{
  const Copy *copy = (const Copy *) user_data;
  iaghi_commands_copy_buffer(commands, copy->from, copy->to, 8, 0, 8);
}

static void record_wrong_barrier(IaghiCommands *commands, void *user_data)
{
  IaghiBufferBarrier barrier = iaghi_buffer_barrier_init();
  IaghiError *error = NULL;
  barrier.buffer = ((const Copy *) user_data)->from;
  barrier.after = 77;
  iaghi_commands_barrier(commands, &barrier, 1, NULL, 0);
  fails(iaghi_commands_check(commands, &error), &error, "a barrier to an unknown state");
}

static void test_compute(IaghiDevice *device)
{
  IaghiBufferOptions options = iaghi_buffer_options_init();
  IaghiBindingLayoutEntry entry = iaghi_binding_layout_entry_init();
  IaghiPushConstantRange range = {0, sizeof(uint32_t), IAGHI_SHADER_STAGE_COMPUTE};
  IaghiComputePipelineOptions pipeline = iaghi_compute_pipeline_options_init();
  IaghiDescriptorUpdate update;
  IaghiBindingLayout layout;
  IaghiShader shader;
  Compute compute;
  Copy copy;
  const uint32_t start[4] = {9, 9, 9, 9};
  uint32_t numbers[4] = {0, 0, 0, 0};
  const uint32_t one = 5;
  IaghiError *error = NULL;

  memset(&update, 0, sizeof(update));
  compute.factor = 3;
  options.size = sizeof(start);
  options.usage = IAGHI_BUFFER_USAGE_STATIC_STORAGE | IAGHI_BUFFER_USAGE_TRANSFER_SRC;
  options.is_cpu_visible = true;
  options.data = start;
  options.data_size = sizeof(start);
  options.name = "numbers";
  if (!works(iaghi_device_create_buffer(device, &options, &compute.buffer, &error), &error, "create a buffer"))
    return;
  expect(compute.buffer.value != 0, "a buffer has a number");
  works(iaghi_device_read_buffer(device, compute.buffer, numbers, sizeof(numbers), 0, &error), &error, "read");
  expect(numbers[0] == 9 && numbers[3] == 9, "what the buffer started with");

  entry.stages = IAGHI_SHADER_STAGE_COMPUTE;
  entry.type = IAGHI_BINDING_TYPE_STORAGE_BUFFER;
  works(iaghi_device_create_binding_layout(device, &entry, 1, &layout, &error), &error, "create a layout");
  works(iaghi_device_create_descriptor_table(device, layout, false, &compute.table, &error), &error, "create a table");
  update.buffer = compute.buffer;
  works(iaghi_device_update_descriptor_table(device, compute.table, &update, 1, &error), &error, "update a table");
  if (!works(iaghi_utils_create_shader_from_glsl(device, DOUBLE_NUMBERS, IAGHI_SHADER_STAGE_COMPUTE, &shader, &error),
             &error, "compile a compute shader"))
    return;
  pipeline.compute_shader = shader;
  pipeline.binding_layouts = &layout;
  pipeline.binding_layout_count = 1;
  pipeline.push_constant_ranges = &range;
  pipeline.push_constant_range_count = 1;
  works(iaghi_device_create_compute_pipeline(device, &pipeline, &compute.pipeline, &error), &error, "a pipeline");
  expect(iaghi_device_destroy_shader(device, shader), "destroy a shader");
  expect(!iaghi_device_destroy_shader(device, shader), "it was gone already");

  works(iaghi_device_execute(device, record_compute, &compute, &error), &error, "compute");
  works(iaghi_device_read_buffer(device, compute.buffer, numbers, sizeof(numbers), 0, &error), &error, "read");
  expect(numbers[0] == 0 && numbers[1] == 3 && numbers[2] == 6 && numbers[3] == 9, "what the shader wrote");

  works(iaghi_device_write_buffer(device, compute.buffer, &one, sizeof(one), 4, &error), &error, "write");
  options.usage = IAGHI_BUFFER_USAGE_TRANSFER_DST;
  works(iaghi_device_create_buffer(device, &options, &copy.to, &error), &error, "create another buffer");
  copy.from = compute.buffer;
  works(iaghi_device_execute(device, record_copy, &copy, &error), &error, "copy");
  works(iaghi_device_read_buffer(device, copy.to, numbers, sizeof(numbers), 0, &error), &error, "read the copy");
  expect(numbers[0] == 9 && numbers[1] == 9 && numbers[2] == 0 && numbers[3] == 5, "what was copied");
  fails(iaghi_device_execute(device, record_wrong_barrier, &copy, &error), &error, "the first mistake comes back");

  expect(iaghi_device_destroy_pipeline(device, compute.pipeline), "destroy a pipeline");
  expect(iaghi_device_destroy_descriptor_table(device, compute.table), "destroy a table");
  expect(iaghi_device_destroy_binding_layout(device, layout), "destroy a layout");
  expect(iaghi_device_destroy_buffer(device, copy.to), "destroy a buffer");
  fails(iaghi_device_read_buffer(device, copy.to, numbers, 4, 0, &error), &error, "a buffer that is gone");
}

static void test_draw(IaghiDevice *device)
{
  static const float corners[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
  static const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
  static const uint8_t texels[4] = {0, 0, 255, 255}; /* blue */
  static uint8_t picture[SIZE * SIZE * 4];
  const IaghiVertexBinding binding = {0, 2 * sizeof(float), IAGHI_INPUT_RATE_VERTEX};
  const IaghiVertexAttribute attribute = {0, 0, IAGHI_FORMAT_R32G32_FLOAT, 0};
  IaghiBufferOptions buffer = iaghi_buffer_options_init();
  IaghiImageOptions image_options = iaghi_image_options_init();
  IaghiSamplerOptions sampler_options = iaghi_sampler_options_init();
  IaghiBindingLayoutEntry entry = iaghi_binding_layout_entry_init();
  IaghiGraphicsPipelineOptions pipeline_options = iaghi_graphics_pipeline_options_init();
  IaghiRenderPassOptions pass = iaghi_render_pass_options_init();
  IaghiColorAttachment color = iaghi_color_attachment_init();
  IaghiDepthAttachment depth = iaghi_depth_attachment_init();
  IaghiDescriptorUpdate update;
  IaghiBuffer vertices, elements;
  IaghiImage image, checkerboard, rgba;
  IaghiSampler sampler;
  IaghiShader vertex, fragment;
  IaghiBindingLayout layout;
  IaghiDescriptorTable table;
  IaghiPipeline pipeline;
  IaghiFrame *frame = NULL;
  IaghiCommands *commands;
  IaghiError *error = NULL;

  memset(&update, 0, sizeof(update));
  buffer.is_cpu_visible = true;
  buffer.size = buffer.data_size = sizeof(corners);
  buffer.data = corners;
  works(iaghi_device_create_buffer(device, &buffer, &vertices, &error), &error, "the vertices");
  buffer.usage = IAGHI_BUFFER_USAGE_INDEX;
  buffer.size = buffer.data_size = sizeof(indices);
  buffer.data = indices;
  works(iaghi_device_create_buffer(device, &buffer, &elements, &error), &error, "the indices");

  works(iaghi_device_create_image(device, &image_options, &image, &error), &error, "create an image");
  works(iaghi_device_upload_image(device, image, texels, sizeof(texels), false, &error), &error, "upload an image");
  sampler_options.is_linear = false;
  works(iaghi_device_create_sampler(device, &sampler_options, &sampler, &error), &error, "create a sampler");
  works(iaghi_utils_create_checkerboard_image(device, &checkerboard, &error), &error, "the checkerboard");
  works(iaghi_utils_create_image_from_rgba(device, 1, 1, texels, 4, NULL, &rgba, &error), &error, "from RGBA");

  entry.type = IAGHI_BINDING_TYPE_COMBINED_IMAGE_SAMPLER;
  works(iaghi_device_create_binding_layout(device, &entry, 1, &layout, &error), &error, "the layout");
  works(iaghi_device_create_descriptor_table(device, layout, false, &table, &error), &error, "the table");
  update.image = image;
  update.sampler = sampler;
  works(iaghi_device_update_descriptor_table(device, table, &update, 1, &error), &error, "the image in the table");

  works(iaghi_utils_create_shader_from_glsl(device, VERTEX, IAGHI_SHADER_STAGE_VERTEX, &vertex, &error), &error,
        "the vertex shader");
  works(iaghi_utils_create_shader_from_glsl(device, FRAGMENT, IAGHI_SHADER_STAGE_FRAGMENT, &fragment, &error), &error,
        "the fragment shader");
  pipeline_options.vertex_shader = vertex;
  pipeline_options.fragment_shader = fragment;
  pipeline_options.cull_mode = IAGHI_CULL_MODE_NONE;
  pipeline_options.binding_layouts = &layout;
  pipeline_options.binding_layout_count = 1;
  pipeline_options.vertex_bindings = &binding;
  pipeline_options.vertex_binding_count = 1;
  pipeline_options.vertex_attributes = &attribute;
  pipeline_options.vertex_attribute_count = 1;
  if (!works(iaghi_device_create_graphics_pipeline(device, &pipeline_options, &pipeline, &error), &error,
             "the pipeline"))
    return;

  if (!works(iaghi_device_begin_frame(device, &frame, &error), &error, "begin a frame") || frame == NULL)
    return;
  expect(iaghi_frame_get_index(frame) < iaghi_device_get_frame_count(device), "the index of the frame");
  commands = iaghi_frame_get_commands(frame);
  color.clear_color[0] = 1; /* red */
  pass.colors = &color;
  pass.color_count = 1;
  pass.depth = &depth;
  iaghi_commands_begin_render_pass(commands, &pass);
  iaghi_commands_bind_pipeline(commands, pipeline);
  iaghi_commands_bind_descriptor_table(commands, 0, table, NULL, 0);
  iaghi_commands_bind_vertex_buffer(commands, 0, vertices, 0);
  iaghi_commands_bind_index_buffer(commands, elements, IAGHI_INDEX_TYPE_U16, 0);
  iaghi_commands_set_viewport(commands, 0, 0, SIZE, SIZE);
  iaghi_commands_set_scissor(commands, 0, 0, SIZE / 2, SIZE);
  iaghi_commands_draw_indexed(commands, 6, 1, 0, 0, 0);
  iaghi_commands_end_render_pass(commands);
  works(iaghi_commands_check(commands, &error), &error, "no mistake so far");
  works(iaghi_frame_end(frame, &error), &error, "end a frame");

  works(iaghi_device_read_screen(device, picture, sizeof(picture), &error), &error, "read the picture");
  expect(picture[0] == 0 && picture[2] == 255, "the left half has the image");
  expect(picture[(SIZE - 1) * 4] == 255 && picture[(SIZE - 1) * 4 + 2] == 0, "the right half is empty");
  fails(iaghi_device_read_screen(device, picture, 4, &error), &error, "too little room for the picture");

  /* A mistake in a frame, and a frame that nobody wanted. */
  if (works(iaghi_device_begin_frame(device, &frame, &error), &error, "begin another frame") && frame != NULL)
  {
    commands = iaghi_frame_get_commands(frame);
    iaghi_commands_begin_render_pass(commands, &pass);
    iaghi_commands_bind_index_buffer(commands, elements, 5, 0);
    iaghi_commands_draw(commands, 3, 1, 0, 0);
    fails(iaghi_frame_end(frame, &error), &error, "an unknown index type");
  }
  works(iaghi_device_resize(device, SIZE * 2, SIZE, &error), &error, "resize");
  expect(iaghi_device_get_screen_size(device).width == SIZE * 2, "the new size");
  iaghi_device_wait_idle(device);
  expect(iaghi_device_destroy_image(device, image), "destroy an image");
  expect(iaghi_device_destroy_sampler(device, sampler), "destroy a sampler");
}

static void test_mistakes(IaghiDevice *device)
{
  IaghiBufferOptions options = iaghi_buffer_options_init();
  IaghiImageOptions image_options = iaghi_image_options_init();
  IaghiBuffer buffer = {1};
  IaghiImage image;
  IaghiShader shader;
  IaghiError *error = NULL;

  fails(iaghi_device_create(NULL, NULL, &error), &error, "no place for the device");
  options.usage = 0x8000;
  fails(iaghi_device_create_buffer(device, &options, &buffer, &error), &error, "an unknown usage");
  expect(buffer.value == 0, "no buffer after a failure");
  options.struct_size = 0;
  fails(iaghi_device_create_buffer(device, &options, &buffer, &error), &error, "options without their size");
  image_options.format = -1;
  fails(iaghi_device_create_image(device, &image_options, &image, &error), &error, "an unknown format");
  fails(iaghi_utils_create_shader_from_glsl(device, "no shader", IAGHI_SHADER_STAGE_VERTEX, &shader, &error), &error,
        "not a shader");
  fails(iaghi_utils_load_image(device, "there-is-no-such-file.png", NULL, &image, &error), &error, "no such file");
  fails(iaghi_device_execute(device, NULL, NULL, &error), &error, "nothing to execute");
  fails(iaghi_device_create_shader_from_spirv(device, NULL, 0, IAGHI_SHADER_STAGE_VERTEX, &shader, &error), &error,
        "no code");
  expect(iaghi_device_create_buffer(NULL, NULL, &buffer, NULL) == IAGHI_STATUS_INVALID_ARGUMENT, "no device");

  /* Everything takes NULL. */
  iaghi_device_destroy(NULL);
  iaghi_device_wait_idle(NULL);
  iaghi_error_destroy(NULL);
  iaghi_commands_draw(NULL, 3, 1, 0, 0);
  iaghi_commands_draw_indirect(NULL, buffer, 0, 1, 16);
  iaghi_commands_draw_indexed_indirect(NULL, buffer, 0, 1, 20);
  expect(iaghi_frame_get_commands(NULL) == NULL && iaghi_device_get_frame_count(NULL) == 0, "NULL");
  expect(!iaghi_device_destroy_buffer(NULL, buffer), "NULL has no buffers");
}

/* A machine without a Vulkan driver cannot draw, which is no mistake of this library. */
static bool has_driver(void)
{
  IaghiDeviceOptions options = iaghi_device_options_init();
  IaghiDevice *device = NULL;
  IaghiError *error = NULL;
  const bool is_there = iaghi_device_create(&options, &device, &error) == IAGHI_STATUS_OK;
  if (!is_there)
    printf("skipped what draws: %s\n", iaghi_error_get_message(error).data);
  iaghi_error_destroy(error);
  iaghi_device_destroy(device);
  return is_there;
}

int main(void)
{
  IaghiDeviceOptions options = iaghi_device_options_init();
  IaghiDevice *device = NULL;
  IaghiError *error = NULL;

  expect(iaghi_version() == IAGHI_HEADER_VERSION, "version");
  expect(iaghi_check_version(IAGHI_HEADER_VERSION) == IAGHI_STATUS_OK, "the same version fits");
  expect(iaghi_check_version(IAGHI_MAKE_VERSION(1023, 0, 0)) != IAGHI_STATUS_OK, "another one does not");
  iaghi_set_panic_hook(NULL);
  expect(iaghi_format_is_depth(IAGHI_FORMAT_D32_SFLOAT) && !iaghi_format_is_depth(1000), "depth formats");
  expect(iaghi_format_is_compressed(IAGHI_FORMAT_BC3_SRGB_BLOCK), "formats with blocks");
  expect(iaghi_format_get_block_size(IAGHI_FORMAT_BC1_RGB_UNORM_BLOCK) == 8, "the size of a block");
  expect(iaghi_format_get_byte_size(IAGHI_FORMAT_R8G8B8A8_SRGB) == 4, "the size of a texel");
  expect(iaghi_mip_level_count_of(800, 600, 1) == 10, "mip levels");

  if (!has_driver())
    return failures == 0 ? 77 : 1;

  options.app_name = "IAGHI C API";
  options.has_validation = true;
  options.width = SIZE;
  options.height = SIZE;
  if (works(iaghi_device_create(&options, &device, &error), &error, "create a device"))
  {
    expect(iaghi_device_get_screen_size(device).width == SIZE, "the size of the screen");
    expect(iaghi_device_get_screen_format(device) == IAGHI_FORMAT_R8G8B8A8_UNORM, "the format of the screen");
    expect(iaghi_format_is_depth(iaghi_device_get_screen_depth_format(device)), "the depth format of the screen");
    test_compute(device);
    test_draw(device);
    test_mistakes(device);
  }
  iaghi_device_destroy(device);
  if (failures == 0)
    printf("All tests of the C API passed\n");
  return failures == 0 ? 0 : 1;
}
