// SPDX-License-Identifier: GPL-2.0-or-later
// The component's entry point, named by factoryFunction in Info.plist. It is
// the only symbol the bundle exports. EffectFactory is the SDK's AUBaseFactory
// with Render seen first by the unit (ROBUST-17).
#include "effect.hpp"
#include <AudioUnitSDK/AUPlugInDispatch.h>

using ConvolverAU = convolver::au::Effect;
AUSDK_COMPONENT_ENTRY(convolver::au::EffectFactory, ConvolverAU)
