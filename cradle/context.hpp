#pragma once

#include <vulkan/vulkan.hpp>

// fwd 
struct Window;

struct Context {
  vk::Instance instance;
  vk::DebugUtilsMessengerEXT debugMessenger;
  vk::PhysicalDevice physicalDevice;
  vk::Device device;
  uint32_t queueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  vk::Queue queue;
  Window* window;
};

Context create_context();
void destroy_context(Context *ctx);
