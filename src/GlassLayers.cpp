#include "GlassLayers.hpp"

#include <algorithm>
#include <cmath>
#include <regex>

#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/Pass.hpp>
#include <hyprland/src/render/pass/SurfacePassElement.hpp>

#include "GlassPassElement.hpp"
#include "GlassProtocol.hpp"
#include "Globals.hpp"

using namespace LiquidGlass;

namespace {
    struct SLayerGlass {
        WP<CWLSurfaceResource> surface;
        PHLLSREF               layer;
        SP<SLayerGlassState>   state   = makeShared<SLayerGlassState>();
        SP<SGlassBuffers>      buffers = makeShared<SGlassBuffers>();

        struct {
            CHyprSignalListener commit;
            CHyprSignalListener destroy;
        } listeners;
    };

    std::vector<UP<SLayerGlass>> g_layers;

    // The compiled `layer_namespace`, rebuilt when the setting changes.
    struct {
        std::string               pattern;
        std::optional<std::regex> regex;
    } g_namespace;

    bool namespaceMatches(const std::string& ns) {
        const std::string pattern = config.layerNamespace->value();
        if (pattern != g_namespace.pattern) {
            g_namespace.pattern = pattern;
            g_namespace.regex.reset();
            // The setting's validator has already rejected invalid patterns.
            if (!pattern.empty()) {
                try {
                    g_namespace.regex.emplace(pattern);
                } catch (const std::regex_error&) {}
            }
        }
        return g_namespace.regex && std::regex_search(ns, *g_namespace.regex);
    }

    SLayerGlass* glassFor(const SP<CWLSurfaceResource>& surface, const PHLLS& layer) {
        const auto it = std::ranges::find_if(g_layers, [&](const auto& g) { return g->surface == surface; });
        if (it != g_layers.end())
            return it->get();

        auto glass     = makeUnique<SLayerGlass>();
        glass->surface = surface;
        glass->layer   = layer;

        const auto raw          = glass.get();
        raw->listeners.commit  = surface->m_events.commit.listen([raw] { raw->state->maskDirty = true; });
        raw->listeners.destroy = surface->m_events.destroy.listen([raw] { std::erase_if(g_layers, [raw](const auto& g) { return g.get() == raw; }); });

        return g_layers.emplace_back(std::move(glass)).get();
    }
}

void LiquidGlass::queueLayerGlass(Render::CRenderPass* pass, CSurfacePassElement& element, FRenderPassAdd add) {
    auto&      data  = element.m_data;
    const auto layer = data.pLS;
    if (!layer || !data.mainSurface || data.popup || !data.surface || !data.texture)
        return;
    // Sampling an external texture needs a different sampler type.
    if (data.texture->m_type != Render::TEXTURE_RGBA && data.texture->m_type != Render::TEXTURE_RGBX)
        return;
    if (!namespaceMatches(layer->m_namespace) || surfaceHasGlass(data.surface))
        return;
    // As for windows: a snapshot has no backdrop to refract.
    if (g_pHyprRenderer->context().m_renderingSnapshot)
        return;

    const auto monitor = data.pMonitor.lock();
    if (!monitor || monitor->m_scale <= 0)
        return;

    const auto glass = glassFor(data.surface, layer);
    auto       style = configStyle();
    if (const float bezel = config.layerBezelWidth->value(); bezel >= 0.F)
        style.bezelWidth = bezel;
    if (const float thickness = config.layerThickness->value(); thickness >= 0.F)
        style.thickness = thickness;
    const auto scale = monitor->m_scale;
    const CBox box   = element.getTexBox();

    // The glass reads the backdrop up to `thickness` away, through a blur
    // that reaches further still.
    const int reach = sc<int>(std::ceil(style.thickness * scale)) + 2 + blurReach(blurParams(style, scale));

    auto&     state = *glass->state;
    state.area      = {.box = box.copy().scale(scale).round(), .reach = reach};
    state.spread    = reach + sc<int>(std::ceil(style.bezelWidth * scale));

    const auto  hlSurface = Desktop::View::CWLSurface::fromResource(data.surface);
    const float alpha     = data.alpha * data.fadeAlpha * (hlSurface ? hlSurface->m_alphaModifier * hlSurface->m_overallOpacity : 1.F);

    // The glass replaces Hyprland's blur, which the layer would draw over
    // it. Shells such as Caelestia turn their layers' blur on themselves, so
    // a layer rule is not enough.
    data.blur = false;

    add(pass,
        makeUnique<CGlassPassElement>(SGlassDrawData{
            .box          = box,
            .alpha        = alpha,
            .style        = style,
            .buffers      = glass->buffers,
            .shapeTexture = data.texture,
            .layer        = glass->state,
            .margin       = sc<float>(reach) / scale,
        }));
}

void LiquidGlass::expandLayerGlassDamage(PHLMONITOR monitor, CRegion& damage) {
    for (const auto& glass : g_layers) {
        auto& state = *glass->state;
        if (state.monitor != monitor)
            continue;

        // The last frame changed what the glass reads without drawing it,
        // for example while a fullscreen window hid the layer, so the copy
        // of the backdrop missed that change.
        if (state.expectDraw && !state.drawn)
            state.backdropValid = false;
        state.expectDraw = false;
        state.drawn      = false;

        const auto layer = glass->layer.lock();
        if (!layer || !layer->mapped() || layer->isHiddenByFullscreen(monitor))
            continue;

        const auto area     = state.area.box.copy().expand(state.area.reach).round();
        auto       touching = damage.copy().intersect(area);
        if (touching.empty())
            continue;

        state.expectDraw = true;
        touching.expand(state.spread).intersect(area);
        damage.add(touching);
        monitor->m_damage.damage(touching);
    }
}

void LiquidGlass::destroyLayerGlass() {
    g_layers.clear();
}
