#include <vulkan/vulkan.hpp>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

#include <GLFW/glfw3.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

struct Context {
  vk::Instance instance;
  vk::DebugUtilsMessengerEXT debugMessenger;
  vk::PhysicalDevice physicalDevice;
  vk::Device device;
  uint32_t queueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  vk::Queue queue;
};

static VKAPI_ATTR vk::Bool32 VKAPI_CALL
debug_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
               vk::DebugUtilsMessageTypeFlagsEXT messageType,
               const vk::DebugUtilsMessengerCallbackDataEXT *callbackData,
               void *userData) {
  (void)messageType;
  (void)userData;

  const char *severity = "info";
  if (messageSeverity & vk::DebugUtilsMessageSeverityFlagBitsEXT::eError) {
    severity = "error";
  } else if (messageSeverity &
             vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning) {
    severity = "warning";
  } else if (messageSeverity &
             vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose) {
    severity = "verbose";
  }

  std::cerr << "[vulkan][" << severity << "] "
            << (callbackData && callbackData->pMessage ? callbackData->pMessage
                                                       : "<no message>")
            << '\n';

  return vk::False;
}

static vk::DebugUtilsMessengerCreateInfoEXT make_debug_messenger_create_info() {
  vk::DebugUtilsMessengerCreateInfoEXT info{};
  info.messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose |
                         vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo |
                         vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
                         vk::DebugUtilsMessageSeverityFlagBitsEXT::eError;
  info.messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
                     vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
                     vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance;
  info.pfnUserCallback = &debug_callback;
  return info;
}

static bool has_instance_layer(std::string_view name) {
  const auto layers = vk::enumerateInstanceLayerProperties();
  return std::ranges::any_of(layers, [name](const vk::LayerProperties &layer) {
    return std::string_view{layer.layerName} == name;
  });
}

static bool has_instance_extension(std::string_view name) {
  const auto extensions = vk::enumerateInstanceExtensionProperties();
  return std::ranges::any_of(
      extensions, [name](const vk::ExtensionProperties &extension) {
        return std::string_view{extension.extensionName} == name;
      });
}

static bool has_device_extension(vk::PhysicalDevice physicalDevice,
                                 std::string_view name) {
  const auto extensions = physicalDevice.enumerateDeviceExtensionProperties();
  return std::ranges::any_of(
      extensions, [name](const vk::ExtensionProperties &extension) {
        return std::string_view{extension.extensionName} == name;
      });
}

Context create_context() {
  Context ctx{};

  try {
    VULKAN_HPP_DEFAULT_DISPATCHER.init();

    if (glfwInit() != GLFW_TRUE) {
      throw std::runtime_error("glfwInit failed");
    }

    if (glfwVulkanSupported() != GLFW_TRUE) {
      throw std::runtime_error("GLFW reports Vulkan is not supported");
    }

    constexpr bool enableValidation = true;

    vk::ApplicationInfo appInfo{};
    appInfo.pApplicationName = "vk_oidn_bench";
    appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.pEngineName = "none";
    appInfo.engineVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    std::vector<const char *> instanceLayers;
    std::vector<const char *> instanceExtensions;
    vk::DebugUtilsMessengerCreateInfoEXT debugInfo{};

    uint32_t glfwExtensionCount = 0;
    const char **glfwExtensions =
        glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
    if (glfwExtensions == nullptr || glfwExtensionCount == 0) {
      throw std::runtime_error("glfwGetRequiredInstanceExtensions failed");
    }

    instanceExtensions.reserve(glfwExtensionCount + 1);
    for (uint32_t i = 0; i < glfwExtensionCount; ++i) {
      instanceExtensions.push_back(glfwExtensions[i]);
    }

    if (enableValidation) {
      if (!has_instance_layer("VK_LAYER_KHRONOS_validation")) {
        throw std::runtime_error("VK_LAYER_KHRONOS_validation not available");
      }
      if (!has_instance_extension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
        throw std::runtime_error("VK_EXT_debug_utils not available");
      }

      instanceLayers.push_back("VK_LAYER_KHRONOS_validation");

      const bool alreadyHasDebugUtils =
          std::ranges::any_of(instanceExtensions, [](const char *ext) {
            return std::string_view{ext} == VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
          });

      if (!alreadyHasDebugUtils) {
        instanceExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
      }

      debugInfo = make_debug_messenger_create_info();
    }

    vk::InstanceCreateInfo instanceInfo{};
    instanceInfo.pApplicationInfo = &appInfo;
    instanceInfo.enabledLayerCount =
        static_cast<uint32_t>(instanceLayers.size());
    instanceInfo.ppEnabledLayerNames = instanceLayers.data();
    instanceInfo.enabledExtensionCount =
        static_cast<uint32_t>(instanceExtensions.size());
    instanceInfo.ppEnabledExtensionNames = instanceExtensions.data();
    instanceInfo.pNext = enableValidation ? &debugInfo : nullptr;

    ctx.instance = vk::createInstance(instanceInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(ctx.instance);

    if (enableValidation) {
      ctx.debugMessenger = ctx.instance.createDebugUtilsMessengerEXT(debugInfo);
    }

    const std::vector<vk::PhysicalDevice> physicalDevices =
        ctx.instance.enumeratePhysicalDevices();
    if (physicalDevices.empty()) {
      throw std::runtime_error("No Vulkan physical device found");
    }

    ctx.physicalDevice = physicalDevices.front();

    if (!has_device_extension(ctx.physicalDevice,
                              VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME)) {
      throw std::runtime_error("VK_KHR_external_memory_fd not available");
    }

    if (!has_device_extension(ctx.physicalDevice,
                              VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) {
      throw std::runtime_error("VK_KHR_push_descriptor not available");
    }

    if (!has_device_extension(ctx.physicalDevice,
                              VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
      throw std::runtime_error("VK_KHR_swapchain not available");
    }

    const std::vector<vk::QueueFamilyProperties> queueFamilies =
        ctx.physicalDevice.getQueueFamilyProperties();

    for (uint32_t i = 0; i < queueFamilies.size(); ++i) {
      const vk::QueueFlags flags = queueFamilies[i].queueFlags;
      const bool supportsGraphics =
          static_cast<bool>(flags & vk::QueueFlagBits::eGraphics);
      const bool supportsCompute =
          static_cast<bool>(flags & vk::QueueFlagBits::eCompute);

      if (queueFamilies[i].queueCount > 0 && supportsGraphics &&
          supportsCompute) {
        ctx.queueFamilyIndex = i;
        break;
      }
    }

    if (ctx.queueFamilyIndex == VK_QUEUE_FAMILY_IGNORED) {
      throw std::runtime_error(
          "No queue family supporting graphics + compute found");
    }

    vk::PhysicalDevice16BitStorageFeatures storage16Available{};
    vk::PhysicalDeviceShaderFloat16Int8Features float16Available{};
    storage16Available.pNext = &float16Available;

    vk::PhysicalDeviceFeatures2 availableFeatures{};
    availableFeatures.pNext = &storage16Available;
    ctx.physicalDevice.getFeatures2(&availableFeatures);

    if (!storage16Available.storageBuffer16BitAccess) {
      throw std::runtime_error("storageBuffer16BitAccess not available");
    }
    if (!storage16Available.uniformAndStorageBuffer16BitAccess) {
      throw std::runtime_error(
          "uniformAndStorageBuffer16BitAccess not available");
    }
    if (!float16Available.shaderFloat16) {
      throw std::runtime_error("shaderFloat16 not available");
    }

    vk::PhysicalDevice16BitStorageFeatures storage16Enabled{};
    storage16Enabled.storageBuffer16BitAccess = VK_TRUE;
    storage16Enabled.uniformAndStorageBuffer16BitAccess = VK_TRUE;
    storage16Enabled.storagePushConstant16 = VK_FALSE;
    storage16Enabled.storageInputOutput16 = VK_FALSE;

    vk::PhysicalDeviceShaderFloat16Int8Features float16Enabled{};
    float16Enabled.shaderFloat16 = VK_TRUE;
    float16Enabled.shaderInt8 = VK_FALSE;

    storage16Enabled.pNext = &float16Enabled;

    vk::PhysicalDeviceFeatures2 enabledFeatures{};
    enabledFeatures.pNext = &storage16Enabled;

    constexpr float queuePriority = 1.0f;
    vk::DeviceQueueCreateInfo queueInfo{};
    queueInfo.queueFamilyIndex = ctx.queueFamilyIndex;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &queuePriority;

    std::vector<const char *> deviceExtensions{
        VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
        VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    };

    vk::DeviceCreateInfo deviceInfo{};
    deviceInfo.pNext = &enabledFeatures;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount =
        static_cast<uint32_t>(deviceExtensions.size());
    deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();

    ctx.device = ctx.physicalDevice.createDevice(deviceInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(ctx.device);

    ctx.queue = ctx.device.getQueue(ctx.queueFamilyIndex, 0);

    return ctx;
  } catch (...) {
    if (ctx.device) {
      ctx.device.destroy();
      ctx.device = nullptr;
      ctx.queue = nullptr;
    }

    if (ctx.debugMessenger) {
      ctx.instance.destroyDebugUtilsMessengerEXT(ctx.debugMessenger);
      ctx.debugMessenger = nullptr;
    }

    if (ctx.instance) {
      ctx.instance.destroy();
      ctx.instance = nullptr;
      ctx.physicalDevice = nullptr;
    }

    ctx.queueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    throw;
  }
}

void destroy_context(Context *ctx) {
  if (ctx == nullptr) {
    return;
  }

  if (ctx->device) {
    ctx->device.waitIdle();
    ctx->device.destroy();
    ctx->device = nullptr;
    ctx->queue = nullptr;
  }

  if (ctx->debugMessenger) {
    ctx->instance.destroyDebugUtilsMessengerEXT(ctx->debugMessenger);
    ctx->debugMessenger = nullptr;
  }

  if (ctx->instance) {
    ctx->instance.destroy();
    ctx->instance = nullptr;
    ctx->physicalDevice = nullptr;
  }

  ctx->queueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
}
