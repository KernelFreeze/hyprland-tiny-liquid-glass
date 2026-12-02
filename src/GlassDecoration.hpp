#pragma once


#include <hyprland/src/render/decorations/IHyprWindowDecoration.hpp>

#include "GlassTypes.hpp"

namespace LiquidGlass {
    // Glass behind a window's surface, drawn in the bottom decoration layer
    // so the window's content lands on top of it.
    //
    // Every window gets one; it draws only while the window's class matches
    // `plugin:liquid_glass:match_class`, so changing the pattern takes effect
    // without reopening windows. It reserves no space around the window.
    class CGlassDecoration : public IHyprWindowDecoration {
      public:
        explicit CGlassDecoration(PHLWINDOW window);
        ~CGlassDecoration() override;

        SDecorationPositioningInfo getPositioningInfo() override;
        void                       onPositioningReply(const SDecorationPositioningReply& reply) override;
        void             draw(Render::CRenderContext& ctx, PHLMONITOR monitor, float const& a, const Render::SWindowRenderPresentation& presentation) override;
        eDecorationType  getDecorationType() override;
        void             updateWindow(PHLWINDOW window) override;
        void             damageEntire() override;
        eDecorationLayer getDecorationLayer() override;
        uint64_t         getDecorationFlags() override;
        std::string      getDisplayName() override;

        static constexpr const char* DISPLAY_NAME = "Liquid Glass";

      private:
        PHLWINDOWREF      m_window;
        CBox              m_lastBox;
        SP<SGlassBuffers> m_buffers = makeShared<SGlassBuffers>();

        // Where the glass was last drawn, for expandGlassDamage().
        PHLMONITORREF m_lastMonitor;
        CBox          m_lastDeviceBox;

        friend void expandGlassDamage(PHLMONITOR monitor);
    };

    // Whether windows with this class get glass, by the configured pattern.
    bool classMatches(const std::string& appID);

    // Remembers a decoration so expandGlassDamage() can find it. Expired
    // entries are dropped as they are found.
    void trackDecoration(WP<CGlassDecoration> decoration);

    // Widens the monitor's pending damage before a frame is rendered.
    //
    // A glass depends on everything within the blur's reach of its box, but
    // Hyprland only redraws what was damaged. When pending damage touches
    // that area, the whole box plus the reach is damaged, so the glass is
    // redrawn in full and everything its blur reads has been redrawn first.
    // This costs a full redraw of the window's area whenever its content
    // changes.
    void expandGlassDamage(PHLMONITOR monitor);
}
