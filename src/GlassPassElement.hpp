#pragma once

#include <hyprland/src/render/pass/PassElement.hpp>

#include "GlassTypes.hpp"

namespace LiquidGlass {
    // Draws one glass: behind a window, a protocol pane or a layer.
    //
    // It reads the framebuffer beneath it, so it reports live blur, which
    // keeps Hyprland from culling what lies under it. The plugin widens the
    // frame's damage around the glass itself, before the frame starts; see
    // expandGlassDamage().
    class CGlassPassElement : public IPassElement {
      public:
        explicit CGlassPassElement(const SGlassDrawData& data);
        ~CGlassPassElement() override = default;

        std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override;
        bool                          needsLiveBlur(Render::CRenderContext& ctx) override;
        bool                          needsPrecomputeBlur(Render::CRenderContext& ctx) override;
        std::optional<CBox>           boundingBox(Render::CRenderContext& ctx) override;

        const char*                   passName() override {
            return "CLiquidGlassPassElement";
        }

        ePassElementType type() override {
            return EK_CUSTOM;
        }

      private:
        SGlassDrawData m_data;
    };
}
