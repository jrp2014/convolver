// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// VST3-45: PreSonus's gain reduction interface, which Studio One (Fender
// Studio Pro) queries from a plug-in's edit controller and shows in its
// gain reduction meter; a host that does not know it never asks. Declared here
// as PreSonus's public-domain header ipslgainreduction.h (PreSonus Plug-In
// Extensions, 2015) declares it, so the build needs nothing beyond the VST3
// SDK; the interface ID is the one that header gives, and must not change.
// That header also sets the SDK's structure packing around it, which an
// interface holding only its virtual table pointer does not need.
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
