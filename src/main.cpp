#define WLR_USE_UNSTABLE

#include <algorithm>
#include <regex>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>

#include "GlassDamage.hpp"
#include "GlassDecoration.hpp"
#include "GlassLayers.hpp"
#include "GlassProtocol.hpp"
#include "GlassRenderer.hpp"
#include "Globals.hpp"

using namespace LiquidGlass;

// Do not change this function: Hyprland compares it against its own API
// version before calling PLUGIN_INIT.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

static void addDecoration(PHLWINDOW window) {
    if (std::ranges::any_of(window->presentation().decorations(), [](const auto& d) { return d->getDisplayName() == CGlassDecoration::DISPLAY_NAME; }))
        return;

    auto decoration = makeShared<CGlassDecoration>(window);
    trackDecoration(decoration);
    HyprlandAPI::addWindowDecoration(PHANDLE, window, std::move(decoration));
}

static std::expected<void, std::string> validateRegex(const Config::STRING& pattern) {
    try {
        std::regex{pattern};
    } catch (const std::regex_error& e) { return std::unexpected(std::string{"not a valid regular expression: "} + e.what()); }
    return {};
}

static void registerConfig() {
    using namespace Config::Values;

    config.enabled    = makeShared<CBoolValue>("plugin:liquid_glass:enabled", "Draw glass behind matching windows", true);
    config.matchClass = makeShared<CStringValue>("plugin:liquid_glass:match_class", "Regular expression matched against the window class", "^(kitty)$",
                                                 SStringValueOptions{.validator = validateRegex});
    config.blurSize   = makeShared<CFloatValue>("plugin:liquid_glass:blur_size", "Spread of each blur pass, in device pixels", 2.F, SFloatValueOptions{.min = 0.F});
    config.blurPasses = makeShared<CIntValue>("plugin:liquid_glass:blur_passes", "Number of blur passes; each doubles the blur's reach", 2,
                                              SIntValueOptions{.min = 1, .max = 8});
    config.bezelWidth = makeShared<CFloatValue>("plugin:liquid_glass:bezel_width", "Width of the curved rim, in logical pixels", 26.F, SFloatValueOptions{.min = 0.F});
    config.bezelProfile =
        makeShared<CFloatValue>("plugin:liquid_glass:bezel_profile", "Superellipse exponent of the rim: 2 is a quarter circle", 2.6F, SFloatValueOptions{.min = 1.01F, .max = 16.F});
    config.thickness   = makeShared<CFloatValue>("plugin:liquid_glass:thickness", "Refraction strength, in logical pixels", 38.F, SFloatValueOptions{.min = 0.F});
    config.ior         = makeShared<CFloatValue>("plugin:liquid_glass:ior", "Index of refraction", 1.5F, SFloatValueOptions{.min = 1.F, .max = 4.F});
    config.dispersion  = makeShared<CFloatValue>("plugin:liquid_glass:dispersion", "Index of refraction offset between color channels", 0.08F,
                                                 SFloatValueOptions{.min = 0.F, .max = 0.5F});
    config.saturation  = makeShared<CFloatValue>("plugin:liquid_glass:saturation", "Saturation of the backdrop; 1 keeps it unchanged", 1.15F, SFloatValueOptions{.min = 0.F});
    config.tint        = makeShared<CColorValue>("plugin:liquid_glass:tint", "Color mixed into the backdrop; its alpha is the mix amount", 0x24ffffff);
    config.rimStrength = makeShared<CFloatValue>("plugin:liquid_glass:rim_strength", "Brightness of the light caught on the edge", 0.55F, SFloatValueOptions{.min = 0.F});
    config.rimWidth    = makeShared<CFloatValue>("plugin:liquid_glass:rim_width", "Width of the light caught on the edge, in logical pixels", 2.5F, SFloatValueOptions{.min = 0.F});
    config.lightAngle  = makeShared<CFloatValue>("plugin:liquid_glass:light_angle", "Direction toward the light in degrees, y down: 225 is the top left", 225.F);
    config.fresnel     = makeShared<CFloatValue>("plugin:liquid_glass:fresnel", "Reflection that grows toward the rim, from 0 to 1", 0.3F,
                                                 SFloatValueOptions{.min = 0.F, .max = 1.F});
    config.layerNamespace = makeShared<CStringValue>("plugin:liquid_glass:layer_namespace", "Regular expression matched against layer namespaces; empty matches none", "",
                                                     SStringValueOptions{.validator = validateRegex});
    config.layerAlphaThreshold = makeShared<CFloatValue>("plugin:liquid_glass:layer_alpha_threshold", "Alpha from which a layer's pixels get glass beneath them", 0.5F,
                                                         SFloatValueOptions{.min = 0.F, .max = 1.F});
    config.layerBezelWidth = makeShared<CFloatValue>("plugin:liquid_glass:layer_bezel_width", "bezel_width for layers; negative uses bezel_width", -1.F);
    config.layerThickness  = makeShared<CFloatValue>("plugin:liquid_glass:layer_thickness", "thickness for layers; negative uses thickness", -1.F);

    for (const auto& value : std::initializer_list<SP<IValue>>{config.enabled, config.matchClass, config.blurSize, config.blurPasses, config.bezelWidth, config.bezelProfile, config.thickness, config.ior,
                                                                 config.dispersion, config.saturation, config.tint, config.rimStrength, config.rimWidth, config.lightAngle,
                                                                 config.fresnel, config.layerNamespace, config.layerAlphaThreshold,
                                                                 config.layerBezelWidth, config.layerThickness}) {
        HyprlandAPI::addConfigValueV2(PHANDLE, value);
    }
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    // The plugin uses Hyprland's internal headers, whose layout changes
    // between builds, so it must run against the exact build it was compiled
    // with.
    const std::string HASH        = __hyprland_api_get_hash();
    const std::string CLIENT_HASH = __hyprland_api_get_client_hash();
    if (HASH != CLIENT_HASH) {
        HyprlandAPI::addNotification(PHANDLE, "[liquid-glass] Built against different Hyprland headers than the running Hyprland; rebuild the plugin",
                                     CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
        throw std::runtime_error("[liquid-glass] Version mismatch");
    }

    registerConfig();
    HyprlandAPI::reloadConfig();

    static auto onOpen      = Event::bus()->m_events.window.open.listen([](PHLWINDOW window) { addDecoration(window); });
    static auto onPreRender = Event::bus()->m_events.render.pre.listen([](PHLMONITOR monitor) { expandGlassDamage(monitor); });

    // Without the hook, the protocol would accept panes and never draw them.
    if (hookRenderPass())
        g_protocol = makeUnique<CGlassProtocol>(&tiny_liquid_glass_manager_v1_interface, 1, "TinyLiquidGlass");
    else
        HyprlandAPI::addNotification(PHANDLE, "[liquid-glass] Could not hook the renderer; glass requested by applications is disabled", CHyprColor{1.0, 0.6, 0.2, 1.0},
                                     5000);

    for (const auto& window : Desktop::windowState()->windows()) {
        if (window->isHidden() || !validMapped(window))
            continue;
        addDecoration(window);
    }

    return {"liquid-glass", "Liquid glass behind Hyprland windows", "Celeste Peláez", "0.1.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    // Pass elements queued for the next frame hold pointers into this
    // library's code.
    g_pHyprRenderer->context().m_pass.removeAllOfType("CLiquidGlassPassElement");
    cancelPendingRedamage();

    if (g_protocol) {
        g_protocol->destroyAllResources();
        g_protocol.reset();
    }

    Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    destroyLayerGlass();
    destroyRenderer();
}
