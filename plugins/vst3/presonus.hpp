// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// VST3-45: PreSonus's gain reduction interface, which Studio One (Fender
// Studio Pro) queries from a plug-in's edit controller and shows in its
// gain reduction meter; a host that does not know it never asks. Declared here
// as PreSonus's public-domain header ipslgainreduction.h (PreSonus Plug-In
// Extensions, created 03/2015; the copy JUCE carries in
// modules/juce_audio_processors_headless/format_types/pslextensions/ on its
// master branch, Git blob 098080e254e52c1317ade40d16458a5792e348aa, read on
// 21 December 2026) declares it, so the build needs nothing
// beyond the VST3 SDK; the interface ID is the one that header gives, and
// must not change. Two differences, neither of which changes the layout or
// the virtual table: that header sets the SDK's structure packing around
// it, which an interface holding only its virtual table pointer does not
// need, and this one adds a protected non-virtual destructor.
#include "pluginterfaces/base/funknown.h"

namespace Presonus {
struct IGainReductionInfo : Steinberg::FUnknown {
    // The gain reduction now, in decibels: 0 for none, otherwise negative.
    // The host calls it periodically while the plug-in is active and shows
    // the value as it is, without ballistics; 0 while bypassed.
    virtual double PLUGIN_API getGainReductionValueInDb() = 0;
    static const Steinberg::FUID iid;

  protected:
    // Released through FUnknown, never deleted through this interface.
    ~IGainReductionInfo() = default;
};
DECLARE_CLASS_IID(IGainReductionInfo, 0x8e3c292c, 0x95924f9d, 0xb2590b1e, 0x100e4198)
} // namespace Presonus
