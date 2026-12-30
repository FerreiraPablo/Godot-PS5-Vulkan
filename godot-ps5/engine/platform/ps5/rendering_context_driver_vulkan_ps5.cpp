// SPDX-License-Identifier: MIT
#include "rendering_context_driver_vulkan_ps5.h"

#ifdef VULKAN_ENABLED

#include "core/variant/variant.h"
#include <drivers/vulkan/godot_vulkan.h>
#include <cstdio>

const char *RenderingContextDriverVulkanPS5::_get_platform_surface_extension() const {
	return VK_KHR_DISPLAY_EXTENSION_NAME;
}

RenderingContextDriver::SurfaceID RenderingContextDriverVulkanPS5::surface_create(const void *p_platform_data) {
	WindowPlatformData *wpd = (WindowPlatformData *)(p_platform_data);
	const uint32_t want_w = (wpd && wpd->width > 0) ? wpd->width : 1920;
	const uint32_t want_h = (wpd && wpd->height > 0) ? wpd->height : 1080;

	VkInstance inst = instance_get();
	auto pfnGetDisplayProps = (PFN_vkGetPhysicalDeviceDisplayPropertiesKHR)vkGetInstanceProcAddr(inst, "vkGetPhysicalDeviceDisplayPropertiesKHR");
	auto pfnGetModeProps = (PFN_vkGetDisplayModePropertiesKHR)vkGetInstanceProcAddr(inst, "vkGetDisplayModePropertiesKHR");
	auto pfnCreateSurface = (PFN_vkCreateDisplayPlaneSurfaceKHR)vkGetInstanceProcAddr(inst, "vkCreateDisplayPlaneSurfaceKHR");
	ERR_FAIL_COND_V_MSG(!pfnGetDisplayProps || !pfnGetModeProps || !pfnCreateSurface, SurfaceID(),
			"PS5 Vulkan: VK_KHR_display entry points missing.");

	uint32_t phys_count = 0;
	VkResult err = vkEnumeratePhysicalDevices(inst, &phys_count, nullptr);
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS || phys_count == 0, SurfaceID(),
			vformat("PS5 Vulkan: no physical devices (%d).", int(err)));
	LocalVector<VkPhysicalDevice> phys_devs;
	phys_devs.resize(phys_count);
	err = vkEnumeratePhysicalDevices(inst, &phys_count, phys_devs.ptr());
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS, SurfaceID(),
			vformat("PS5 Vulkan: vkEnumeratePhysicalDevices failed (%d).", int(err)));
	VkPhysicalDevice phys = phys_devs[0];

	uint32_t disp_count = 0;
	err = pfnGetDisplayProps(phys, &disp_count, nullptr);
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS || disp_count == 0, SurfaceID(),
			vformat("PS5 Vulkan: no VK_KHR_display outputs (%d).", int(err)));
	LocalVector<VkDisplayPropertiesKHR> displays;
	displays.resize(disp_count);
	err = pfnGetDisplayProps(phys, &disp_count, displays.ptr());
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS, SurfaceID(),
			vformat("PS5 Vulkan: vkGetPhysicalDeviceDisplayPropertiesKHR failed (%d).", int(err)));

	uint32_t mode_count = 0;
	err = pfnGetModeProps(phys, displays[0].display, &mode_count, nullptr);
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS || mode_count == 0, SurfaceID(),
			vformat("PS5 Vulkan: no display modes (%d).", int(err)));
	LocalVector<VkDisplayModePropertiesKHR> modes;
	modes.resize(mode_count);
	err = pfnGetModeProps(phys, displays[0].display, &mode_count, modes.ptr());
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS, SurfaceID(),
			vformat("PS5 Vulkan: vkGetDisplayModePropertiesKHR failed (%d).", int(err)));

	// Prefer requested resolution (default 1920x1080) at ~60 Hz; fall back to any matching resolution, then modes[0].
	uint32_t chosen = 0;
	bool found_size = false;
	for (uint32_t i = 0; i < mode_count; ++i) {
		const VkExtent2D &ext = modes[i].parameters.visibleRegion;
		const uint32_t hz = modes[i].parameters.refreshRate;
		std::fprintf(stderr, "[GodotPS5 VK] display mode[%u]: %ux%u @ %.2f Hz\n",
				i, ext.width, ext.height, hz / 1000.0);
		if (ext.width == want_w && ext.height == want_h) {
			if (!found_size || (hz <= 65000 && modes[chosen].parameters.refreshRate > 65000)) {
				chosen = i;
				found_size = true;
			}
		}
	}

	const VkDisplayModePropertiesKHR &mode = modes[chosen];
	std::fprintf(stderr, "[GodotPS5 VK] chosen display mode[%u]: %ux%u @ %.2f Hz\n",
			chosen, mode.parameters.visibleRegion.width, mode.parameters.visibleRegion.height,
			mode.parameters.refreshRate / 1000.0);
	std::fflush(stderr);

	VkDisplaySurfaceCreateInfoKHR create_info = {};
	create_info.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
	create_info.displayMode = mode.displayMode;
	create_info.planeIndex = 0;
	create_info.planeStackIndex = 0;
	create_info.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
	create_info.globalAlpha = 1.0f;
	create_info.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
	create_info.imageExtent = mode.parameters.visibleRegion;

	VkSurfaceKHR vk_surface = VK_NULL_HANDLE;
	err = pfnCreateSurface(inst, &create_info, get_allocation_callbacks(VK_OBJECT_TYPE_SURFACE_KHR), &vk_surface);
	ERR_FAIL_COND_V_MSG(err != VK_SUCCESS, SurfaceID(),
			vformat("PS5 Vulkan: vkCreateDisplayPlaneSurfaceKHR failed (%d).", int(err)));

	if (wpd) {
		wpd->actual_width = mode.parameters.visibleRegion.width;
		wpd->actual_height = mode.parameters.visibleRegion.height;
	}

	Surface *surface = memnew(Surface);
	surface->vk_surface = vk_surface;
	return SurfaceID(surface);
}

bool RenderingContextDriverVulkanPS5::_use_validation_layers() const {
	return false;
}

#endif // VULKAN_ENABLED
