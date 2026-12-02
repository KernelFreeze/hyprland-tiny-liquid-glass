#pragma once

#include <vector>

#include <hyprland/src/render/Framebuffer.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>

namespace LiquidGlass {
    // The blur chain of one glass: level 0 is the size of the captured
    // backdrop, and each further level is half the previous one. Kept per
    // window so windows of different sizes don't reallocate every frame.
    //
    // Dropping the last reference frees GL objects, so it must happen with
    // the EGL context current.
    struct SGlassBuffers {
        std::vector<SP<Render::IFramebuffer>> levels;
    };

    // Everything one glass draw needs, captured when the decoration is drawn
    // so the pass element does not reach back into the window.
    struct SGlassDrawData {
        PHLWINDOWREF                      window;
        // Monitor-local, in logical pixels.
        CBox                              box;
        float                             rounding      = 0.F;
        float                             roundingPower = 2.F;
        float                             alpha         = 1.F;
        Render::SWindowRenderPresentation presentation;
        SP<SGlassBuffers>                 buffers;
    };
}
