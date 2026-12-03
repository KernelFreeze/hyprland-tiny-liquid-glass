#pragma once

#include <array>
#include <vector>

#include <hyprland/src/helpers/signal/Signal.hpp>
#include <hyprland/src/protocols/WaylandProtocol.hpp>

#include "GlassDamage.hpp"
#include "GlassTypes.hpp"
#include "tiny-liquid-glass-v1.hpp"

class CWLSurfaceResource;

namespace LiquidGlass {
    // One pane: a rounded rectangle in surface-local logical coordinates.
    struct SPane {
        CBox                 box;
        std::array<float, 4> radii = {};
        SGlassStyle          style;
    };

    // The glass of one wl_surface. It outlives its protocol object until the
    // commit that removes the panes, as the protocol asks.
    class CGlassSurface {
      public:
        CGlassSurface(SP<CTinyLiquidGlassSurfaceV1> resource, SP<CWLSurfaceResource> surface);

        bool                          good() const;

        WP<CWLSurfaceResource>        m_surface;
        SP<CTinyLiquidGlassSurfaceV1> m_resource;

        // The panes on screen, with one blur chain each.
        std::vector<SPane>             m_panes;
        std::vector<SP<SGlassBuffers>> m_buffers;

        // Where each pane was last drawn, for expandGlassDamage().
        struct SDrawn {
            PHLMONITORREF monitor;
            SGlassArea    area;
        };
        std::vector<SDrawn> m_drawn;

      private:
        void                       release();
        void                       onCommit();
        void                       damage();

        std::vector<SPane>         m_pending;
        bool                       m_pendingChanged = false;
        SGlassStyle                m_style;
        bool                       m_styleSet = false;

        struct {
            CHyprSignalListener commit;
            CHyprSignalListener destroy;
        } m_listeners;
    };

    // The tiny_liquid_glass_manager_v1 global.
    //
    // Sandboxed clients never see it: Hyprland hides every global it does not
    // know from clients of a security context.
    class CGlassProtocol : public IWaylandProtocol {
      public:
        CGlassProtocol(const wl_interface* iface, const int& ver, const std::string& name);

        void           bindManager(wl_client* client, void* data, uint32_t ver, uint32_t id) override;

        CGlassSurface* glassFor(const SP<CWLSurfaceResource>& surface) const;
        void           destroyGlass(CGlassSurface* glass);

        // Destroys every resource the clients hold, since they would call into
        // the plugin's code after it is unloaded. Clients that use them later
        // get a protocol error.
        void destroyAllResources();

        std::vector<UP<CGlassSurface>> m_glasses;

      private:
        void                                   getGlass(CTinyLiquidGlassManagerV1* manager, uint32_t id, wl_resource* surface);

        std::vector<UP<CTinyLiquidGlassManagerV1>> m_managers;
    };

    inline UP<CGlassProtocol> g_protocol;

    // Whether the surface has panes through the protocol.
    bool surfaceHasGlass(const SP<CWLSurfaceResource>& surface);

    // Installs the hook that draws panes beneath their surfaces. Returns
    // false if Hyprland's function could not be found or hooked.
    bool hookRenderPass();
}
