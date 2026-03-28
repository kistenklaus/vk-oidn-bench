#include "cradle/buffer.hpp"

#include <stdexcept>

static uint32_t find_memory_type(
    Context* ctx,
    uint32_t memory_type_bits,
    vk::MemoryPropertyFlags preferred_flags,
    vk::MemoryPropertyFlags required_flags = {}) {
  const vk::PhysicalDeviceMemoryProperties memory_properties =
      ctx->physicalDevice.getMemoryProperties();

  for (uint32_t i = 0; i < memory_properties.memoryTypeCount; ++i) {
    const bool type_supported = (memory_type_bits & (1u << i)) != 0;
    if (!type_supported) {
      continue;
    }

    const vk::MemoryPropertyFlags flags = memory_properties.memoryTypes[i].propertyFlags;
    const bool has_required = (flags & required_flags) == required_flags;
    const bool has_preferred = (flags & preferred_flags) == preferred_flags;

    if (has_required && has_preferred) {
      return i;
    }
  }

  for (uint32_t i = 0; i < memory_properties.memoryTypeCount; ++i) {
    const bool type_supported = (memory_type_bits & (1u << i)) != 0;
    if (!type_supported) {
      continue;
    }

    const vk::MemoryPropertyFlags flags = memory_properties.memoryTypes[i].propertyFlags;
    const bool has_required = (flags & required_flags) == required_flags;

    if (has_required) {
      return i;
    }
  }

  throw std::runtime_error("No suitable Vulkan memory type found");
}

static vk::Buffer create_buffer_handle(
    Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage) {
  vk::BufferCreateInfo buffer_info{};
  buffer_info.size = size;
  buffer_info.usage = usage;
  buffer_info.sharingMode = vk::SharingMode::eExclusive;
  return ctx->device.createBuffer(buffer_info);
}

static vk::Buffer create_external_buffer_handle(
    Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage,
    vk::ExternalMemoryHandleTypeFlagBits handle_type) {
  vk::ExternalMemoryBufferCreateInfo external_info{};
  external_info.handleTypes = handle_type;

  vk::BufferCreateInfo buffer_info{};
  buffer_info.pNext = &external_info;
  buffer_info.size = size;
  buffer_info.usage = usage;
  buffer_info.sharingMode = vk::SharingMode::eExclusive;
  return ctx->device.createBuffer(buffer_info);
}

Buffer alloc_buffer(
    Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage) {
  if (ctx == nullptr) {
    throw std::runtime_error("alloc_buffer: ctx is null");
  }

  Buffer out{};
  out.size = size;

  try {
    out.buffer = create_buffer_handle(ctx, size, usage);

    const vk::MemoryRequirements requirements =
        ctx->device.getBufferMemoryRequirements(out.buffer);

    vk::MemoryAllocateInfo alloc_info{};
    alloc_info.allocationSize = requirements.size;
    alloc_info.memoryTypeIndex = find_memory_type(
        ctx,
        requirements.memoryTypeBits,
        vk::MemoryPropertyFlagBits::eDeviceLocal);

    out.memory = ctx->device.allocateMemory(alloc_info);
    ctx->device.bindBufferMemory(out.buffer, out.memory, 0);

    return out;
  } catch (...) {
    if (out.memory) {
      ctx->device.freeMemory(out.memory);
      out.memory = nullptr;
    }
    if (out.buffer) {
      ctx->device.destroyBuffer(out.buffer);
      out.buffer = nullptr;
    }
    throw;
  }
}

Buffer alloc_exportable_buffer(
    Context* ctx,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage,
    vk::ExternalMemoryHandleTypeFlagBits handle_type) {
  if (ctx == nullptr) {
    throw std::runtime_error("alloc_exportable_buffer: ctx is null");
  }

  Buffer out{};
  out.size = size;

  try {
    out.buffer = create_external_buffer_handle(ctx, size, usage, handle_type);

    const vk::MemoryRequirements requirements =
        ctx->device.getBufferMemoryRequirements(out.buffer);

    vk::MemoryDedicatedAllocateInfo dedicated_info{};
    dedicated_info.buffer = out.buffer;

    vk::ExportMemoryAllocateInfo export_info{};
    export_info.handleTypes = handle_type;
    export_info.pNext = &dedicated_info;

    vk::MemoryAllocateInfo alloc_info{};
    alloc_info.pNext = &export_info;
    alloc_info.allocationSize = requirements.size;
    alloc_info.memoryTypeIndex = find_memory_type(
        ctx,
        requirements.memoryTypeBits,
        vk::MemoryPropertyFlagBits::eDeviceLocal);

    out.memory = ctx->device.allocateMemory(alloc_info);
    ctx->device.bindBufferMemory(out.buffer, out.memory, 0);

    return out;
  } catch (...) {
    if (out.memory) {
      ctx->device.freeMemory(out.memory);
      out.memory = nullptr;
    }
    if (out.buffer) {
      ctx->device.destroyBuffer(out.buffer);
      out.buffer = nullptr;
    }
    throw;
  }
}

Buffer import_buffer(
    Context* ctx,
    vk::DeviceSize size,
    int fd,
    vk::BufferUsageFlags usage,
    vk::ExternalMemoryHandleTypeFlagBits handle_type) {
  if (ctx == nullptr) {
    throw std::runtime_error("import_buffer: ctx is null");
  }
  if (fd < 0) {
    throw std::runtime_error("import_buffer: invalid fd");
  }

  Buffer out{};
  out.size = size;

  try {
    out.buffer = create_external_buffer_handle(ctx, size, usage, handle_type);

    const vk::MemoryRequirements requirements =
        ctx->device.getBufferMemoryRequirements(out.buffer);

    vk::MemoryDedicatedAllocateInfo dedicated_info{};
    dedicated_info.buffer = out.buffer;

    vk::ImportMemoryFdInfoKHR import_info{};
    import_info.handleType = handle_type;
    import_info.fd = fd;
    import_info.pNext = &dedicated_info;

    vk::MemoryAllocateInfo alloc_info{};
    alloc_info.pNext = &import_info;
    alloc_info.allocationSize = requirements.size;
    alloc_info.memoryTypeIndex = find_memory_type(
        ctx,
        requirements.memoryTypeBits,
        vk::MemoryPropertyFlagBits::eDeviceLocal);

    out.memory = ctx->device.allocateMemory(alloc_info);
    ctx->device.bindBufferMemory(out.buffer, out.memory, 0);

    return out;
  } catch (...) {
    if (out.memory) {
      ctx->device.freeMemory(out.memory);
      out.memory = nullptr;
    }
    if (out.buffer) {
      ctx->device.destroyBuffer(out.buffer);
      out.buffer = nullptr;
    }
    throw;
  }
}

int export_buffer_fd(Context* ctx, const Buffer& buffer) {
  if (ctx == nullptr) {
    throw std::runtime_error("export_buffer_fd: ctx is null");
  }
  if (!buffer.memory) {
    throw std::runtime_error("export_buffer_fd: buffer has no memory");
  }

  vk::MemoryGetFdInfoKHR get_fd_info{};
  get_fd_info.memory = buffer.memory;
  get_fd_info.handleType = vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd;

  return ctx->device.getMemoryFdKHR(get_fd_info);
}

void free_buffer(Context* ctx, Buffer* buffer) {
  if (ctx == nullptr || buffer == nullptr) {
    return;
  }

  if (buffer->buffer) {
    ctx->device.destroyBuffer(buffer->buffer);
    buffer->buffer = nullptr;
  }

  if (buffer->memory) {
    ctx->device.freeMemory(buffer->memory);
    buffer->memory = nullptr;
  }

  buffer->size = 0;
}
