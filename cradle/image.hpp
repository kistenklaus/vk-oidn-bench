#pragma once

#include "cradle/context.hpp"
#include <vulkan/vulkan.hpp>

struct Image {
  vk::Image image;
  vk::DeviceMemory memory;
};

Image create_image(Context *ctx, uint32_t H, uint32_t W, vk::Format format,
                  vk::ImageUsageFlags usage);

void destroy_image(Context *ctx, Image *image);
