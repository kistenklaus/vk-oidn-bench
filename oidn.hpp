#pragma once

#include "cradle/cradle.hpp"
#include <OpenImageDenoise/oidn.h>

void check_oidn(OIDNDevice device, const char *where);

OIDNDevice create_oidn_device_for_vulkan(Context *ctx);

OIDNFilter create_oidn_filter(OIDNDevice device, OIDNBuffer input,
                              OIDNBuffer output, uint32_t width,
                              uint32_t height,
                              OIDNQuality quality = OIDN_QUALITY_FAST);

