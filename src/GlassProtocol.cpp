#include "GlassProtocol.hpp"

#include <algorithm>
#include <cmath>

#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/plugins/HookSystem.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/Pass.hpp>
#include <hyprland/src/render/pass/SurfacePassElement.hpp>

#include "GlassLayers.hpp"
#include "GlassPassElement.hpp"
#include "Globals.hpp"

using namespace LiquidGlass;

namespace {
    // Limits on what a client can ask for. They keep a client from making
    // the compositor allocate huge blur chains or spend a frame on thousands
    // of panes, and keep the shader's inputs in the range it was written for.
    constexpr size_t MAX_PANES     = 64;
    constexpr float  MAX_BLUR      = 64.F;
    constexpr float  MAX_LENGTH    = 512.F;
    constexpr float  MAX_RIM_WIDTH = 64.F;

    float            fixedArg(wl_fixed_t value, float min, float max) {
        const auto v = sc<float>(wl_fixed_to_double(value));
        return std::clamp(v, min, max);
    }

    CHyprColor colorFromRGBA(uint32_t rgba) {
        return CHyprColor{((rgba >> 24) & 0xFF) / 255.F, ((rgba >> 16) & 0xFF) / 255.F, ((rgba >> 8) & 0xFF) / 255.F, (rgba & 0xFF) / 255.F};
    }

    // The largest blur reach among the panes, in logical pixels.
    float logicalReach(const std::vector<SPane>& panes) {
        int reach = 0;
        for (const auto& pane : panes) {
            reach = std::max(reach, blurReach(blurParams(pane.style, 1.F)));
        }
        return sc<float>(reach);
    }

    // Damages a box given in a monitor's device pixels.
    void damageDeviceBox(const PHLMONITOR& monitor, const CBox& box) {
        if (monitor && monitor->m_scale > 0)
            g_pHyprRenderer->damageBox(box.copy().scale(1.F / monitor->m_scale).translate(monitor->m_position));
    }
}

CGlassSurface::CGlassSurface(SP<CTinyLiquidGlassSurfaceV1> resource, SP<CWLSurfaceResource> surface) : m_surface(surface), m_resource(std::move(resource)) {
    if (!good())
        return;

    // Both the destroy request and the client going away end up here.
    m_resource->setDestroy([this](CTinyLiquidGlassSurfaceV1*) { release(); });
    m_resource->setOnDestroy([this](CTinyLiquidGlassSurfaceV1*) { release(); });

    m_resource->setClear([this](CTinyLiquidGlassSurfaceV1*) {
        if (!m_surface)
            return;
        m_pending.clear();
        m_pendingChanged = true;
    });

    m_resource->setSetStyle([this](CTinyLiquidGlassSurfaceV1*, wl_fixed_t blur, wl_fixed_t bezelWidth, wl_fixed_t bezelProfile, wl_fixed_t thickness, wl_fixed_t ior,
                                   wl_fixed_t dispersion, wl_fixed_t saturation, uint32_t tint, wl_fixed_t rimStrength, wl_fixed_t rimWidth, wl_fixed_t lightAngle,
                                   wl_fixed_t fresnel) {
        m_styleSet = true;
        m_style    = SGlassStyle{
               .blurSigma    = fixedArg(blur, 0.F, MAX_BLUR),
               .bezelWidth   = fixedArg(bezelWidth, 0.F, MAX_LENGTH),
               .bezelProfile = fixedArg(bezelProfile, 1.01F, 16.F),
               .thickness    = fixedArg(thickness, 0.F, MAX_LENGTH),
               .ior          = fixedArg(ior, 1.F, 4.F),
               .dispersion   = fixedArg(dispersion, 0.F, 0.5F),
               .saturation   = fixedArg(saturation, 0.F, 4.F),
               .tint         = colorFromRGBA(tint),
               .rimStrength  = fixedArg(rimStrength, 0.F, 4.F),
               .rimWidth     = fixedArg(rimWidth, 0.F, MAX_RIM_WIDTH),
               .lightAngle   = sc<float>(std::fmod(wl_fixed_to_double(lightAngle), 360.0)),
               .fresnel      = fixedArg(fresnel, 0.F, 1.F),
        };
    });

    m_resource->setAddPane([this](CTinyLiquidGlassSurfaceV1* r, wl_fixed_t x, wl_fixed_t y, wl_fixed_t w, wl_fixed_t h, wl_fixed_t tl, wl_fixed_t tr, wl_fixed_t br,
                                  wl_fixed_t bl) {
        if (w < 0 || h < 0 || tl < 0 || tr < 0 || br < 0 || bl < 0) {
            r->error(TINY_LIQUID_GLASS_SURFACE_V1_ERROR_INVALID_PANE, "Pane with a negative size or radius");
            return;
        }
        if (m_pending.size() >= MAX_PANES) {
            r->error(TINY_LIQUID_GLASS_SURFACE_V1_ERROR_TOO_MANY_PANES, std::format("More than {} panes", MAX_PANES));
            return;
        }
        if (!m_surface)
            return;

        m_pending.push_back(SPane{
            .box   = {wl_fixed_to_double(x), wl_fixed_to_double(y), wl_fixed_to_double(w), wl_fixed_to_double(h)},
            .radii = {fixedArg(tl, 0.F, MAX_LENGTH), fixedArg(tr, 0.F, MAX_LENGTH), fixedArg(br, 0.F, MAX_LENGTH), fixedArg(bl, 0.F, MAX_LENGTH)},
            .style = m_styleSet ? m_style : configStyle(),
        });
        m_pendingChanged = true;
    });

    m_listeners.commit  = surface->m_events.commit.listen([this] { onCommit(); });
    m_listeners.destroy = surface->m_events.destroy.listen([this] {
        damage();
        m_panes.clear();
        m_buffers.clear();
        m_drawn.clear();
        if (!m_resource)
            g_protocol->destroyGlass(this);
    });
}

void CGlassSurface::release() {
    // This runs from a handler stored in the resource, which dropping the
    // last reference destroys along with the wl_resource; only members of
    // this object are touched after it.
    m_resource.reset();

    // Removal is double-buffered: the panes go with the next commit.
    m_pending.clear();
    m_pendingChanged = true;
    if (!m_surface)
        g_protocol->destroyGlass(this);
}

bool CGlassSurface::good() const {
    return m_resource && m_resource->resource();
}

void CGlassSurface::onCommit() {
    if (!m_pendingChanged)
        return;

    // The old panes have to go wherever they were drawn, and the new ones
    // need their whole box redrawn before the first frame shows them.
    damage();

    m_panes          = std::exchange(m_pending, {});
    m_pendingChanged = false;
    m_buffers.resize(m_panes.size());
    for (auto& buffers : m_buffers) {
        if (!buffers)
            buffers = makeShared<SGlassBuffers>();
    }

    damage();

    if (!m_resource)
        g_protocol->destroyGlass(this);
}

void CGlassSurface::damage() {
    for (const auto& [monitor, area] : m_drawn) {
        damageDeviceBox(monitor.lock(), area.box.copy().expand(area.reach));
    }

    const auto hlSurface = Desktop::View::CWLSurface::fromResource(m_surface.lock());
    if (!hlSurface)
        return;
    if (const auto box = hlSurface->getSurfaceBoxGlobal(); box.has_value())
        g_pHyprRenderer->damageBox(box->copy().expand(logicalReach(m_panes)));
}

CGlassProtocol::CGlassProtocol(const wl_interface* iface, const int& ver, const std::string& name) : IWaylandProtocol(iface, ver, name) {}

void CGlassProtocol::bindManager(wl_client* client, void* data, uint32_t ver, uint32_t id) {
    const auto manager = m_managers.emplace_back(makeUnique<CTinyLiquidGlassManagerV1>(client, ver, id)).get();
    if (!manager->resource()) {
        wl_client_post_no_memory(client);
        m_managers.pop_back();
        return;
    }

    manager->setOnDestroy([this](CTinyLiquidGlassManagerV1* m) { std::erase_if(m_managers, [m](const auto& p) { return p.get() == m; }); });
    manager->setDestroy([this](CTinyLiquidGlassManagerV1* m) { std::erase_if(m_managers, [m](const auto& p) { return p.get() == m; }); });
    manager->setGetGlass([this](CTinyLiquidGlassManagerV1* m, uint32_t id, wl_resource* surface) { getGlass(m, id, surface); });
}

void CGlassProtocol::getGlass(CTinyLiquidGlassManagerV1* manager, uint32_t id, wl_resource* surfaceResource) {
    const auto surface = CWLSurfaceResource::fromResource(surfaceResource);

    if (const auto existing = glassFor(surface)) {
        if (existing->m_resource) {
            manager->error(TINY_LIQUID_GLASS_MANAGER_V1_ERROR_GLASS_EXISTS, "The surface already has a glass object");
            return;
        }
        // The previous object was destroyed, but its panes are still waiting
        // for a commit to remove them. The new object starts without panes.
        destroyGlass(existing);
    }

    auto resource = makeShared<CTinyLiquidGlassSurfaceV1>(manager->client(), manager->version(), id);
    if (!resource->resource()) {
        manager->noMemory();
        return;
    }

    m_glasses.emplace_back(makeUnique<CGlassSurface>(std::move(resource), surface));
}

CGlassSurface* CGlassProtocol::glassFor(const SP<CWLSurfaceResource>& surface) const {
    if (!surface)
        return nullptr;
    const auto it = std::ranges::find_if(m_glasses, [&](const auto& g) { return g->m_surface == surface; });
    return it == m_glasses.end() ? nullptr : it->get();
}

void CGlassProtocol::destroyGlass(CGlassSurface* glass) {
    std::erase_if(m_glasses, [glass](const auto& g) { return g.get() == glass; });
}

void CGlassProtocol::destroyAllResources() {
    // The generated wrappers destroy their wl_resource when they are
    // destroyed, without calling back into the glass.
    m_glasses.clear();
    m_managers.clear();
}

bool LiquidGlass::surfaceHasGlass(const SP<CWLSurfaceResource>& surface) {
    if (!g_protocol)
        return false;
    const auto glass = g_protocol->glassFor(surface);
    return glass && !glass->m_panes.empty();
}

void LiquidGlass::collectProtocolAreas(PHLMONITOR monitor, std::vector<SGlassArea>& out) {
    if (!g_protocol)
        return;

    for (const auto& glass : g_protocol->m_glasses) {
        if (glass->m_panes.empty())
            continue;

        // Panes stay listed while their surface is visible, see
        // expandGlassDamage(). A window's surface is visible while its
        // workspace is; other surfaces while they are mapped.
        const auto hlSurface = Desktop::View::CWLSurface::fromResource(glass->m_surface.lock());
        const auto view      = hlSurface ? hlSurface->view() : nullptr;
        if (!view || !view->mapped())
            continue;
        if (const auto window = Desktop::View::CWindow::fromView(view);
            window && (window->isHidden() || !window->m_workspace || !window->m_workspace->visible()))
            continue;

        for (const auto& [drawnOn, area] : glass->m_drawn) {
            if (drawnOn.lock() == monitor)
                out.push_back(area);
        }
    }
}

namespace {
    CFunctionHook* g_renderPassAddHook = nullptr;

    // Queues the panes of the surface an element draws, right before it.
    void queuePanes(Render::CRenderPass* pass, CSurfacePassElement& element, FRenderPassAdd add) {
        auto&      data  = element.m_data;
        const auto glass = g_protocol->glassFor(data.surface);
        if (!glass || glass->m_panes.empty())
            return;

        // As for windows: a snapshot has no backdrop to refract.
        if (g_pHyprRenderer->context().m_renderingSnapshot)
            return;

        const auto monitor = data.pMonitor.lock();
        const auto size    = data.surface->m_current.size;
        if (!monitor || size.x < 1 || size.y < 1)
            return;

        // Where the surface lands on the monitor, in logical pixels. A
        // window that is being resized is drawn stretched, so the panes are
        // scaled with it.
        const CBox  texBox = element.getTexBox();
        const float sx     = texBox.w / size.x;
        const float sy     = texBox.h / size.y;

        const auto  hlSurface = Desktop::View::CWLSurface::fromResource(data.surface);
        const float alpha     = data.alpha * data.fadeAlpha * (hlSurface ? hlSurface->m_alphaModifier * hlSurface->m_overallOpacity : 1.F);

        std::erase_if(glass->m_drawn, [&](const auto& d) { return d.monitor.lock() == monitor; });

        const CBox surfaceBox = {{}, size};
        for (size_t i = 0; i < glass->m_panes.size(); ++i) {
            const auto& pane  = glass->m_panes[i];
            const auto  local = pane.box.intersection(surfaceBox);
            if (local.w <= 0 || local.h <= 0)
                continue;

            const CBox box = {texBox.x + local.x * sx, texBox.y + local.y * sy, local.w * sx, local.h * sy};
            const auto r   = std::min(sx, sy);

            glass->m_drawn.push_back({
                .monitor = monitor,
                .area    = {.box = box.copy().scale(monitor->m_scale).round(), .reach = blurReach(blurParams(pane.style, monitor->m_scale))},
            });

            add(pass,
                makeUnique<CGlassPassElement>(SGlassDrawData{
                    .box     = box,
                    .radii   = {pane.radii[0] * r, pane.radii[1] * r, pane.radii[2] * r, pane.radii[3] * r},
                    .alpha   = alpha,
                    .style   = pane.style,
                    .buffers = glass->m_buffers[i],
                }));
        }
    }

    // Every surface Hyprland draws, of windows, layers, popups and
    // subsurfaces alike, enters the frame through CRenderPass::add() as a
    // CSurfacePassElement. Adding the panes just before it puts them beneath
    // the surface and above whatever was drawn before it. The other entry
    // point, IHyprRenderer::addPassElement(), is inlined into most callers,
    // so hooking it would miss them.
    void hkRenderPassAdd(Render::CRenderPass* pass, UP<IPassElement>&& element) {
        const auto add = rc<FRenderPassAdd>(g_renderPassAddHook->m_original);

        if (element && element->type() == EK_SURFACE && config.enabled->value()) {
            auto& surface = *sc<CSurfacePassElement*>(element.get());
            if (g_protocol && !g_protocol->m_glasses.empty())
                queuePanes(pass, surface, add);
            queueLayerGlass(pass, surface, add);
        }

        add(pass, std::move(element));
    }
}

bool LiquidGlass::hookRenderPass() {
    // Searched by the mangled name: findFunctionsByName() matches substrings
    // of it, and its demangled names depend on which nm Hyprland finds.
    constexpr auto MANGLED = "_ZN6Render11CRenderPass3addEON9Hyprutils6Memory14CUniquePointerI12IPassElementEE";

    const auto     matches = HyprlandAPI::findFunctionsByName(PHANDLE, MANGLED);
    for (const auto& match : matches) {
        if (match.signature != MANGLED)
            continue;

        g_renderPassAddHook = HyprlandAPI::createFunctionHook(PHANDLE, match.address, rc<void*>(&hkRenderPassAdd));
        if (g_renderPassAddHook && g_renderPassAddHook->hook())
            return true;

        LOG(Log::ERR, "[liquid-glass] Could not hook {}", match.signature);
        return false;
    }

    LOG(Log::ERR, "[liquid-glass] Render::CRenderPass::add not found among {} candidates", matches.size());
    for (const auto& match : matches) {
        LOG(Log::ERR, "[liquid-glass]   candidate {} ({})", match.signature, match.demangled);
    }
    return false;
}
