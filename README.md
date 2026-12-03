# hyprland-tiny-liquid-glass

A Hyprland plugin that draws liquid glass behind windows: the backdrop is
blurred, refracted through a curved rim and lit along the edge.

Applications need no changes. The plugin picks windows by class and draws the
glass under their surface, so it shows through wherever the window is
translucent. Applications that want glass under parts of their surface, such
as a bar or a menu, can ask for it through a Wayland protocol; see
[Glass for applications](#glass-for-applications).

## Requirements

- Hyprland 0.57. The plugin compiles against Hyprland's internal API, so it
  has to be rebuilt for every Hyprland update, and it refuses to load into a
  Hyprland other than the one it was built against.
- To build it yourself: Hyprland's development headers (`pkg-config hyprland`
  must succeed), `hyprwayland-scanner`, CMake 3.27 or later and a C++23
  compiler.

## Installing

### Fedora

Packages for Fedora 44, 45 and Rawhide are built in the
[celestelove/hyprland-tiny-liquid-glass](https://copr.fedorainfracloud.org/coprs/celestelove/hyprland-tiny-liquid-glass/)
Copr. They are built against Hyprland from the
[lionheartp/Hyprland](https://copr.fedorainfracloud.org/coprs/lionheartp/Hyprland/)
Copr and require that exact Hyprland version, so enable both:

```sh
sudo dnf copr enable lionheartp/Hyprland
sudo dnf copr enable celestelove/hyprland-tiny-liquid-glass
sudo dnf install hyprland-tiny-liquid-glass
```

On Fedora Atomic desktops, add the two `.repo` files from the Copr pages to
`/etc/yum.repos.d/` and run `rpm-ostree install hyprland-tiny-liquid-glass`.

The plugin is installed as `/usr/lib64/hyprland/liquid-glass.so`. When a new
Hyprland reaches the Hyprland Copr, this package holds back the upgrade until
the plugin is rebuilt for it.

### hyprpm

```sh
hyprpm add https://github.com/KernelFreeze/hyprland-tiny-liquid-glass
hyprpm enable liquid-glass
```

hyprpm reads `hyprpm.toml` and rebuilds the plugin when Hyprland updates.

### From source

```sh
cmake -S . -B build
cmake --build build
```

This produces `build/liquid-glass.so`. `cmake --install build` copies it to
the `hyprland` directory under the platform's library directory, such as
`/usr/local/lib64/hyprland`.

## Loading

With a package or a build from source, load the plugin from the Hyprland
config:

```lua
hl.plugin.load("/usr/lib64/hyprland/liquid-glass.so")
```

Hyprland identifies plugins by path, so load it from one path only. If
`ecosystem.enforce_permissions` is on, Hyprland asks before loading a plugin
unless a `plugin` permission rule allows it.

## Configuration

Values live under `plugin.liquid_glass`. Lengths are logical pixels unless the
table says otherwise.

| Option | Default | Meaning |
|---|---|---|
| `enabled` | `true` | Draw glass at all, including glass applications ask for. |
| `match_class` | `^(kitty)$` | Regular expression searched in the window class. |
| `blur_size` | `2` | Spread of each blur pass, in device pixels. |
| `blur_passes` | `2` | Number of blur passes, 1 to 8; each doubles the blur's reach. |
| `bezel_width` | `26` | Width of the curved rim. |
| `bezel_profile` | `2.6` | Superellipse exponent of the rim's profile; 2 is a quarter circle. |
| `thickness` | `38` | Refraction strength. |
| `ior` | `1.5` | Index of refraction. |
| `dispersion` | `0.08` | Index of refraction offset between color channels. |
| `saturation` | `1.15` | Saturation of the backdrop; 1 leaves it unchanged. |
| `tint` | `rgba(ffffff24)` | Color mixed into the backdrop; its alpha is the mix amount. |
| `rim_strength` | `0.55` | Brightness of the light on the edge. |
| `rim_width` | `2.5` | Width of the light on the edge. |
| `light_angle` | `225` | Direction toward the light in degrees, y down; 225 is the top left. |
| `fresnel` | `0.3` | Reflection that grows toward the rim, from 0 to 1. |
| `layer_namespace` | empty | Regular expression searched in layer namespaces; empty matches none. See [Glass beneath layers](#glass-beneath-layers). |
| `layer_alpha_threshold` | `0.5` | Alpha from which a layer's pixels get glass beneath them. |
| `layer_bezel_width` | `-1` | `bezel_width` for layers; negative uses `bezel_width`. |
| `layer_thickness` | `-1` | `thickness` for layers; negative uses `thickness`. |

The glass has its own blur and ignores `decoration.blur`, so Hyprland's noise,
contrast and brightness don't apply to it. More blur passes make it frosted.
A single pass with a wide, thick rim reads as clear glass:

```lua
hl.config({
    plugin = {
        liquid_glass = {
            blur_passes = 1,
            bezel_width = 36,
            thickness = 80,
            dispersion = 0.15,
            saturation = 1.5,
            tint = "rgba(ffffff1a)",
            rim_strength = 1.0,
            rim_width = 2,
            fresnel = 0.5,
        },
    },
})
```

### Setting up a window

The glass is only visible through translucent parts of the window. Hyprland's
blur would blur it a second time, and its border sits on top of the rim, so
turn both off for the same windows. `no_blur` also overrides the blur a client
asks for through `ext-background-effect`, such as kitty's `background_blur`.

```lua
hl.window_rule({
    name = "glass-kitty",
    match = { class = "^(kitty)$" },
    no_blur = true,
    border_size = 0,
})
```

The window's own background should be mostly transparent, for example
`background_opacity 0.2` in `kitty.conf`; the glass's `tint` keeps text
readable.

## Glass for applications

The plugin offers the `tiny_liquid_glass_manager_v1` global, described in
[`protocols/tiny-liquid-glass-v1.xml`](protocols/tiny-liquid-glass-v1.xml). A
client gets a glass object for one of its `wl_surface`s and sends it a list of
panes: rounded rectangles in surface-local coordinates, each with its own
style (blur, rim, refraction, tint, light). The list is double-buffered and
applied on the surface's next commit, so the panes move with the frame that
drew them. The plugin draws the panes beneath the surface, whatever its role:
layer surfaces, toplevels, popups and subsurfaces alike.

The client never sees the pixels behind its surface. Every value it sends is
clamped (blur sigma to 64, lengths to 512, at most 64 panes per surface), and
the protocol has no events, so a client cannot learn whether the glass is
drawn. Sandboxed clients, such as Flatpak applications, don't see the global
at all: Hyprland hides globals it doesn't know from clients of a security
context. Turning `enabled` off stops drawing it everywhere.

Panes added before any `set_style` use the style from the configuration
above. A window whose surface has panes gets them instead of the glass behind
its whole window, even if its class matches `match_class`.

## Glass beneath layers

Shells that don't speak the protocol can still get glass beneath their layer
surfaces. Set `layer_namespace` to match the layers, and the glass covers
wherever a layer's alpha reaches `layer_alpha_threshold`, the way Hyprland's
`ignore_alpha` limits its blur. The shape can be anything the layer draws,
which suits shells that draw their panels as one layer with organic shapes.
For example, for [Caelestia](https://github.com/caelestia-dots/shell):

```lua
hl.config({
    plugin = {
        liquid_glass = {
            layer_namespace = "^caelestia-drawers$",
            layer_alpha_threshold = 0.4,
            layer_bezel_width = 14,
            layer_thickness = 40,
        },
    },
})
```

The layer still draws itself over the glass, so its background has to be
translucent for the glass to show, and the threshold has to stay below the
background's alpha. In Caelestia that alpha is `appearance.transparency.base`
in `shell.json`.

The plugin turns off Hyprland's blur on the layers it puts glass beneath, even
when a layer rule or the shell itself turns it on.

## How it works

Each window gets a decoration in Hyprland's bottom decoration layer, which is
drawn before the window's surface. For windows whose class matches, the
decoration adds a render pass element that:

1. copies what has been drawn so far around the window's box and blurs it
   with dual Kawase (`shaders/kawase_*.frag`), into a chain of framebuffers
   kept per window;
2. draws the window's rounded rectangle with `shaders/glass.frag`, which
   refracts that blur through the rim and adds the tint, Fresnel reflection
   and edge light.

Panes asked for through the protocol are drawn by the same element. The
plugin hooks `CRenderPass::add`, through which every surface enters the
frame, and adds a surface's panes right before the surface itself.

Glass beneath a layer is drawn by the same element, with a different shape.
The layer's alpha is thresholded into a mask and blurred by a Gaussian half
the rim's width. Across a straight edge, the blurred mask is the Gaussian's
cumulative distribution of the distance from the edge, so the shader inverts
it to place each pixel on the rim, and takes the rim's slope from its
gradient. Corners and joins between shapes come out curved instead of
creased. The mask is rebuilt when the layer commits.

The element reports itself as live blur, which keeps Hyprland from culling
what lies beneath it. Before each frame, the plugin checks the monitor's
pending damage, grown the way Hyprland grows damage near anything with live
blur: if it touches a glass or the area its blur reads, the whole box plus
that area is damaged, so the glass is redrawn from a backdrop that was redrawn
first. If a glass is still drawn over partial damage, it is redrawn in full in
the next frame.

Layers are handled differently, because a layer often covers the whole
screen and redrawing all of it for every change nearby would cost every
frame. The glass keeps a copy of what lies beneath the layer and, each frame,
copies in what was redrawn; the rest has not changed, or it would have been
damaged. Glass then only needs redrawing where it can see a change: within
`thickness` plus the blur's reach of it, or within the rim's width for a
change to the layer itself. If a frame changes what lies beneath the glass
without drawing it, for example while a fullscreen window hides the layer,
the copy is refreshed in full the next time.

The shaders are plain GLSL ES 3.0 files, embedded into the plugin at
configure time.

## Limits

- Refraction only moves samples inward, so the glass never shows what lies
  outside its window.
- Corners are circular. Windows with a `rounding_power` other than 2 show a
  slight mismatch between the glass and the window's own corners.
- Any change inside or near the window redraws and reblurs the whole window
  area. A terminal that redraws often pays for that even when nothing behind
  it changed.
- The glass is not drawn into window snapshots, so it disappears during a
  window's closing animation.
- Glass beneath layers ignores buffer transforms and viewport crops, covers
  only the layer's own surface and not its popups or subsurfaces, and needs
  a layer whose buffer is not an external-only texture.
- Monitor transforms, HDR and wide color gamut output are untested.
- Unloading the plugin destroys the glass objects of every client. A client
  that sends a request to one afterwards is disconnected with a protocol
  error.
- A window shared on its own is drawn without the glass behind its whole
  window, but with the panes it asked for, which then refract the empty
  buffer the window is drawn into.

## Screen sharing

The glass samples only what is beneath its window or pane, plus the blur's
reach around it. It is never drawn when a single window is shared, because Hyprland
renders shared windows without decorations. When a whole output is shared,
windows marked `no_screen_share` are covered after compositing, so a glass
next to one can still show a blurred trace of it within the blur's reach, as
Hyprland's own blur does.

## Packaging

`hyprland-tiny-liquid-glass.spec` is an [rpkg](https://pagure.io/rpkg-util)
template. Copr builds it straight from this repository on every push, and
`rpkg local` builds it on a machine with `hyprland-devel` installed.

The release number is the number of commits. A package built for one
Hyprland can't be rebuilt for the next under the same release, because dnf
would not see it as an upgrade, so a new Hyprland needs a new commit, even an
empty one:

```sh
git commit --allow-empty -m "Rebuild for Hyprland 0.58.0"
git push
```

## License

Licensed under either of [Apache License, Version 2.0](LICENSE-APACHE) or
[MIT license](LICENSE-MIT) at your option.
