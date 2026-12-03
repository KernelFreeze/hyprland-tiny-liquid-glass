#pragma once

#include <hyprland/src/config/values/types/BoolValue.hpp>
#include <hyprland/src/config/values/types/ColorValue.hpp>
#include <hyprland/src/config/values/types/FloatValue.hpp>
#include <hyprland/src/config/values/types/IntValue.hpp>
#include <hyprland/src/config/values/types/StringValue.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>

namespace LiquidGlass {
    inline HANDLE PHANDLE = nullptr;

    // Config values, registered under `plugin:liquid_glass:`. Lengths are
    // logical pixels.
    struct SConfig {
        SP<Config::Values::CBoolValue>   enabled;
        SP<Config::Values::CStringValue> matchClass;
        SP<Config::Values::CFloatValue>  blurSize;
        SP<Config::Values::CIntValue>    blurPasses;
        SP<Config::Values::CFloatValue>  bezelWidth;
        SP<Config::Values::CFloatValue>  bezelProfile;
        SP<Config::Values::CFloatValue>  thickness;
        SP<Config::Values::CFloatValue>  ior;
        SP<Config::Values::CFloatValue>  dispersion;
        SP<Config::Values::CFloatValue>  saturation;
        SP<Config::Values::CColorValue>  tint;
        SP<Config::Values::CFloatValue>  rimStrength;
        SP<Config::Values::CFloatValue>  rimWidth;
        SP<Config::Values::CFloatValue>  lightAngle;
        SP<Config::Values::CFloatValue>  fresnel;
        SP<Config::Values::CStringValue> layerNamespace;
        SP<Config::Values::CFloatValue>  layerAlphaThreshold;
        SP<Config::Values::CFloatValue>  layerBezelWidth;
        SP<Config::Values::CFloatValue>  layerThickness;
    };

    inline SConfig config;
}
