#include "app.hpp"
#include "cradle/context.hpp"
#include "cradle/window.hpp"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan_core.h>

int main() {
  using clock = std::chrono::steady_clock;
  using seconds_f = std::chrono::duration<double>;
  using milliseconds_f = std::chrono::duration<double, std::milli>;

  Context ctx = create_context();
  Window window = create_window(&ctx, 800, 600, "Philox + OIDN");
  ctx.window = &window;

  std::vector<vk::Semaphore> sems(window.swapchainImages.size());
  for (vk::Semaphore& sem : sems) {
    vk::SemaphoreCreateInfo info{};
    sem = ctx.device.createSemaphore(info);
  }

  app::begin(&ctx, static_cast<uint32_t>(window.frames.size()));

  std::vector<double> frameTimesMs;
  frameTimesMs.reserve(512);

  uint64_t fpsFrameCount = 0;
  const clock::time_point profilerStart = clock::now();
  clock::time_point statsWindowStart = profilerStart;

  while (!should_close_window(&window)) {
    const clock::time_point frameStart = clock::now();

    poll_window_events(&window);

    const uint32_t frameIndex = window.frameIndex;
    WindowFrame& windowFrame = window.frames[frameIndex];

    vk::Result result = ctx.device.waitForFences(
        windowFrame.inFlight, true, std::numeric_limits<uint64_t>::max());
    if (result != vk::Result::eSuccess) {
      throw std::runtime_error("Failed to wait for frame fence");
    }
    ctx.device.resetFences(windowFrame.inFlight);

    const vk::SwapchainKHR oldSwapchain = window.swapchain;

    const uint32_t swapchainImageIndex =
        acquire_next_swapchain_image(&ctx, &window);

    if (window.swapchain != oldSwapchain ||
        sems.size() != window.swapchainImages.size()) {
      for (vk::Semaphore sem : sems) {
        if (sem) {
          ctx.device.destroySemaphore(sem);
        }
      }

      sems.assign(window.swapchainImages.size(), {});

      for (vk::Semaphore& sem : sems) {
        vk::SemaphoreCreateInfo info{};
        sem = ctx.device.createSemaphore(info);
      }
    }

    vk::Semaphore sem = sems[swapchainImageIndex];

    app::AppFrame appFrame{
        .frameIndex = frameIndex,
        .image = window.swapchainImages[swapchainImageIndex],
        .extent = window.swapchainExtent,
        .imageAvail = windowFrame.imageAvailable,
        .present = sem,
        .inFlight = windowFrame.inFlight,
    };

    app::render(&ctx, &appFrame);

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;

    VkSemaphore vkSem = static_cast<VkSemaphore>(sem);
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &vkSem;

    VkSwapchainKHR vkSwapchain = static_cast<VkSwapchainKHR>(window.swapchain);
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &vkSwapchain;
    presentInfo.pImageIndices = &swapchainImageIndex;

    const vk::Result presentResult = static_cast<vk::Result>(
        vkQueuePresentKHR(static_cast<VkQueue>(ctx.queue), &presentInfo));

    if (presentResult == vk::Result::eErrorOutOfDateKHR ||
        presentResult == vk::Result::eSuboptimalKHR ||
        window.stable->framebufferResized) {
      recreate_swapchain(&ctx, &window);

      for (vk::Semaphore sem : sems) {
        if (sem) {
          ctx.device.destroySemaphore(sem);
        }
      }

      sems.assign(window.swapchainImages.size(), {});

      for (vk::Semaphore& sem : sems) {
        vk::SemaphoreCreateInfo semaphoreInfo{};
        sem = ctx.device.createSemaphore(semaphoreInfo);
      }
    } else if (presentResult != vk::Result::eSuccess) {
      throw std::runtime_error("Failed to present");
    }

    window.frameIndex =
        (window.frameIndex + 1) % static_cast<uint32_t>(window.frames.size());

    const double frameMs =
        std::chrono::duration_cast<milliseconds_f>(clock::now() - frameStart)
            .count();
    frameTimesMs.push_back(frameMs);
    ++fpsFrameCount;

    const double statsWindowSeconds =
        std::chrono::duration_cast<seconds_f>(clock::now() - statsWindowStart)
            .count();

    if (statsWindowSeconds >= 1.0 && !frameTimesMs.empty()) {
      std::vector<double> sorted = frameTimesMs;
      std::sort(sorted.begin(), sorted.end());

      const double minMs = sorted.front();
      const double maxMs = sorted.back();
      const double meanMs =
          std::accumulate(frameTimesMs.begin(), frameTimesMs.end(), 0.0) /
          static_cast<double>(frameTimesMs.size());

      double medianMs = 0.0;
      const size_t n = sorted.size();
      if ((n & 1u) != 0u) {
        medianMs = sorted[n / 2];
      } else {
        medianMs = 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
      }

      const double avgFps =
          static_cast<double>(fpsFrameCount) / statsWindowSeconds;

      std::cout << std::fixed << std::setprecision(3)
                << "frame time over last " << statsWindowSeconds << " s: "
                << "median=" << medianMs << " ms, "
                << "mean=" << meanMs << " ms, "
                << "min=" << minMs << " ms, "
                << "max=" << maxMs << " ms, "
                << "avg FPS=" << avgFps << '\n';

      frameTimesMs.clear();
      fpsFrameCount = 0;
      statsWindowStart = clock::now();
    }
  }

  ctx.device.waitIdle();

  for (vk::Semaphore sem : sems) {
    if (sem) {
      ctx.device.destroySemaphore(sem);
    }
  }
  sems.clear();

  app::end(&ctx);

  destroy_window(&ctx, &window);
  destroy_context(&ctx);

  return 0;
}
