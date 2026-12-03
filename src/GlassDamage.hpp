#pragma once

#include <vector>

#include <hyprland/src/defines.hpp>
#include <hyprutils/math/Box.hpp>

namespace LiquidGlass {
    // Where a glass was last drawn on a monitor, in device pixels, and how
    // far its blur reaches beyond that box.
    struct SGlassArea {
        CBox box;
        int  reach = 0;
    };

    // Widens the monitor's pending damage before a frame is rendered.
    //
    // A glass depends on everything within the blur's reach of its box, but
    // Hyprland only redraws what was damaged. When the damage of a frame
    // touches a glass, the whole box plus the reach is damaged, so the glass
    // is redrawn in full from a backdrop that was redrawn first.
    //
    // The damage that touches a glass is not only the pending damage:
    // Hyprland grows damage near any element with live blur, its own blurred
    // windows as well as other glass, by its blur radius. That growth
    // happens after this runs, so it is predicted here.
    //
    // Hyprland renders no frames while nothing is damaged, so a glass on a
    // still screen goes undrawn for as long as it stays still. Areas are
    // therefore kept from the last time each glass was drawn, and filtered by
    // whether what owns the glass is still visible.
    void expandGlassDamage(PHLMONITOR monitor);

    // Asks for an area to be redrawn in the next frame. For a glass that was
    // drawn this frame from a partly stale backdrop, which happens when the
    // frame's damage covered only part of it in a way expandGlassDamage()
    // did not predict. Without it, the artifacts would stay on screen until
    // something else damaged the glass.
    void redamageNextFrame(PHLMONITOR monitor, const CBox& deviceArea);

    // Drops redraws queued by redamageNextFrame(). Call before the plugin is
    // unloaded, as they run code from it.
    void cancelPendingRedamage();

    // Implemented by each source of glass: the areas it last drew on the
    // monitor, for glass that is still visible.
    void collectDecorationAreas(PHLMONITOR monitor, std::vector<SGlassArea>& out);
    void collectProtocolAreas(PHLMONITOR monitor, std::vector<SGlassArea>& out);
}
