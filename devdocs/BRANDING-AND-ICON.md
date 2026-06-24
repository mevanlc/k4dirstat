# Branding & Icon — DirStaq

**Status:** Name decided; icon concept in iteration.
**Context:** The pure-Qt / KDE-removal overhaul (see `PLAN-REPLACE-KDE-WITH-QT.md`) is a large enough break — new toolkit, dropped "K", Qt 6, local-FS-only — to warrant a new app name and identity. This document records the naming decision, its rationale, and the icon design direction so they aren't lost.

---

## 1. Name

**Display name:** **DirStaq**
**Binary / package / `QSettings` app id / eventual repo:** `dirstaq`
**Organization (for `QSettings`):** TBD (keep consistent once chosen).

Lineage: `kdirstat` → `k4dirstat` (KDE 4 fork) → **DirStaq** (pure Qt).

### 1.1 Why DirStaq

- **Keeps "DirStat" legible.** The earlier candidate `qirstat` (a `d→q` glyph rotation of "dirstat") destroyed the most recognizable morpheme — "dir" — and read as a typo. `DirStaq` preserves **DirStat** at a glance and moves the wordplay to a single trailing letter, where it's a wink rather than a wound.
- **The trailing `q` is a triple signal:** Qt (the new toolkit), the coined-brand feel, and a callback to the original `d↔q` rotation idea.
- **"Staq" ≈ "stack" is intentional and on-theme.** The mental model: to compare the sizes of cubes sitting in different rooms with nothing to measure, you bring them into one room and *stack* them. That's almost a verbatim description of a **treemap** — pack/stack tiles by size so they can be compared in one view. ("Stack" also carries pile/heap/mass/mountain connotations — apt for a disk-usage tool.)
- **The CS baggage of "stack" (data structure / "tech stack") is defused by the misspelling.** "Staq" reads as a coined word, not the literal term — the way Flickr/Tumblr/Lyft shed their source words. The `q` break tells the reader "branded name," not "LIFO."

### 1.2 Uniqueness

- `dirstaq` is **highly unique**: a Google check returns essentially nothing, and it matches no known project/package/company/handle in a large web-trained model's memory (whereas `kdirstat`, `k4dirstat`, `qdirstat`, `dirstat` all register immediately). Coined-word uniqueness → clean search results, unambiguous package name.
- **Deliberately distinct from `QDirStat`** — Stefan Hundhammer's (original kdirstat author's) own actively-maintained pure-Qt rewrite. Since DirStaq is also a pure-Qt descendant of the same lineage, avoiding a "Q…DirStat" name is a feature: it prevents "is this *the* QDirStat?" confusion. Differentiate further in the tagline/about copy.

### 1.3 Rename touch points (for Phase 1 of the port)

Thread `dirstaq` / `DirStaq` through:

- `QApplication` `applicationName` / `applicationDisplayName` / `organizationName`
- `QSettings` store (app id + org) — note **clean break** from KDE's `k4dirstatrc`
- Executable / CMake target name
- `.desktop` file (name, exec, icon key)
- Window title and About dialog
- Icon resource names (`QIcon::fromTheme` app-icon name + bundled fallback)
- Man page, README, packaging metadata
- (Eventually) repository name

---

## 2. Icon

### 2.1 Concept

A **3D isometric cube built from variably-sized colored blocks** = a literal **3D treemap**. This is the core metaphor and the thing to preserve: sized blocks packed into a whole = exactly what the app computes and draws. A small **popped-out cube** acts as the focal point, reading as the **selected / drilled-down tile** (a treemap tile that is itself a treemap — the recursive "aha").

The metaphor ties directly to the name: cube of stacked, size-varying blocks ↔ "DirStaq" / treemap.

### 2.2 Iteration history

- **v1 (concept art):** richly subdivided cube with dozens of small blocks and a nested center cube. Striking as hero/splash art, but **far too detailed** — turns to colored mud at 16–32 px and the nested cube vanishes.
- **v2 (current):** simplified to a handful of large color fields with clean seams and one popped focal cube. Much more legible; also reads *less* like a Rubik's cube because block sizes are obviously irregular. Right direction.

### 2.3 Open critiques on v2

1. **Center column is still the busy spot.** The multi-cube stack jutting from the front edge is the most ambiguous region and will collapse at small sizes. Prefer a **single popped cube** as the highlight rather than a small tower.
2. **Right face is a large empty slab** vs. the busier left/top — a single subdividing seam would rebalance it without adding clutter. Legibility wins over detail.
3. **Still an AI raster render** — slightly irregular isometric angles, flat-reading face. Acceptable as concept art; not yet shippable.

### 2.4 The 🔍 Q direction (to explore)

Fuse the cube with a **stylized Q that doubles as a magnifying glass**:

- The cube is the round "bowl" of the **Q**; a short **diagonal handle/tail off the lower-right corner** serves simultaneously as the Q's tail and the magnifier's handle.
- One added stroke carries a **triple pun**: **Q** (DirStaq / Qt) · **🔍** ("find where your disk went / analyze") · the same diagonal as the original `d→q` rotation.
- The popped focal cube can sit **inside the lens** as "the thing you found."
- **Risk:** if the tail is too thin/long, cube+handle reads as a **frying pan or balloon**. Needs a few iterations to find the angle/thickness where "magnifier/Q" clearly wins.

### 2.5 Production requirements

- **Vector redraw (SVG).** Treat the current renders as concept/marketing art; the shipped app icon should be a clean, grid-true SVG so it scales sharply and the small-size simplification is trivial to derive.
- **Responsive size set.** Rich version for ≥128 px; a deliberately **simplified variant** (fewer/bigger blocks, drop the popped detail) for 16/32/48 px where the busy version fails. The port already bundles 16/32/48 + scalable assets.
- **App icon vs. UI icons are separate concerns.** This cube is the *application* identity only. In-app action/toolbar icons come from `QIcon::fromTheme` with a **bundled FOSS fallback set** (e.g. a Breeze/Tango/Papirus subset) so the UI has icons on platforms without a freedesktop icon theme (macOS/Windows). See the port plan, §0/§3.
- **Cross-platform packaging:** macOS `.icns` and (eventual) Windows `.ico` derive from the same SVG masters; Linux/BSD ship the PNG/SVG sizes.

### 2.6 Marketing vs. shipping

- **v1-style rich render** → keep as hero/splash/store/README art.
- **v2 → SVG redraw** → the actual application icon, with the responsive small-size variant.

---

## 3. Quick reference

| Item | Value |
|---|---|
| Display name | **DirStaq** |
| Binary / package / app id | `dirstaq` |
| Predecessor | `k4dirstat` (KDE 4 fork of `kdirstat`) |
| Avoid confusion with | **QDirStat** (separate, actively-maintained Qt rewrite) |
| Icon metaphor | 3D treemap cube of sized blocks + popped focal tile |
| Icon direction to try | 🔍 **Q** = cube-as-bowl + diagonal handle (magnifier/Q/rotation pun) |
| Icon format goal | clean **SVG** masters → responsive PNG/`.icns`/`.ico` |
