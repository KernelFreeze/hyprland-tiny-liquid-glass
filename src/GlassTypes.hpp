#pragma once

#include <array>
#include <optional>
#include <vector>

#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/render/Framebuffer.hpp>

namespace LiquidGlass {
    // The blur chain of one glass: level 0 is the size of the captured
    // backdrop, and each further level is half the previous one. Kept per
    // glass so glasses of different sizes don't reallocate every frame.
    //
    // Dropping the last reference frees GL objects, so it must happen with
    // the EGL context current.
    struct SGlassBuffers {
        std::vector<SP<Render::IFramebuffer>> levels;
        // Whether the last frame drew this glass from a partly stale
        // backdrop and asked for it to be redrawn; see renderGlass().
        bool redrawRequested = false;
    };

    // How a glass looks. Lengths are logical pixels.
    struct SGlassStyle {
        // Gaussian sigma of the frost. Without it, the blur comes from
        // `blur_size` and `blur_passes` in the config.
        std::optional<float> blurSigma;
        float                bezelWidth   = 26.F;
        float                bezelProfile = 2.6F;
        float                thickness    = 38.F;
        float                ior          = 1.5F;
        float                dispersion   = 0.08F;
        float                saturation   = 1.15F;
        // Not premultiplied; the alpha is the mix amount.
        CHyprColor tint        = {1.F, 1.F, 1.F, 0.14F};
        float      rimStrength = 0.55F;
        float      rimWidth    = 2.5F;
        // Degrees, y down.
        float lightAngle = 225.F;
        float fresnel    = 0.3F;
    };

    // The style set in the config: the look of glass behind windows matched
    // by class, and of protocol panes added before any set_style.
    SGlassStyle configStyle();

    // The blur a style asks for, as dual Kawase parameters.
    struct SBlurParams {
        int passes = 1;
        // Spread of each pass, in device pixels.
        float offset = 0.F;
    };

    SBlurParams blurParams(const SGlassStyle& style, float scale);

    // How far, in device pixels, the blur reaches: a pixel of the blurred
    // backdrop depends on source pixels up to this distance away.
    int blurReach(const SBlurParams& blur);

    // Everything one glass draw needs, captured when the glass is queued so
    // the pass element does not reach back into the window or surface.
    struct SGlassDrawData {
        // Monitor-local, in logical pixels.
        CBox box;
        // Top left, top right, bottom right, bottom left; logical pixels.
        std::array<float, 4> radii = {};
        float                alpha = 1.F;
        SGlassStyle          style;
        SP<SGlassBuffers>    buffers;
    };
}
