#pragma once

#include <hyprland/src/defines.hpp>
#include <hyprutils/math/Region.hpp>

class CSurfacePassElement;
class IPassElement;
namespace Render {
    class CRenderPass;
}

namespace LiquidGlass {
    using FRenderPassAdd = void (*)(Render::CRenderPass*, UP<IPassElement>&&);

    // Queues glass beneath a layer surface whose namespace matches
    // `layer_namespace`. The glass covers wherever the layer's alpha reaches
    // `layer_alpha_threshold`, the way Hyprland's `ignore_alpha` limits blur.
    //
    // Turns off Hyprland's blur for the surfaces it puts glass beneath.
    //
    // Only a layer's own surface gets glass, not its popups or subsurfaces,
    // and the buffer is assumed to be untransformed and uncropped.
    void queueLayerGlass(Render::CRenderPass* pass, CSurfacePassElement& element, FRenderPassAdd add);

    // Widens `damage`, the monitor's pending damage, around glass shaped by
    // layers, and adds what it widened to the monitor.
    //
    // Unlike glass behind windows, this glass reads the backdrop from a copy
    // kept between frames, so a change only needs the glass redrawn where it
    // can see the change: within the reach of its refraction and blur, or of
    // its rim for a change to the layer itself. See SLayerGlassState.
    void expandLayerGlassDamage(PHLMONITOR monitor, CRegion& damage);

    // Drops the state of every layer. Call with the EGL context current.
    void destroyLayerGlass();
}
