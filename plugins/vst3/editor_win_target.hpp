// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Include before any SDK or system header can pull in windows.h.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 // Windows 10: GetDpiForWindow and the rest.
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
