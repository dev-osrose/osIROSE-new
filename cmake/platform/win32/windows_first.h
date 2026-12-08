#pragma once

// Included first in every C++ file of ours on Windows (/FI, src/CMakeLists.txt),
// so the one windows.h everything shares is the lean one, without GDI (whose
// SP_ERROR, TRANSPARENT and REGISTERED macros are packet and state names here),
// and its macros DELETE, near and far are gone again. winsock2.h before
// windows.h, as asio needs.
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <winsock2.h>
#include <windows.h>

#undef DELETE
// The SDK headers still to come spell near and far as NEAR and FAR (empty).
#undef FAR
#undef NEAR
#define FAR
#define NEAR
#undef far
#undef near
