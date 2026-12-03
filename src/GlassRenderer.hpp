#pragma once

#include "GlassTypes.hpp"

namespace Render {
    class CRenderContext;
}

namespace LiquidGlass {
    // Draws one glass into the context's current framebuffer, limited to the
    // frame's damage. Does nothing if a shader failed to compile.
    //
    // The glass reads the render target up to blurReach() pixels around its
    // box, and expects that area to have been redrawn this frame; see
    // expandGlassDamage().
    void renderGlass(Render::CRenderContext& ctx, const SGlassDrawData& data);

    // Frees the GL objects the renderer created. Call with the EGL context
    // current, before the plugin is unloaded.
    void destroyRenderer();
}
