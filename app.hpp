#pragma once
#include "cradle/cradle.hpp"

namespace app {

struct AppFrame {
  uint32_t frameIndex;
  vk::Image image;
  vk::Extent2D extent;

  vk::Semaphore imageAvail;
  vk::Semaphore present;
  vk::Fence inFlight;
};

void begin(Context *ctx, uint32_t framesInFlight);

void render(Context *ctx, const AppFrame *frame);

void end(Context *ctx);

} // namespace app
