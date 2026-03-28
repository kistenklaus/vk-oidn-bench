#pragma once

#include "cradle/context.hpp"

#include <GLFW/glfw3.h>
#include <memory>
#include <vector>
#include <vulkan/vulkan.hpp>

struct WindowFrame {
  vk::Semaphore imageAvailable;
  vk::Semaphore renderFinished;
  vk::Fence inFlight;
};

struct Window {
  GLFWwindow* glfwWindow = nullptr;

  vk::SurfaceKHR surface;
  vk::SwapchainKHR swapchain;

  vk::Format swapchainFormat{};
  vk::ColorSpaceKHR swapchainColorSpace{};
  vk::Extent2D swapchainExtent{};

  std::vector<vk::Image> swapchainImages;
  std::vector<vk::ImageView> swapchainImageViews;

  std::vector<WindowFrame> frames;
  uint32_t frameIndex = 0;

  struct Stable {
    bool framebufferResized = false;
    bool spaceIsDown = false;
  };
  std::shared_ptr<Stable> stable;
};

Window create_window(
    Context* ctx,
    uint32_t width,
    uint32_t height,
    const char* title,
    uint32_t framesInFlight = 2);

void destroy_window(Context* ctx, Window* window);

void poll_window_events(Window* window);

bool should_close_window(const Window* window);

void wait_idle_window(Context* ctx, Window* window);

void recreate_swapchain(Context* ctx, Window* window);

uint32_t acquire_next_swapchain_image(
    Context* ctx,
    Window* window);

void present_swapchain_image(
    Context* ctx,
    Window* window,
    uint32_t imageIndex);

vk::Extent2D framebuffer_extent(const Window* window);

bool space_is_down(const Window *window);
