// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-11: Convolver's window, the view the host gets from
// Controller::createView(ViewType::kEditor). On macOS it is the Audio Unit's
// AppKit window (plugins/editor/mac/) behind an IPlugView of type
// kPlatformTypeNSView, built on the SDK's EditorView (editor.mm); on Windows
// it is a Win32 one (editor_win.cpp, VST3-12). On Linux it starts a window
// program in the host's X11 window (editor_linux.cpp, VST3-13) where the
// build includes it, as the Linux package does; otherwise it is null, and
// hosts show their generic controls.
#pragma once
#include "pluginterfaces/gui/iplugview.h"

namespace convolver::vst3 {
class Controller;
// A new view for `controller` (the caller owns the reference), or null.
Steinberg::IPlugView* create_editor(Controller& controller);
// Whether this system has the window, whose Choose Filter menu chooses filter files
// (PLUG-33: the No filter Status then names choosing one).
bool has_editor() noexcept;
} // namespace convolver::vst3
