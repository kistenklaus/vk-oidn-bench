#include "oidn.hpp"
#include "OpenImageDenoise/oidn.h"

#include <iostream>
#include <vulkan/vulkan.hpp>

void check_oidn(OIDNDevice device, const char *where) {
  const char *msg = nullptr;
  const OIDNError err = oidnGetDeviceError(device, &msg);
  if (err != OIDN_ERROR_NONE) {
    throw std::runtime_error(std::string(where) + ": " +
                             (msg ? msg : "unknown OIDN error"));
  }
}

OIDNDevice create_oidn_device_for_vulkan(Context *ctx) {
  vk::PhysicalDeviceIDProperties idProps{};
  vk::PhysicalDeviceProperties2 props2{};
  props2.pNext = &idProps;
  ctx->physicalDevice.getProperties2(&props2);

  OIDNDevice device = oidnNewDeviceByUUID(idProps.deviceUUID);
  if (!device) {
    const char *msg = nullptr;
    oidnGetDeviceError(nullptr, &msg);
    std::cerr << "oidnNewDeviceByUUID failed, falling back to CUDA default: "
              << (msg ? msg : "<no message>") << '\n';

    device = oidnNewDevice(OIDN_DEVICE_TYPE_CUDA);
    if (!device) {
      oidnGetDeviceError(nullptr, &msg);
      throw std::runtime_error(
          msg ? msg : "oidnNewDevice(OIDN_DEVICE_TYPE_CUDA) failed");
    }
  }

  oidnCommitDevice(device);
  check_oidn(device, "oidnCommitDevice");

  const int externalTypes = oidnGetDeviceInt(device, "externalMemoryTypes");
  if ((externalTypes & OIDN_EXTERNAL_MEMORY_TYPE_FLAG_OPAQUE_FD) == 0) {
    oidnReleaseDevice(device);
    throw std::runtime_error(
        "OIDN device does not support OPAQUE_FD external memory");
  }

  return device;
}

OIDNFilter create_oidn_filter(OIDNDevice device, OIDNBuffer input,
                              OIDNBuffer output, uint32_t width,
                              uint32_t height, OIDNQuality quality) {
  OIDNFilter filter = oidnNewFilter(device, "RT");
  if (!filter) {
    throw std::runtime_error("oidnNewFilter(\"RT\") failed");
  }

  constexpr size_t pixelStride = 4 * sizeof(uint16_t);
  const size_t rowStride = static_cast<size_t>(width) * pixelStride;

  oidnSetFilterImage(filter, "color", input, OIDN_FORMAT_HALF3, width, height,
                     0, pixelStride, rowStride);

  oidnSetFilterImage(filter, "output", output, OIDN_FORMAT_HALF3, width, height,
                     0, pixelStride, rowStride);

  oidnSetFilterInt(filter, "quality", quality);
  oidnSetFilterBool(filter, "hdr", false);
  oidnCommitFilter(filter);
  check_oidn(device, "oidnCommitFilter");

  return filter;
}

