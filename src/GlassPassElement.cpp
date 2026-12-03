#include "GlassPassElement.hpp"

#include "GlassRenderer.hpp"

using namespace LiquidGlass;

CGlassPassElement::CGlassPassElement(const SGlassDrawData& data) : m_data(data) {}

std::vector<UP<IPassElement>> CGlassPassElement::draw(Render::CRenderContext& ctx) {
    renderGlass(ctx, m_data);
    return {};
}

bool CGlassPassElement::needsLiveBlur(Render::CRenderContext& ctx) {
    return true;
}

bool CGlassPassElement::needsPrecomputeBlur(Render::CRenderContext& ctx) {
    return false;
}

std::optional<CBox> CGlassPassElement::boundingBox(Render::CRenderContext& ctx) {
    // Glass shaped by a layer copies the backdrop around it as well, so it
    // has to be drawn whenever that area is damaged.
    return m_data.box.copy().expand(m_data.margin);
}
