#pragma once

#include "cradle/context.hpp"
#include <vulkan/vulkan.hpp>

struct Buffer {
  vk::Buffer buffer;
  vk::DeviceMemory memory;
  vk::DeviceSize size;
};

Buffer alloc_buffer(Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage = vk::BufferUsageFlagBits::eStorageBuffer);

Buffer alloc_exportable_buffer(Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage = vk::BufferUsageFlagBits::eStorageBuffer,
    vk::ExternalMemoryHandleTypeFlagBits handleType =
        vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd);

Buffer import_buffer(Context* ctx,
    vk::DeviceSize size, int fd,
    vk::BufferUsageFlags usage = vk::BufferUsageFlagBits::eStorageBuffer,
    vk::ExternalMemoryHandleTypeFlagBits handleType =
        vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd);

int export_buffer_fd(Context* ctx, const Buffer &buffer);

void free_buffer(Context* ctx, Buffer *buffer);
