#include "GlassRenderer.hpp"

#include <algorithm>
#include <cmath>

#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>

#include "GlassDamage.hpp"
#include "Globals.hpp"
#include "Shaders.hpp"

using namespace LiquidGlass;
using namespace Render::GL;

namespace {
    // A compiled program plus the locations of the uniforms CShader does not
    // know by name.
    struct SProgram {
        SP<CShader>                  shader;
        std::unordered_map<std::string, GLint> uniforms;

        GLint                        operator[](const char* name) const {
            const auto it = uniforms.find(name);
            return it == uniforms.end() ? -1 : it->second;
        }
    };

    struct SPrograms {
        SProgram glass, down, up;
    };

    // Compiled on first use, since the EGL context is only guaranteed to be
    // current while rendering. A failed compile is remembered so it is not
    // retried every frame.
    std::optional<SPrograms> g_programs;
    bool                     g_compileFailed = false;

    std::optional<SProgram>  compile(const char* vert, const char* frag, std::initializer_list<const char*> uniforms) {
        auto shader = makeShared<CShader>();
        // `dynamic` makes a compile error return false instead of aborting
        // the compositor.
        if (!shader->createProgram(vert, frag, true))
            return std::nullopt;

        SProgram program{.shader = shader};
        for (const auto name : uniforms) {
            program.uniforms[name] = glGetUniformLocation(shader->program(), name);
        }
        return program;
    }

    SPrograms* programs() {
        if (g_programs)
            return &*g_programs;
        if (g_compileFailed)
            return nullptr;

        auto glass = compile(Shaders::GLASS_VERT, Shaders::GLASS_FRAG,
                             {"captureOrigin", "captureSize", "boxPos", "boxSize", "radii", "bezelWidth", "bezelProfile", "thickness", "ior", "dispersion", "saturation",
                              "tint", "rimStrength", "rimWidth", "light", "fresnel", "alpha"});
        auto down  = compile(Shaders::KAWASE_VERT, Shaders::KAWASE_DOWN_FRAG, {"uvOffset", "uvScale", "halfpixel"});
        auto up    = compile(Shaders::KAWASE_VERT, Shaders::KAWASE_UP_FRAG, {"halfpixel"});

        if (!glass || !down || !up) {
            g_compileFailed = true;
            LOG(Log::ERR, "[liquid-glass] A shader failed to compile; glass is disabled");
            HyprlandAPI::addNotification(PHANDLE, "[liquid-glass] A shader failed to compile", CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
            return nullptr;
        }

        g_programs = SPrograms{.glass = std::move(*glass), .down = std::move(*down), .up = std::move(*up)};
        return &*g_programs;
    }

    void drawQuad(const SProgram& program) {
        glBindVertexArray(program.shader->getUniformLocation(SHADER_SHADER_VAO));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
    }

    void bindLinear(const SP<Render::ITexture>& tex) {
        g_pHyprOpenGL->setActiveTexture(GL_TEXTURE0);
        tex->bind();
        tex->setTexParameter(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        tex->setTexParameter(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        tex->setTexParameter(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        tex->setTexParameter(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Blurs the `capture` rectangle of `source` (device pixels) with
    // dual Kawase and returns the result, the size of `capture`. Unlike
    // Hyprland's blur it adds no noise, contrast or brightness changes:
    // those belong to the glass shader.
    SP<Render::ITexture> blurCapture(SPrograms& progs, const SP<Render::ITexture>& source, const CBox& capture, const SBlurParams& blur, SGlassBuffers& buffers) {
        const int   passes = blur.passes;
        const float offset = blur.offset;

        auto&     levels = buffers.levels;
        levels.resize(passes + 1);
        for (int i = 0; i <= passes; ++i) {
            const int w = std::max(1, sc<int>(capture.w) >> i);
            const int h = std::max(1, sc<int>(capture.h) >> i);
            if (!levels[i])
                levels[i] = g_pHyprRenderer->createFB("liquid-glass blur");
            if (!levels[i]->alloc(w, h))
                return nullptr;
        }

        CFramebufferBindingGuard bindings{g_pHyprRenderer->glBackend()};
        g_pHyprOpenGL->disableScissor();
        g_pHyprOpenGL->blend(false);

        const Vector2D sourceSize = source->m_size;

        g_pHyprOpenGL->useShader(progs.down.shader);
        progs.down.shader->setUniformInt(SHADER_TEX, 0);
        for (int i = 1; i <= passes; ++i) {
            const bool first = i == 1;
            const auto src   = first ? source : levels[i - 1]->getTexture();
            const auto size  = first ? sourceSize : levels[i - 1]->m_size;

            levels[i]->bind();
            bindLinear(src);
            if (first) {
                glUniform2f(progs.down["uvOffset"], capture.x / sourceSize.x, capture.y / sourceSize.y);
                glUniform2f(progs.down["uvScale"], capture.w / sourceSize.x, capture.h / sourceSize.y);
            } else {
                glUniform2f(progs.down["uvOffset"], 0.F, 0.F);
                glUniform2f(progs.down["uvScale"], 1.F, 1.F);
            }
            glUniform2f(progs.down["halfpixel"], offset * 0.5F / size.x, offset * 0.5F / size.y);
            drawQuad(progs.down);
        }

        g_pHyprOpenGL->useShader(progs.up.shader);
        progs.up.shader->setUniformInt(SHADER_TEX, 0);
        for (int i = passes; i >= 1; --i) {
            const auto size = levels[i]->m_size;
            levels[i - 1]->bind();
            bindLinear(levels[i]->getTexture());
            glUniform2f(progs.up["halfpixel"], offset * 0.5F / size.x, offset * 0.5F / size.y);
            drawQuad(progs.up);
        }

        return levels[0]->getTexture();
    }
}

SGlassStyle LiquidGlass::configStyle() {
    return SGlassStyle{
        .bezelWidth   = sc<float>(config.bezelWidth->value()),
        .bezelProfile = sc<float>(config.bezelProfile->value()),
        .thickness    = sc<float>(config.thickness->value()),
        .ior          = sc<float>(config.ior->value()),
        .dispersion   = sc<float>(config.dispersion->value()),
        .saturation   = sc<float>(config.saturation->value()),
        .tint         = CHyprColor{sc<uint64_t>(config.tint->value())},
        .rimStrength  = sc<float>(config.rimStrength->value()),
        .rimWidth     = sc<float>(config.rimWidth->value()),
        .lightAngle   = sc<float>(config.lightAngle->value()),
        .fresnel      = sc<float>(config.fresnel->value()),
    };
}

SBlurParams LiquidGlass::blurParams(const SGlassStyle& style, float scale) {
    if (!style.blurSigma)
        return {.passes = std::clamp<int>(config.blurPasses->value(), 1, 8), .offset = std::max(0.F, sc<float>(config.blurSize->value()))};

    // A Gaussian is close to zero three sigmas out, so the chain has to reach
    // that far. Use the fewest passes that get there without spreading taps
    // more than MAX_OFFSET texels apart, beyond which they skip over detail
    // and the blur turns blotchy.
    constexpr float MAX_OFFSET = 4.F;
    const float     reach      = 3.F * std::max(0.F, *style.blurSigma) * scale;
    int             passes     = 1;
    while (passes < 8 && 2.F * MAX_OFFSET * sc<float>((1 << passes) - 1) < reach) {
        ++passes;
    }
    return {.passes = passes, .offset = reach / (2.F * sc<float>((1 << passes) - 1))};
}

int LiquidGlass::blurReach(const SBlurParams& blur) {
    // Each down and up pass spreads taps by `offset` texels of a level that
    // is 2^i times coarser, the same bound Hyprland uses for its own blur.
    return sc<int>(std::ceil(2.F * std::max(blur.offset, 1.F) * sc<float>((1 << blur.passes) - 1))) + 2;
}

void LiquidGlass::renderGlass(Render::CRenderContext& ctx, const SGlassDrawData& data) {
    const auto monitor = ctx.m_data.pMonitor.lock();
    if (!monitor || ctx.m_data.damage.empty() || !data.buffers)
        return;

    const float scale = monitor->m_scale;
    CBox        box   = data.box.copy().scale(scale).round();
    ctx.m_data.renderModif.applyToBox(box);
    if (box.w < 1 || box.h < 1)
        return;

    CRegion damage = ctx.m_data.damage.copy().intersect(box);
    if (damage.empty())
        return;

    const auto progs = programs();
    if (!progs)
        return;

    // Read from the same place Hyprland's own blur would: inside a backdrop
    // scope that is the scope's capture, otherwise the target being drawn.
    const auto sourceFB =
        !ctx.m_backdropCaptures.empty() && ctx.m_backdropCaptures.back().framebuffer ? ctx.m_backdropCaptures.back().framebuffer : ctx.m_data.currentFB;
    const auto source = sourceFB ? sourceFB->getTexture() : nullptr;
    if (!source || source->m_size.x < 1 || source->m_size.y < 1)
        return;

    const auto blur    = blurParams(data.style, scale);
    const CBox capture = box.copy().expand(blurReach(blur)).intersection(CBox{{}, source->m_size}).round();
    if (capture.w < 1 || capture.h < 1)
        return;

    // Pixels outside the frame's damage hold the last frame's output, or
    // nothing at all inside a backdrop scope, so a glass that reads them
    // refracts garbage. expandGlassDamage() keeps that from happening as far
    // as it can predict; when it could not, redraw the whole glass next
    // frame. Only once in a row: a glass that is never fully damaged, for
    // example because part of it is off the render target, would otherwise
    // keep the monitor rendering.
    const bool partial = !CRegion{capture}.subtract(ctx.m_data.damage).empty();
    if (partial && !data.buffers->redrawRequested)
        redamageNextFrame(monitor, capture);
    data.buffers->redrawRequested = partial;

    const bool blendWasEnabled = g_pHyprOpenGL->blendEnabled();
    const auto blurred         = blurCapture(*progs, source, capture, blur, *data.buffers);
    if (!blurred) {
        g_pHyprOpenGL->blend(blendWasEnabled);
        return;
    }

    const auto& style = data.style;
    // Convert the tint into the render target's color space, as Hyprland
    // does for its own solid colors.
    const auto  tint     = g_pHyprRenderer->getConvertedColor(ctx, CHyprColor{sc<float>(style.tint.r), sc<float>(style.tint.g), sc<float>(style.tint.b), 1.F});
    const float angle    = style.lightAngle * sc<float>(M_PI) / 180.F;
    const auto  glMatrix = g_pHyprRenderer->projectBoxToTarget(ctx, box);
    const auto& glass    = progs->glass;

    auto        shader = g_pHyprOpenGL->useShader(glass.shader);
    shader->setUniformMatrix3fv(SHADER_PROJ, 1, GL_TRUE, glMatrix.getMatrix());
    shader->setUniformInt(SHADER_TEX, 0);
    glUniform2f(glass["captureOrigin"], sc<float>(capture.x), sc<float>(capture.y));
    glUniform2f(glass["captureSize"], sc<float>(capture.w), sc<float>(capture.h));
    glUniform2f(glass["boxPos"], sc<float>(box.x), sc<float>(box.y));
    glUniform2f(glass["boxSize"], sc<float>(box.w), sc<float>(box.h));
    glUniform4f(glass["radii"], data.radii[0] * scale, data.radii[1] * scale, data.radii[2] * scale, data.radii[3] * scale);
    glUniform1f(glass["bezelWidth"], std::max(0.F, style.bezelWidth) * scale);
    glUniform1f(glass["bezelProfile"], std::max(1.01F, style.bezelProfile));
    glUniform1f(glass["thickness"], style.thickness * scale);
    glUniform1f(glass["ior"], std::max(1.F, style.ior));
    glUniform1f(glass["dispersion"], style.dispersion);
    glUniform1f(glass["saturation"], style.saturation);
    glUniform4f(glass["tint"], tint.r, tint.g, tint.b, std::clamp(sc<float>(style.tint.a), 0.F, 1.F));
    glUniform1f(glass["rimStrength"], style.rimStrength);
    glUniform1f(glass["rimWidth"], std::max(0.F, style.rimWidth) * scale);
    glUniform2f(glass["light"], std::cos(angle), std::sin(angle));
    glUniform1f(glass["fresnel"], std::clamp(style.fresnel, 0.F, 1.F));
    glUniform1f(glass["alpha"], std::clamp(data.alpha, 0.F, 1.F));

    bindLinear(blurred);
    g_pHyprOpenGL->blend(true);
    g_pHyprOpenGL->blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    glBindVertexArray(shader->getUniformLocation(SHADER_SHADER_VAO));
    damage.forEachRect([&ctx](const auto& rect) {
        g_pHyprOpenGL->scissor(ctx, &rect, ctx.m_data.transformDamage);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    });
    glBindVertexArray(0);

    g_pHyprOpenGL->disableScissor();
    blurred->unbind();
    g_pHyprOpenGL->blend(blendWasEnabled);
}

void LiquidGlass::destroyRenderer() {
    g_programs.reset();
    g_compileFailed = false;
}
