# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Changes to our pinned SDL, run in its source folder by FetchContent
# (HarmlessDependencies.cmake). Running it twice does no harm.
#
# Vulkan on AMD under Windows: after a resize, minimise or restore, the next
# two vkAcquireNextImageKHR calls each block for 2 seconds if the swapchain was
# created with oldSwapchain set (seen on a Radeon 860M, driver
# 32.0.22076.3001, SDL 3.4.22). Destroying the old swapchain first avoids it.
# SDL has already waited for the device to be idle at that point.
#
# Limited to AMD on purpose: passing oldSwapchain makes resizing faster on
# other GPUs (libsdl-org/SDL#12834), and destroying swapchains has crashed
# NVIDIA drivers (#11820). Remove this once SDL or AMD fixes it.

set(file "src/gpu/vulkan/SDL_gpu_vulkan.c")
file(READ "${file}" source)
if(source MATCHES "Changed by HARMless")
    return()
endif()

set(anchor "    // The old swapchain could belong to a surface that no longer exists due to app switching.\n")
string(FIND "${source}" "${anchor}" first)
string(FIND "${source}" "${anchor}" last REVERSE)
if(first EQUAL -1 OR NOT first EQUAL last)
    message(FATAL_ERROR
        "cmake/PatchSDL.cmake does not fit this version of SDL. Check whether the "
        "AMD swapchain stall is fixed (resize tools/probe on an AMD GPU under "
        "Windows), then update or remove the patch.")
endif()

string(REPLACE "${anchor}" "#ifdef SDL_PLATFORM_WINDOWS
    // Changed by HARMless, not part of SDL: see cmake/PatchSDL.cmake.
    if (renderer->physicalDeviceProperties.properties.vendorID == 0x1002 &&
        windowData->swapchain != VK_NULL_HANDLE && !windowData->needsSurfaceRecreate) {
        renderer->vkDestroySwapchainKHR(renderer->logicalDevice, windowData->swapchain, NULL);
        windowData->swapchain = VK_NULL_HANDLE;
    }
#endif
${anchor}" source "${source}")
file(WRITE "${file}" "${source}")
message(STATUS "Patched SDL: AMD swapchain stall")
