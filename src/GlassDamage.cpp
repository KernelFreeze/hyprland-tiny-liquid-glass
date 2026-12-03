#include "GlassDamage.hpp"

#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/render/Renderer.hpp>

#include "GlassLayers.hpp"
#include "Globals.hpp"

using namespace LiquidGlass;

namespace {
    struct SRedamage {
        PHLMONITORREF monitor;
        // Global, in logical pixels.
        CBox box;
    };

    std::vector<SRedamage>       g_redamage;
    UP<SEventLoopDoLaterLock>    g_redamageLater;
    bool                         g_redamageQueued = false;

    void                         flushRedamage() {
        g_redamageQueued = false;
        for (const auto& [monitor, box] : std::exchange(g_redamage, {})) {
            if (monitor)
                g_pHyprRenderer->damageBox(box);
        }
    }
}

void LiquidGlass::expandGlassDamage(PHLMONITOR monitor) {
    if (!monitor || !config.enabled->value() || !monitor->m_damage.hasChanged())
        return;

    CRegion damage = monitor->m_damage.getBufferDamage(1);
    expandLayerGlassDamage(monitor, damage);

    std::vector<SGlassArea> areas;
    collectDecorationAreas(monitor, areas);
    collectProtocolAreas(monitor, areas);
    if (areas.empty())
        return;

    std::vector<bool> expanded(areas.size(), false);

    // Damaging one glass in full can bring the next one within reach, so
    // repeat until nothing changes. Each round expands at least one glass.
    for (bool changed = true; changed;) {
        changed = false;

        // CRenderPass::render() grows the damage near live blur by the blur
        // radius, then by another 1.5 times the radius. It only does that for
        // damage on elements with live blur, which are not known yet, so
        // this grows all of it: the price is redrawing a glass in full more
        // often than needed.
        CRegion grown = damage.copy();
        g_pHyprRenderer->expandBlurDamage(grown, 2.5F);

        for (size_t i = 0; i < areas.size(); ++i) {
            if (expanded[i])
                continue;

            const auto full = areas[i].box.copy().expand(areas[i].reach).round();
            if (grown.copy().intersect(full).empty())
                continue;

            expanded[i] = true;
            changed     = true;
            damage.add(full);
            monitor->m_damage.damage(full);
        }
    }
}

void LiquidGlass::redamageNextFrame(PHLMONITOR monitor, const CBox& deviceArea) {
    if (!monitor || monitor->m_scale <= 0)
        return;

    // Damaging the monitor now would land in the frame being rendered, which
    // has already planned its damage, so wait for the frame to finish.
    g_redamage.push_back({monitor, deviceArea.copy().scale(1.F / monitor->m_scale).translate(monitor->m_position)});
    if (!g_redamageQueued) {
        g_redamageQueued = true;
        g_redamageLater  = g_pEventLoopManager->doLaterLock(flushRedamage);
    }
}

void LiquidGlass::cancelPendingRedamage() {
    g_redamageLater.reset();
    g_redamage.clear();
    g_redamageQueued = false;
}
