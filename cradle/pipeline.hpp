#pragma once
#include "cradle/context.hpp"
#include "vulkan/vulkan.hpp"

struct ComputeShader {
  vk::Pipeline pipeline;
  vk::PipelineLayout layout;
};

ComputeShader create_compute_pipeline(
    Context *ctx, const char *spvPath,
    std::span<const vk::DescriptorSetLayout> setLayouts = {},
    std::span<const vk::PushConstantRange> pushConstantRanges = {});

void free_compute_shader(Context *ctx, ComputeShader *shader);
