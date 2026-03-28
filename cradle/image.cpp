#include "cradle/image.hpp"
#include "vulkan/vulkan.hpp"
#include <stdexcept>

Image create_image(Context *ctx, uint32_t W, uint32_t H, vk::Format format,
                   vk::ImageUsageFlags usage) {
  vk::ImageCreateInfo createInfo{};
  createInfo.imageType = vk::ImageType::e2D;
  createInfo.format = format;
  createInfo.extent = vk::Extent3D(W, H, 1);
  createInfo.mipLevels = 1;
  createInfo.arrayLayers = 1;
  createInfo.samples = vk::SampleCountFlagBits::e1;
  createInfo.tiling = vk::ImageTiling::eOptimal;
  createInfo.usage = usage;
  createInfo.sharingMode = vk::SharingMode::eExclusive;
  createInfo.initialLayout = vk::ImageLayout::eUndefined;

  vk::Image image = ctx->device.createImage(createInfo);

  const vk::MemoryRequirements req =
      ctx->device.getImageMemoryRequirements(image);
  const vk::PhysicalDeviceMemoryProperties memProps =
      ctx->physicalDevice.getMemoryProperties();
  uint32_t memIndex = -1;
  for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
    if (((req.memoryTypeBits & (1 << i)) != 0) &&
        memProps.memoryTypes[i].propertyFlags &
            vk::MemoryPropertyFlagBits::eDeviceLocal) {
      memIndex = i;
      break;
    }
  }
  if (memIndex == -1) {
    throw std::runtime_error("No device local memory type available");
  }

  vk::MemoryAllocateInfo allocInfo{};
  allocInfo.allocationSize = req.size;
  allocInfo.memoryTypeIndex = memIndex;

  vk::DeviceMemory mem = ctx->device.allocateMemory(allocInfo);
  ctx->device.bindImageMemory(image, mem, 0);

  return Image{
      .image = image,
      .memory = mem,
  };
}

void destroy_image(Context *ctx, Image *image) {
  if (image == nullptr) {
    return;
  }
  if (image->image) {
    ctx->device.destroyImage(image->image);
    image->image = nullptr;
  }
  if (image->memory) {
    ctx->device.freeMemory(image->memory);
    image->memory = nullptr;
  }
  
}
