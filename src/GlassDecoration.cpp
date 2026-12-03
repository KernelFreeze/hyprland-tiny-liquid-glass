#include "GlassDecoration.hpp"

#include <optional>
#include <regex>

#include <hyprland/src/desktop/rule/windowRule/WindowRuleApplicator.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>

#include "GlassPassElement.hpp"
#include "GlassProtocol.hpp"
#include "GlassRenderer.hpp"
#include "Globals.hpp"

using namespace LiquidGlass;

bool LiquidGlass::classMatches(const std::string& appID) {
    // Compiled once per pattern rather than per frame. The config validator
    // rejects invalid patterns, so a failure here means an empty match.
    static std::string               cachedPattern;
    static std::optional<std::regex> cachedRegex;

    const auto                       pattern = config.matchClass->value();
    if (pattern != cachedPattern || !cachedRegex) {
        cachedPattern = pattern;
        try {
            cachedRegex = std::regex{pattern};
        } catch (const std::regex_error&) { cachedRegex.reset(); }
    }

    return cachedRegex && std::regex_search(appID, *cachedRegex);
}

CGlassDecoration::CGlassDecoration(PHLWINDOW window) : IHyprWindowDecoration(window), m_window(window) {}

CGlassDecoration::~CGlassDecoration() {
    damageEntire();

    // The blur chain owns GL objects.
    if (Render::GL::g_pHyprOpenGL) {
        Render::GL::g_pHyprOpenGL->makeEGLCurrent();
        m_buffers.reset();
    }
}

SDecorationPositioningInfo CGlassDecoration::getPositioningInfo() {
    return SDecorationPositioningInfo{
        .policy = DECORATION_POSITION_ABSOLUTE,
        .edges  = DECORATION_EDGE_TOP | DECORATION_EDGE_BOTTOM | DECORATION_EDGE_LEFT | DECORATION_EDGE_RIGHT,
    };
}

void CGlassDecoration::onPositioningReply(const SDecorationPositioningReply& reply) {}

void CGlassDecoration::draw(Render::CRenderContext& ctx, PHLMONITOR monitor, float const& a, const Render::SWindowRenderPresentation& presentation) {
    if (!config.enabled->value())
        return;

    const auto window = m_window.lock();
    if (!validMapped(window) || !classMatches(window->metadata().appID()))
        return;

    if (!window->m_ruleApplicator->decorate().valueOrDefault())
        return;

    // The client asked for glass on parts of the window itself.
    if (surfaceHasGlass(window->wlSurface()->resource()))
        return;

    // A snapshot renders the window alone into an empty buffer, for example
    // for its closing animation. There is no backdrop to refract there, and
    // drawing anyway would bake a dark slab into the snapshot.
    if (ctx.m_renderingSnapshot)
        return;

    const auto pos  = window->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    const auto size = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    CBox       box  = {pos, size};
    box.translate(presentation.workspaceOffset + presentation.floatingOffset - monitor->m_position);
    m_lastBox = CBox{pos, size}.translate(presentation.floatingOffset);

    const float rounding = window->presentation().rounding();
    const auto  style    = configStyle();

    m_lastMonitor = monitor;
    m_lastArea    = {
           .box   = box.copy().scale(monitor->m_scale).round(),
           .reach = blurReach(blurParams(style, monitor->m_scale)),
    };

    g_pHyprRenderer->addPassElement(ctx,
                                    makeUnique<CGlassPassElement>(SGlassDrawData{
                                        .box     = box,
                                        .radii   = {rounding, rounding, rounding, rounding},
                                        .alpha   = a,
                                        .style   = style,
                                        .buffers = m_buffers,
                                    }));
}

eDecorationType CGlassDecoration::getDecorationType() {
    return DECORATION_CUSTOM;
}

void CGlassDecoration::updateWindow(PHLWINDOW window) {
    damageEntire();
}

void CGlassDecoration::damageEntire() {
    if (m_lastBox.w > 0 && m_lastBox.h > 0)
        g_pHyprRenderer->damageBox(m_lastBox);
}

eDecorationLayer CGlassDecoration::getDecorationLayer() {
    return DECORATION_LAYER_BOTTOM;
}

uint64_t CGlassDecoration::getDecorationFlags() {
    return DECORATION_NON_SOLID;
}

std::string CGlassDecoration::getDisplayName() {
    return DISPLAY_NAME;
}

namespace {
    std::vector<WP<CGlassDecoration>> g_decorations;
}

void LiquidGlass::trackDecoration(WP<CGlassDecoration> decoration) {
    g_decorations.emplace_back(std::move(decoration));
}

void LiquidGlass::collectDecorationAreas(PHLMONITOR monitor, std::vector<SGlassArea>& out) {
    std::erase_if(g_decorations, [](const auto& d) { return d.expired(); });

    for (const auto& weak : g_decorations) {
        const auto deco = weak.lock();
        if (!deco || deco->m_lastMonitor.lock() != monitor)
            continue;

        const auto window = deco->m_window.lock();
        if (!validMapped(window) || window->isHidden() || !window->m_workspace || !window->m_workspace->visible())
            continue;
        if (!classMatches(window->metadata().appID()) || surfaceHasGlass(window->wlSurface()->resource()))
            continue;

        out.push_back(deco->m_lastArea);
    }
}
