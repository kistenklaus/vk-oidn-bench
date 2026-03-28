#include "app.hpp"
#include "OpenImageDenoise/oidn.h"
#include "oidn.hpp"
#include "vulkan/vulkan.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <random>
#include <unistd.h>

static OIDNDevice oidnDevice;

static vk::CommandPool cmdPool;
struct Frame {
  vk::CommandBuffer randomCmd;

  vk::CommandBuffer presentCmd;

  Buffer random;
  int randomFd;

  OIDNBuffer oidnInput = nullptr;
  OIDNBuffer oidnOutput = nullptr;
  OIDNFilter oidnFilter = nullptr;

  Buffer denoised;
  int denoisedFd;

  Image image;
  bool imageInitialized;

  vk::Fence fence;
};

static std::vector<Frame> frames;

static constexpr OIDNQuality QUALITY = OIDN_QUALITY_BALANCED;
static constexpr uint32_t H = 1080;
static constexpr uint32_t W = 1920;
constexpr uint32_t pixelCount = W * H;
constexpr vk::DeviceSize byteSize =
    static_cast<vk::DeviceSize>(pixelCount) * 4 * sizeof(uint16_t);

struct PhiloxPushConstants {
  uint32_t seed;
  uint32_t pixelCount;
};
static vk::DescriptorSetLayout philoxLayout;
static ComputeShader philoxShader;
static std::mt19937 prng{};

void app::begin(Context *ctx, uint32_t framesInFlight) {

  oidnDevice = create_oidn_device_for_vulkan(ctx);

  // Philox Compute shader
  vk::DescriptorSetLayoutBinding philoxBinding(
      0, vk::DescriptorType::eStorageBuffer, 1,
      vk::ShaderStageFlagBits::eCompute);

  vk::DescriptorSetLayoutCreateInfo setLayoutInfo{};
  setLayoutInfo.flags =
      vk::DescriptorSetLayoutCreateFlagBits::ePushDescriptorKHR;
  setLayoutInfo.bindingCount = 1;
  setLayoutInfo.pBindings = &philoxBinding;

  philoxLayout = ctx->device.createDescriptorSetLayout(setLayoutInfo);

  vk::PushConstantRange pcRange(vk::ShaderStageFlagBits::eCompute, 0,
                                sizeof(PhiloxPushConstants));

  philoxShader = create_compute_pipeline(
      ctx, "shaders/philox.comp.spv",
      std::span<const vk::DescriptorSetLayout>{&philoxLayout, 1},
      std::span<const vk::PushConstantRange>{&pcRange, 1});

  vk::CommandPoolCreateInfo cmdPoolInfo{};
  cmdPoolInfo.flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer;
  cmdPoolInfo.queueFamilyIndex = ctx->queueFamilyIndex;
  cmdPool = ctx->device.createCommandPool(cmdPoolInfo);

  frames.assign(framesInFlight, {});
  for (Frame &frame : frames) {
    vk::CommandBufferAllocateInfo allocInfo{
        cmdPool, vk::CommandBufferLevel::ePrimary, 2};
    auto cmdBufs = ctx->device.allocateCommandBuffers(allocInfo);
    frame.randomCmd = cmdBufs[0];
    frame.presentCmd = cmdBufs[1];

    frame.random =
        alloc_exportable_buffer(ctx, byteSize,
                                vk::BufferUsageFlagBits::eStorageBuffer |
                                    vk::BufferUsageFlagBits::eTransferSrc);
    frame.randomFd = export_buffer_fd(ctx, frame.random);

    frame.denoised = alloc_exportable_buffer(
        ctx, byteSize, vk::BufferUsageFlagBits::eTransferSrc);
    frame.denoisedFd = export_buffer_fd(ctx, frame.denoised);

    frame.oidnInput = oidnNewSharedBufferFromFD(
        oidnDevice, OIDN_EXTERNAL_MEMORY_TYPE_FLAG_OPAQUE_FD, frame.randomFd,
        static_cast<size_t>(byteSize));
    check_oidn(oidnDevice, "oidnNewSharedBufferFromFD(input)");

    frame.oidnOutput = oidnNewSharedBufferFromFD(
        oidnDevice, OIDN_EXTERNAL_MEMORY_TYPE_FLAG_OPAQUE_FD, frame.denoisedFd,
        static_cast<size_t>(byteSize));
    check_oidn(oidnDevice, "oidnNewSharedBufferFromFD(output)");

    frame.oidnFilter = create_oidn_filter(oidnDevice, frame.oidnInput,
                                          frame.oidnOutput, W, H, QUALITY);

    frame.image = create_image(ctx, W, H, vk::Format::eR16G16B16A16Sfloat,
                               vk::ImageUsageFlagBits::eTransferDst |
                                   vk::ImageUsageFlagBits::eTransferSrc);

    vk::FenceCreateInfo fenceInfo{};
    frame.fence = ctx->device.createFence(fenceInfo);
  }
}

static void render_random_buffer(vk::CommandBuffer cmd, Buffer buffer) {
  cmd.bindPipeline(vk::PipelineBindPoint::eCompute, philoxShader.pipeline);

  vk::DescriptorBufferInfo bufferInfo{};
  bufferInfo.buffer = buffer.buffer;
  bufferInfo.offset = 0;
  bufferInfo.range = byteSize;

  vk::WriteDescriptorSet write{};
  write.dstBinding = 0;
  write.dstArrayElement = 0;
  write.descriptorCount = 1;
  write.descriptorType = vk::DescriptorType::eStorageBuffer;
  write.pBufferInfo = &bufferInfo;

  cmd.pushDescriptorSetKHR(vk::PipelineBindPoint::eCompute, philoxShader.layout,
                           0, write);

  PhiloxPushConstants pc{
      .seed = static_cast<uint32_t>(prng()),
      .pixelCount = pixelCount,
  };
  cmd.pushConstants(philoxShader.layout, vk::ShaderStageFlagBits::eCompute, 0,
                    sizeof(PhiloxPushConstants), &pc);
  const uint32_t dispatchSize = (pixelCount + 255) / 256;
  cmd.dispatch(dispatchSize, 1, 1);
}

static void render_buffer_to_swapchain(vk::CommandBuffer cmd, vk::Buffer buffer,
                                       Frame *frame, vk::Image swapchainImage,
                                       vk::Extent2D swapchainExtent) {
  vk::ImageMemoryBarrier presentImageToDst{};
  presentImageToDst.oldLayout = frame->imageInitialized
                                    ? vk::ImageLayout::eTransferSrcOptimal
                                    : vk::ImageLayout::eUndefined;
  presentImageToDst.newLayout = vk::ImageLayout::eTransferDstOptimal;
  presentImageToDst.srcAccessMask = frame->imageInitialized
                                        ? vk::AccessFlagBits::eTransferRead
                                        : vk::AccessFlags{};
  presentImageToDst.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
  presentImageToDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  presentImageToDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  presentImageToDst.image = frame->image.image;
  presentImageToDst.subresourceRange.aspectMask =
      vk::ImageAspectFlagBits::eColor;
  presentImageToDst.subresourceRange.baseMipLevel = 0;
  presentImageToDst.subresourceRange.levelCount = 1;
  presentImageToDst.subresourceRange.baseArrayLayer = 0;
  presentImageToDst.subresourceRange.layerCount = 1;

  cmd.pipelineBarrier(frame->imageInitialized
                          ? vk::PipelineStageFlagBits::eTransfer
                          : vk::PipelineStageFlagBits::eTopOfPipe,
                      vk::PipelineStageFlagBits::eTransfer, {}, nullptr,
                      nullptr, presentImageToDst);
  frame->imageInitialized = true;

  vk::BufferImageCopy copyRegion{};
  copyRegion.bufferOffset = 0;
  copyRegion.bufferRowLength = 0;
  copyRegion.bufferImageHeight = 0;
  copyRegion.imageSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
  copyRegion.imageSubresource.mipLevel = 0;
  copyRegion.imageSubresource.baseArrayLayer = 0;
  copyRegion.imageSubresource.layerCount = 1;
  copyRegion.imageOffset = vk::Offset3D(0, 0, 0);
  copyRegion.imageExtent = vk::Extent3D(W, H, 1);

  cmd.copyBufferToImage(buffer, frame->image.image,
                        vk::ImageLayout::eTransferDstOptimal, copyRegion);

  vk::ImageMemoryBarrier presentImageToSrc{};
  presentImageToSrc.oldLayout = vk::ImageLayout::eTransferDstOptimal;
  presentImageToSrc.newLayout = vk::ImageLayout::eTransferSrcOptimal;
  presentImageToSrc.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
  presentImageToSrc.dstAccessMask = vk::AccessFlagBits::eTransferRead;
  presentImageToSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  presentImageToSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  presentImageToSrc.image = frame->image.image;
  presentImageToSrc.subresourceRange = presentImageToDst.subresourceRange;

  cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                      vk::PipelineStageFlagBits::eTransfer, {}, nullptr,
                      nullptr, presentImageToSrc);

  vk::ImageMemoryBarrier swapchainToDst{};
  swapchainToDst.oldLayout = vk::ImageLayout::eUndefined;
  swapchainToDst.newLayout = vk::ImageLayout::eTransferDstOptimal;
  swapchainToDst.srcAccessMask = {};
  swapchainToDst.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
  swapchainToDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  swapchainToDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  swapchainToDst.image = swapchainImage;
  swapchainToDst.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eColor;
  swapchainToDst.subresourceRange.baseMipLevel = 0;
  swapchainToDst.subresourceRange.levelCount = 1;
  swapchainToDst.subresourceRange.baseArrayLayer = 0;
  swapchainToDst.subresourceRange.layerCount = 1;

  cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
                      vk::PipelineStageFlagBits::eTransfer, {}, nullptr,
                      nullptr, swapchainToDst);
  vk::ImageBlit blit{};
  blit.srcSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
  blit.srcSubresource.mipLevel = 0;
  blit.srcSubresource.baseArrayLayer = 0;
  blit.srcSubresource.layerCount = 1;
  blit.srcOffsets[0] = vk::Offset3D(0, 0, 0);
  blit.srcOffsets[1] =
      vk::Offset3D(static_cast<int32_t>(W), static_cast<int32_t>(H), 1);

  blit.dstSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
  blit.dstSubresource.mipLevel = 0;
  blit.dstSubresource.baseArrayLayer = 0;
  blit.dstSubresource.layerCount = 1;
  blit.dstOffsets[0] = vk::Offset3D(0, 0, 0);
  blit.dstOffsets[1] =
      vk::Offset3D(static_cast<int32_t>(swapchainExtent.width),
                   static_cast<int32_t>(swapchainExtent.height), 1);

  cmd.blitImage(frame->image.image, vk::ImageLayout::eTransferSrcOptimal,
                swapchainImage, vk::ImageLayout::eTransferDstOptimal, blit,
                vk::Filter::eLinear);

  vk::ImageMemoryBarrier swapchainToPresent{};
  swapchainToPresent.oldLayout = vk::ImageLayout::eTransferDstOptimal;
  swapchainToPresent.newLayout = vk::ImageLayout::ePresentSrcKHR;
  swapchainToPresent.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
  swapchainToPresent.dstAccessMask = {};
  swapchainToPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  swapchainToPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  swapchainToPresent.image = swapchainImage;
  swapchainToPresent.subresourceRange = swapchainToDst.subresourceRange;

  cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                      vk::PipelineStageFlagBits::eBottomOfPipe, {}, nullptr,
                      nullptr, swapchainToPresent);
}

void app::render(Context *ctx, const AppFrame *appFrame) {
  Frame &frame = frames[appFrame->frameIndex];
  using timestamp = std::chrono::high_resolution_clock::time_point;

  if (space_is_down(ctx->window)) {
    {
      ctx->device.resetFences(frame.fence);

      vk::CommandBuffer cmd = frame.randomCmd;
      cmd.reset();
      vk::CommandBufferBeginInfo beginInfo{};
      cmd.begin(beginInfo);

      render_random_buffer(cmd, frame.random);

      cmd.end();
      vk::SubmitInfo submitInfo{};
      submitInfo.commandBufferCount = 1;
      submitInfo.pCommandBuffers = &cmd;

      ctx->queue.submit(submitInfo, frame.fence);
    }
    {
      vk::Result result = ctx->device.waitForFences(
          frame.fence, true, std::numeric_limits<uint64_t>::max());
      if (result != vk::Result::eSuccess) {
        throw std::runtime_error("Failed to wait fence");
      }
    }

    {

      oidnExecuteFilter(frame.oidnFilter);

      check_oidn(oidnDevice, "oidnExecuteFilter");
    }

    {
      vk::CommandBuffer cmd = frame.presentCmd;
      cmd.reset();
      vk::CommandBufferBeginInfo beginInfo{};
      cmd.begin(beginInfo);

      render_buffer_to_swapchain(cmd, frame.denoised.buffer, &frame,
                                 appFrame->image, appFrame->extent);

      cmd.end();
      vk::SubmitInfo submitInfo{};
      submitInfo.waitSemaphoreCount = 1;
      submitInfo.pWaitSemaphores = &appFrame->imageAvail;
      vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eTransfer;
      submitInfo.pWaitDstStageMask = &waitStage;
      submitInfo.commandBufferCount = 1;
      submitInfo.pCommandBuffers = &cmd;
      submitInfo.signalSemaphoreCount = 1;
      submitInfo.pSignalSemaphores = &appFrame->present;

      ctx->queue.submit(submitInfo, appFrame->inFlight);
    }
  } else {
    auto s = std::chrono::high_resolution_clock::now();
    {
      vk::CommandBuffer cmd = frame.randomCmd;
      cmd.reset();
      vk::CommandBufferBeginInfo beginInfo{};
      cmd.begin(beginInfo);

      render_random_buffer(cmd, frame.random);

      render_buffer_to_swapchain(cmd, frame.random.buffer, &frame,
                                 appFrame->image, appFrame->extent);

      cmd.end();
      vk::SubmitInfo submitInfo{};
      submitInfo.waitSemaphoreCount = 1;
      submitInfo.pWaitSemaphores = &appFrame->imageAvail;
      vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eTransfer;
      submitInfo.pWaitDstStageMask = &waitStage;
      submitInfo.commandBufferCount = 1;
      submitInfo.pCommandBuffers = &cmd;
      submitInfo.signalSemaphoreCount = 1;
      submitInfo.pSignalSemaphores = &appFrame->present;
      ctx->queue.submit(submitInfo, appFrame->inFlight);
    }
  }
}

void app::end(Context *ctx) {

  for (Frame &frame : frames) {
    ctx->device.freeCommandBuffers(cmdPool,
                                   {frame.randomCmd, frame.presentCmd});
    free_buffer(ctx, &frame.random);
    if (frame.randomFd) {
      close(frame.randomFd);
    }
    if (frame.oidnFilter) {
      oidnReleaseFilter(frame.oidnFilter);
      frame.oidnFilter = nullptr;
    }
    if (frame.oidnOutput) {
      oidnReleaseBuffer(frame.oidnOutput);
      frame.oidnOutput = nullptr;
    }
    if (frame.oidnInput) {
      oidnReleaseBuffer(frame.oidnInput);
      frame.oidnInput = nullptr;
    }

    free_buffer(ctx, &frame.denoised);
    if (frame.denoisedFd) {
      close(frame.denoisedFd);
    }
    destroy_image(ctx, &frame.image);
    ctx->device.destroyFence(frame.fence);
  }
  frames.clear();

  ctx->device.destroyCommandPool(cmdPool);

  free_compute_shader(ctx, &philoxShader);
  if (philoxLayout) {
    ctx->device.destroyDescriptorSetLayout(philoxLayout);
    philoxLayout = nullptr;
  }

  if (oidnDevice) {
    oidnReleaseDevice(oidnDevice);
    oidnDevice = nullptr;
  }
}
