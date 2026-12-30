#!/usr/bin/env python3
"""Patch Godot's Vulkan context driver to initialize Volk from PS5 RADV's
static vk_icdGetInstanceProcAddr instead of calling dlopen("libvulkan.so")."""
import sys
from pathlib import Path

root = Path(sys.argv[1])
target = root / "drivers/vulkan/rendering_context_driver_vulkan.cpp"
src = target.read_text()

marker = "volkInitializeCustom(vk_icdGetInstanceProcAddr)"
if marker in src:
    print("PS5 Volk patch already applied")
    sys.exit(0)

hdr_anchor = '#include "rendering_context_driver_vulkan.h"\n'
hdr_decl = (
    '#include "rendering_context_driver_vulkan.h"\n'
    '#if defined(USE_VOLK) && defined(PS5_ENABLED)\n'
    'extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance, const char *);\n'
    '#endif\n'
)

needle = """#ifdef USE_VOLK
\tif (volkInitialize() != VK_SUCCESS) {
\t\treturn FAILED;
\t}
#endif"""

replacement = """#ifdef USE_VOLK
#ifdef PS5_ENABLED
\tvolkInitializeCustom(vk_icdGetInstanceProcAddr);
#else
\tif (volkInitialize() != VK_SUCCESS) {
\t\treturn FAILED;
\t}
#endif
#endif"""

if src.count(hdr_anchor) != 1 or src.count(needle) != 1:
    raise SystemExit("ERROR: Expected Volk anchors not found in rendering_context_driver_vulkan.cpp")

src = src.replace(hdr_anchor, hdr_decl, 1).replace(needle, replacement, 1)
target.write_text(src)
print("Applied PS5 Volk static RADV patch to", target)
