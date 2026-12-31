#pragma once
// Minimal Xlib type declarations for VK_KHR_xlib_surface; Obsidian loads real
// libX11.so.6 dynamically at runtime and passes opaque handles to Vulkan.
struct _XDisplay;
typedef struct _XDisplay Display;
typedef unsigned long XID;
typedef XID Window;
typedef XID VisualID;
