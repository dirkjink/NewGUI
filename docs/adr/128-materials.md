# ADR-128: Materials behind menus

**Status:** Accepted  
**Date:** 2026-12-05  
**Deciders:** Maintainer  
**Related:** ADR-114 (round corners and shadow), ADR-115 (menu shadow), specification 18.20

## Context

macOS draws its menus as a material: what lies behind the menu shows through, blurred and tinted (Liquid Glass on
macOS 26). The macOS look drew them opaque in the measured color, since NewGUI draws every pixel itself and the blur
of what lies behind a window is the window system's: an application cannot read the pixels of other windows. AppKit
gives it as a view, `NSVisualEffectView`, which shows the material behind the window's other views.

A menu's popup is already a transparent window of its own when the look rounds menus (ADR-114), cleared transparent
before the menu is drawn; the look's shadow lies in it around the menu (ADR-115), and under its edges.

## Decision

**A look may want a material behind its menus; where the platform has materials, the window system draws it behind
the transparent popup, and the look draws the menu translucently over it.**

```cpp
enum class Material : std::uint8_t { Menu };

struct MaterialArea { gfx::Rect rect; float radius; Material material; };   // platform
class PlatformWindow { virtual void SetMaterials(const std::vector<MaterialArea>&); };   // ignored by default
class Platform { virtual bool HasMaterials() const; };                                   // false by default

struct DrawContext { …; bool materials = false; };                         // and DrawEnvironment
class ControlLook {                                                         // interface version 22
    virtual std::optional<gfx::Color> MaterialTint(Material, const Palette&) const;    // std::nullopt
};
```

- **Popup:** a menu's popup gets the material when the platform has transparent windows and materials and the look
  gives a tint for `Material::Menu`. The popup is then transparent, asks for the menu's rectangle with the menu's
  corner radius, and is drawn with `DrawContext::materials`: the look draws its menu background in the tint, the menu
  frame and its scrollers fill nothing opaque (the scrollers fill the tint).
- **Shadow:** the look's shadow (ADR-115) stays, drawn with `DrawContext::materials`: the look then keeps it beside
  the menu, since under it, it would show through the material. (First the window system cast the shadow instead;
  on the desktop, 2026-12-05, macOS 26 drew it with a dark rim of 1 pt, light in dark windows, which its menus do not
  have, while the look's measured shadow matches theirs.)
- **macOS:** macOS 26's `NSGlassEffectView` (regular, looked up at run time, its corner radius the area's), else
  `NSVisualEffectView`s (`NSVisualEffectMaterialMenu`, blending behind the window, always active, masked to the
  corner radius), below SDL's view in the window's content view; no shadow of the window system. Compared with
  macOS's menus on the desktop (2026-12-05), the glass came closest; the menu material was denser and grey.
  The area says whether the window draws dark (`MaterialArea::dark`, from its palette), and the view takes that
  appearance: NewGUI's scheme may differ from the system's, and the material followed the system's (desktop test,
  2026-12-05: a light menu material under white text). `NGUI_MATERIAL` picks another view for comparing them
  (`glass-clear`, `menu`, `popover`, `hud`, `sheet`).
- **Elsewhere:** no materials (`HasMaterials()` false); the look draws as before.

Recorded in specification 18.20.

## Consequences

**Positive:**

- Menus of the macOS look can be macOS's glass, with the window system's blur and the look's shadow.
- Haiku's looks, and every platform without materials, are unchanged.

**Negative:**

- Plugins built for interface version 21 are refused (L12) and must be rebuilt.
- What the material looks like is the window system's; a look can only tint it, and tests cannot see it (only that
  it is asked for, and the tint).

**Neutral:**

- Only menus for now. A material inside an opaque window (a sidebar) needs the window's pixels made translucent
  there after its parents drew opaquely, which the canvas cannot yet (it has no replacing blend mode).
