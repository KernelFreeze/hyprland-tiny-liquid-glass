#pragma once

#include <hyprland/src/render/decorations/IHyprWindowDecoration.hpp>

#include "GlassDamage.hpp"
#include "GlassTypes.hpp"

namespace LiquidGlass {
    // Glass behind a window's surface, drawn in the bottom decoration layer
    // so the window's content lands on top of it.
    //
    // Every window gets one; it draws only while the window's class matches
    // `plugin:liquid_glass:match_class`, so changing the pattern takes effect
    // without reopening windows. It reserves no space around the window.
    //
    // A window whose surface has panes of its own through the glass protocol
    // gets those instead.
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
        SGlassArea    m_lastArea;

        friend void collectDecorationAreas(PHLMONITOR monitor, std::vector<SGlassArea>& out);
    };

    // Whether windows with this class get glass, by the configured pattern.
    bool classMatches(const std::string& appID);

    // Remembers a decoration so collectDecorationAreas() can find it. Expired
    // entries are dropped as they are found.
    void trackDecoration(WP<CGlassDecoration> decoration);
}
