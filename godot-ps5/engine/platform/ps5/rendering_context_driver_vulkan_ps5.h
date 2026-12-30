// SPDX-License-Identifier: MIT
#pragma once

#ifdef VULKAN_ENABLED

#include "drivers/vulkan/rendering_context_driver_vulkan.h"

class RenderingContextDriverVulkanPS5 : public RenderingContextDriverVulkan {
private:
	virtual const char *_get_platform_surface_extension() const override final;

protected:
	SurfaceID surface_create(const void *p_platform_data) override final;
	bool _use_validation_layers() const override final;

public:
	struct WindowPlatformData {
		uint32_t width = 1920;
		uint32_t height = 1080;
		uint32_t actual_width = 1920;
		uint32_t actual_height = 1080;
	};

	RenderingContextDriverVulkanPS5() = default;
	~RenderingContextDriverVulkanPS5() override = default;
};

#endif // VULKAN_ENABLED
