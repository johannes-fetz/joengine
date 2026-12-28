/** @file pc_sdl_config.h
 *  @brief What is taken of SDL when it is compiled for Windows (Compiler/COMMON/jo_pc.py puts this file before each of its
 *  sources): the window, OpenGL, the keyboard, the gamepads and the sound card. The rest would only make the programs bigger
 */
#ifndef PC_SDL_CONFIG_H
#define PC_SDL_CONFIG_H

/* (its table of functions, for another SDL put in place of this one: with it, nothing unused can be left out) */
#define SDL_THREAD_SAFETY_ANALYSIS
#include "SDL_config.h"

#undef SDL_VIDEO_VULKAN
#undef SDL_VIDEO_OPENGL_EGL
#undef SDL_VIDEO_OPENGL_ES2
#undef SDL_VIDEO_RENDER_OGL_ES2
#undef SDL_VIDEO_RENDER_D3D12
#undef SDL_AUDIO_DRIVER_DISK
#undef SDL_AUDIO_DRIVER_WINMM
#undef SDL_JOYSTICK_VIRTUAL
#undef SDL_SENSOR_WINDOWS
#define SDL_SENSOR_DUMMY 1
/* (these two ask for headers that the compiler doesn't have. The gamepads are seen without them) */
#undef SDL_JOYSTICK_WGI
#undef HAVE_WINDOWS_GAMING_INPUT_H
#undef SDL_JOYSTICK_RAWINPUT

#endif
