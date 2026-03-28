#include "cradle/window.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <limits>
#include <memory>
#include <stdexcept>

namespace {

void framebuffer_resize_callback(GLFWwindow *glfwWindow, int /*width*/,
                                 int /*height*/) {
  auto *stable =
      static_cast<Window::Stable *>(glfwGetWindowUserPointer(glfwWindow));
  if (stable != nullptr) {
    stable->framebufferResized = true;
  }
}

void window_keycallback(GLFWwindow *glfwWindow, int key, int scancode,
                        int action, int mods) {
  auto *stable =
      static_cast<Window::Stable *>(glfwGetWindowUserPointer(glfwWindow));
  if (key == GLFW_KEY_SPACE) {
    if (action == GLFW_RELEASE) {
      stable->spaceIsDown = false;
    }
    if (action == GLFW_PRESS) {
      stable->spaceIsDown = true;
    }
  }
}

vk::SurfaceFormatKHR
choose_surface_format(std::span<const vk::SurfaceFormatKHR> formats) {
  for (const vk::SurfaceFormatKHR &format : formats) {
    if (format.format == vk::Format::eB8G8R8A8Srgb &&
        format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
      return format;
    }
  }

  for (const vk::SurfaceFormatKHR &format : formats) {
    if (format.format == vk::Format::eR8G8B8A8Srgb &&
        format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
      return format;
    }
  }

  if (formats.empty()) {
    throw std::runtime_error("No surface formats available");
  }

  return formats.front();
}

vk::PresentModeKHR
choose_present_mode(std::span<const vk::PresentModeKHR> presentModes) {
  for (vk::PresentModeKHR mode : presentModes) {
    if (mode == vk::PresentModeKHR::eImmediate) {
      return mode;
    }
  }
  for (vk::PresentModeKHR mode : presentModes) {
    if (mode == vk::PresentModeKHR::eMailbox) {
      return mode;
    }
  }

  return vk::PresentModeKHR::eFifo;
}

vk::Extent2D choose_extent(Window *window,
                           const vk::SurfaceCapabilitiesKHR &capabilities) {
  if (capabilities.currentExtent.width !=
      std::numeric_limits<uint32_t>::max()) {
    return capabilities.currentExtent;
  }

  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(window->glfwWindow, &width, &height);

  vk::Extent2D extent{};
  extent.width = std::clamp(static_cast<uint32_t>(std::max(width, 1)),
                            capabilities.minImageExtent.width,
                            capabilities.maxImageExtent.width);
  extent.height = std::clamp(static_cast<uint32_t>(std::max(height, 1)),
                             capabilities.minImageExtent.height,
                             capabilities.maxImageExtent.height);
  return extent;
}

void destroy_swapchain_objects(Context *ctx, Window *window) {
  for (vk::ImageView imageView : window->swapchainImageViews) {
    if (imageView) {
      ctx->device.destroyImageView(imageView);
    }
  }
  window->swapchainImageViews.clear();

  if (window->swapchain) {
    ctx->device.destroySwapchainKHR(window->swapchain);
    window->swapchain = nullptr;
  }

  window->swapchainImages.clear();
}

void create_swapchain_objects(Context *ctx, Window *window,
                              uint32_t framesInFlight) {
  const vk::SurfaceCapabilitiesKHR capabilities =
      ctx->physicalDevice.getSurfaceCapabilitiesKHR(window->surface);

  const std::vector<vk::SurfaceFormatKHR> formats =
      ctx->physicalDevice.getSurfaceFormatsKHR(window->surface);
  const std::vector<vk::PresentModeKHR> presentModes =
      ctx->physicalDevice.getSurfacePresentModesKHR(window->surface);

  const vk::SurfaceFormatKHR surfaceFormat = choose_surface_format(formats);
  const vk::PresentModeKHR presentMode = choose_present_mode(presentModes);
  const vk::Extent2D extent = choose_extent(window, capabilities);

  uint32_t minImageCount =
      std::max(capabilities.minImageCount, framesInFlight + 1);
  if (capabilities.maxImageCount > 0) {
    minImageCount = std::min(minImageCount, capabilities.maxImageCount);
  }

  vk::SwapchainCreateInfoKHR swapchainInfo{};
  swapchainInfo.surface = window->surface;
  swapchainInfo.minImageCount = minImageCount;
  swapchainInfo.imageFormat = surfaceFormat.format;
  swapchainInfo.imageColorSpace = surfaceFormat.colorSpace;
  swapchainInfo.imageExtent = extent;
  swapchainInfo.imageArrayLayers = 1;
  swapchainInfo.imageUsage = vk::ImageUsageFlagBits::eColorAttachment |
                             vk::ImageUsageFlagBits::eTransferDst;
  swapchainInfo.imageSharingMode = vk::SharingMode::eExclusive;
  swapchainInfo.preTransform = capabilities.currentTransform;
  swapchainInfo.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
  swapchainInfo.presentMode = presentMode;
  swapchainInfo.clipped = VK_TRUE;
  swapchainInfo.oldSwapchain = nullptr;

  window->swapchain = ctx->device.createSwapchainKHR(swapchainInfo);
  window->swapchainImages =
      ctx->device.getSwapchainImagesKHR(window->swapchain);

  window->swapchainFormat = surfaceFormat.format;
  window->swapchainColorSpace = surfaceFormat.colorSpace;
  window->swapchainExtent = extent;

  window->swapchainImageViews.clear();
  window->swapchainImageViews.reserve(window->swapchainImages.size());

  for (vk::Image image : window->swapchainImages) {
    vk::ImageViewCreateInfo imageViewInfo{};
    imageViewInfo.image = image;
    imageViewInfo.viewType = vk::ImageViewType::e2D;
    imageViewInfo.format = window->swapchainFormat;
    imageViewInfo.components = {
        vk::ComponentSwizzle::eIdentity,
        vk::ComponentSwizzle::eIdentity,
        vk::ComponentSwizzle::eIdentity,
        vk::ComponentSwizzle::eIdentity,
    };
    imageViewInfo.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eColor;
    imageViewInfo.subresourceRange.baseMipLevel = 0;
    imageViewInfo.subresourceRange.levelCount = 1;
    imageViewInfo.subresourceRange.baseArrayLayer = 0;
    imageViewInfo.subresourceRange.layerCount = 1;

    window->swapchainImageViews.push_back(
        ctx->device.createImageView(imageViewInfo));
  }
}

} // namespace

Window create_window(Context *ctx, uint32_t width, uint32_t height,
                     const char *title, uint32_t framesInFlight) {
  if (ctx == nullptr) {
    throw std::runtime_error("create_window: ctx is null");
  }
  if (title == nullptr) {
    throw std::runtime_error("create_window: title is null");
  }
  if (framesInFlight == 0) {
    throw std::runtime_error("create_window: framesInFlight must be > 0");
  }

  Window window{};
  window.stable = std::make_shared<Window::Stable>();

  try {
    if (glfwInit() != GLFW_TRUE) {
      throw std::runtime_error("glfwInit failed");
    }

    if (glfwVulkanSupported() != GLFW_TRUE) {
      throw std::runtime_error("GLFW reports Vulkan is not supported");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    window.glfwWindow =
        glfwCreateWindow(static_cast<int>(width), static_cast<int>(height),
                         title, nullptr, nullptr);
    if (window.glfwWindow == nullptr) {
      throw std::runtime_error("glfwCreateWindow failed");
    }

    glfwSetWindowUserPointer(window.glfwWindow, window.stable.get());
    glfwSetFramebufferSizeCallback(window.glfwWindow,
                                   framebuffer_resize_callback);

    glfwSetKeyCallback(window.glfwWindow, window_keycallback);

    VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
    const VkResult surfaceResult =
        glfwCreateWindowSurface(static_cast<VkInstance>(ctx->instance),
                                window.glfwWindow, nullptr, &rawSurface);
    if (surfaceResult != VK_SUCCESS) {
      throw std::runtime_error("glfwCreateWindowSurface failed");
    }

    window.surface = rawSurface;

    const vk::Bool32 presentSupported =
        ctx->physicalDevice.getSurfaceSupportKHR(ctx->queueFamilyIndex,
                                                 window.surface);
    if (!presentSupported) {
      throw std::runtime_error(
          "Selected queue family does not support present for this surface");
    }

    create_swapchain_objects(ctx, &window, framesInFlight);

    window.frames.resize(framesInFlight);
    for (WindowFrame &frame : window.frames) {
      vk::SemaphoreCreateInfo semaphoreInfo{};
      vk::FenceCreateInfo fenceInfo{};
      fenceInfo.flags = vk::FenceCreateFlagBits::eSignaled;

      frame.imageAvailable = ctx->device.createSemaphore(semaphoreInfo);
      frame.renderFinished = ctx->device.createSemaphore(semaphoreInfo);
      frame.inFlight = ctx->device.createFence(fenceInfo);
    }

    return window;
  } catch (...) {
    if (ctx->device) {
      for (WindowFrame &frame : window.frames) {
        if (frame.inFlight) {
          ctx->device.destroyFence(frame.inFlight);
        }
        if (frame.renderFinished) {
          ctx->device.destroySemaphore(frame.renderFinished);
        }
        if (frame.imageAvailable) {
          ctx->device.destroySemaphore(frame.imageAvailable);
        }
      }
    }

    if (ctx->device && window.surface) {
      destroy_swapchain_objects(ctx, &window);
    }

    if (ctx->instance && window.surface) {
      ctx->instance.destroySurfaceKHR(window.surface);
      window.surface = nullptr;
    }

    if (window.glfwWindow != nullptr) {
      glfwDestroyWindow(window.glfwWindow);
      window.glfwWindow = nullptr;
    }

    glfwTerminate();
    throw;
  }
}

void destroy_window(Context *ctx, Window *window) {
  if (ctx == nullptr || window == nullptr) {
    return;
  }

  if (ctx->device) {
    ctx->device.waitIdle();
  }

  for (WindowFrame &frame : window->frames) {
    if (frame.inFlight) {
      ctx->device.destroyFence(frame.inFlight);
      frame.inFlight = nullptr;
    }
    if (frame.renderFinished) {
      ctx->device.destroySemaphore(frame.renderFinished);
      frame.renderFinished = nullptr;
    }
    if (frame.imageAvailable) {
      ctx->device.destroySemaphore(frame.imageAvailable);
      frame.imageAvailable = nullptr;
    }
  }
  window->frames.clear();

  destroy_swapchain_objects(ctx, window);

  if (window->surface) {
    ctx->instance.destroySurfaceKHR(window->surface);
    window->surface = nullptr;
  }

  if (window->glfwWindow != nullptr) {
    glfwDestroyWindow(window->glfwWindow);
    window->glfwWindow = nullptr;
  }

  glfwTerminate();

  window->swapchainFormat = {};
  window->swapchainColorSpace = {};
  window->swapchainExtent = vk::Extent2D{};
  window->frameIndex = 0;
  window->stable->framebufferResized = false;
}

void poll_window_events(Window *window) {
  (void)window;
  glfwPollEvents();
}

bool should_close_window(const Window *window) {
  if (window == nullptr || window->glfwWindow == nullptr) {
    return true;
  }
  return glfwWindowShouldClose(window->glfwWindow) != 0;
}

void wait_idle_window(Context *ctx, Window *window) {
  (void)window;
  if (ctx == nullptr) {
    return;
  }
  ctx->device.waitIdle();
}

void recreate_swapchain(Context *ctx, Window *window) {
  if (ctx == nullptr || window == nullptr) {
    return;
  }

  int width = 0;
  int height = 0;
  while (width == 0 || height == 0) {
    glfwGetFramebufferSize(window->glfwWindow, &width, &height);
    if (width == 0 || height == 0) {
      glfwWaitEvents();
    }
  }

  ctx->device.waitIdle();
  destroy_swapchain_objects(ctx, window);
  create_swapchain_objects(ctx, window,
                           static_cast<uint32_t>(window->frames.size()));
  window->stable->framebufferResized = false;
}

uint32_t acquire_next_swapchain_image(Context *ctx, Window *window) {
  WindowFrame &frame = window->frames[window->frameIndex];

  uint32_t imageIndex = 0;
  const VkResult rawResult =
      vkAcquireNextImageKHR(static_cast<VkDevice>(ctx->device),
                            static_cast<VkSwapchainKHR>(window->swapchain),
                            std::numeric_limits<uint64_t>::max(),
                            static_cast<VkSemaphore>(frame.imageAvailable),
                            VK_NULL_HANDLE, &imageIndex);

  const vk::Result result = static_cast<vk::Result>(rawResult);

  if (result == vk::Result::eErrorOutOfDateKHR) {
    recreate_swapchain(ctx, window);
    return acquire_next_swapchain_image(ctx, window);
  }

  if (result != vk::Result::eSuccess && result != vk::Result::eSuboptimalKHR) {
    throw std::runtime_error("vkAcquireNextImageKHR failed");
  }

  return imageIndex;
}

void present_swapchain_image(Context *ctx, Window *window,
                             uint32_t imageIndex) {
  if (ctx == nullptr || window == nullptr) {
    throw std::runtime_error("present_swapchain_image: null argument");
  }

  WindowFrame &frame = window->frames[window->frameIndex];

  vk::PresentInfoKHR presentInfo{};
  presentInfo.waitSemaphoreCount = 1;
  presentInfo.pWaitSemaphores = &frame.renderFinished;
  presentInfo.swapchainCount = 1;
  presentInfo.pSwapchains = &window->swapchain;
  presentInfo.pImageIndices = &imageIndex;

  const vk::Result result = ctx->queue.presentKHR(presentInfo);

  if (result == vk::Result::eErrorOutOfDateKHR ||
      result == vk::Result::eSuboptimalKHR ||
      window->stable->framebufferResized) {
    recreate_swapchain(ctx, window);
  } else if (result != vk::Result::eSuccess) {
    throw std::runtime_error("queue.presentKHR failed");
  }

  window->frameIndex =
      (window->frameIndex + 1) % static_cast<uint32_t>(window->frames.size());
}

vk::Extent2D framebuffer_extent(const Window *window) {
  if (window == nullptr) {
    return {};
  }
  return window->swapchainExtent;
}

bool space_is_down(const Window *window) {
  return window->stable->spaceIsDown;
}
