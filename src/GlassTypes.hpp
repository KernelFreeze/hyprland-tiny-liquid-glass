#pragma once

#include <array>
#include <optional>
#include <vector>

#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/render/Framebuffer.hpp>

#include "GlassDamage.hpp"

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

    // What glass shaped by a layer keeps between frames. Dropping the last
    // reference frees GL objects, so it must happen with the EGL context
    // current.
    struct SLayerGlassState {
        // The layer's alpha as a mask, at half the layer's buffer size, and
        // the mask blurred into the field the rim is shaped by.
        SP<Render::IFramebuffer> mask;
        SGlassBuffers            maskBlur;
        SP<Render::ITexture>     height;
        // Set when the layer commits; the mask is rebuilt on the next draw.
        bool  maskDirty = true;
        float maskThreshold = -1.F;
        float maskSigma     = -1.F;

        // What lies beneath the layer on its monitor, the size of the render
        // target. Each frame copies in the part that was redrawn, and the
        // rest is still current: what was not damaged did not change. So
        // the glass can refract from anywhere without the whole layer being
        // redrawn, which for a layer covering the screen would be every
        // frame.
        SP<Render::IFramebuffer> backdrop;
        // Whether every pixel of the backdrop within the glass's reach is
        // current. False until a frame redraws all of them, and again after
        // a frame that changed something there without drawing the glass.
        bool backdropValid     = false;
        bool backdropRequested = false;

        // Monitor, device pixels: the layer's box, and how far beyond it the
        // glass reads the backdrop.
        PHLMONITORREF monitor;
        SGlassArea    area;
        // How far a change spreads in the glass, in device pixels: a pixel
        // depends on the backdrop within `area.reach` and on the layer's
        // alpha within the rim's width.
        int spread = 0;
        // Whether the frame being rendered should draw the glass, and whether
        // it did.
        bool expectDraw = false;
        bool drawn      = false;
    };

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

        // For glass shaped by a layer: the layer's texture, whose alpha is
        // the shape, and its state.
        SP<Render::ITexture>     shapeTexture;
        SP<SLayerGlassState>     layer;
        // How far beyond `box` the glass reads, in logical pixels.
        float margin = 0.F;
    };
}
