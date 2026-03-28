#include "cradle/pipeline.hpp"
#include <fstream>

ComputeShader create_compute_pipeline(
    Context *ctx, const char *spvPath,
    std::span<const vk::DescriptorSetLayout> setLayouts,
    std::span<const vk::PushConstantRange> pushConstantRanges) {
  if (ctx == nullptr) {
    throw std::runtime_error("create_compute_pipeline: ctx is null");
  }
  if (spvPath == nullptr) {
    throw std::runtime_error("create_compute_pipeline: spvPath is null");
  }

  std::ifstream file(spvPath, std::ios::binary | std::ios::ate);
  if (!file) {
    throw std::runtime_error(std::string("Failed to open SPIR-V file: ") +
                             spvPath);
  }

  const std::streamsize byteSize = file.tellg();
  if (byteSize <= 0) {
    throw std::runtime_error(std::string("Invalid SPIR-V file size: ") +
                             spvPath);
  }
  if ((byteSize % 4) != 0) {
    throw std::runtime_error(
        std::string("SPIR-V file size is not divisible by 4: ") + spvPath);
  }

  std::vector<uint32_t> code(static_cast<size_t>(byteSize) / 4);
  file.seekg(0, std::ios::beg);
  if (!file.read(reinterpret_cast<char *>(code.data()), byteSize)) {
    throw std::runtime_error(std::string("Failed to read SPIR-V file: ") +
                             spvPath);
  }

  vk::ShaderModule shaderModule{};
  ComputeShader out{};

  try {
    vk::ShaderModuleCreateInfo shaderInfo{};
    shaderInfo.codeSize = code.size() * sizeof(uint32_t);
    shaderInfo.pCode = code.data();

    shaderModule = ctx->device.createShaderModule(shaderInfo);

    vk::PipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    layoutInfo.pSetLayouts = setLayouts.data();
    layoutInfo.pushConstantRangeCount =
        static_cast<uint32_t>(pushConstantRanges.size());
    layoutInfo.pPushConstantRanges = pushConstantRanges.data();

    out.layout = ctx->device.createPipelineLayout(layoutInfo);

    vk::PipelineShaderStageCreateInfo stageInfo{};
    stageInfo.stage = vk::ShaderStageFlagBits::eCompute;
    stageInfo.module = shaderModule;
    stageInfo.pName = "main";

    vk::ComputePipelineCreateInfo pipelineInfo{};
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = out.layout;

    const auto result =
        ctx->device.createComputePipeline(nullptr, pipelineInfo);
    if (result.result != vk::Result::eSuccess) {
      throw std::runtime_error("Failed to create compute pipeline");
    }

    out.pipeline = result.value;

    ctx->device.destroyShaderModule(shaderModule);
    shaderModule = nullptr;

    return out;
  } catch (...) {
    if (shaderModule) {
      ctx->device.destroyShaderModule(shaderModule);
    }
    if (out.pipeline) {
      ctx->device.destroyPipeline(out.pipeline);
    }
    if (out.layout) {
      ctx->device.destroyPipelineLayout(out.layout);
    }
    throw;
  }
}

void free_compute_shader(Context *ctx, ComputeShader *shader) {
  ctx->device.destroyPipeline(shader->pipeline);
  ctx->device.destroyPipelineLayout(shader->layout);
}
