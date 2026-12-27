// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): linked into a face of the window program in a
// sanitizer build only. The toolkits, their font and display libraries keep
// what they allocate once until the program ends, which LeakSanitizer
// reports as leaks: a face would then end slowly and with a failing status
// each time its window closes. Addresses and undefined behaviour are still
// checked; the plug-in's own side, which is tested without a toolkit
// (window.program, vst3.editor), keeps leak detection.
extern "C" const char*
__asan_default_options() { // NOLINT(bugprone-reserved-identifier): the sanitizer's hook.
    return "detect_leaks=0";
}
