# Treemap Tile Colors — Current State, Architecture, and Roadmap

**Status:** Design + reference. Covers how the treemap colors its tiles today,
the seam that makes the color algorithm pluggable, the two shipped schemes
(**Classic** and **QDirStat**), and the planned evolution toward a modern,
user-customizable color system.

---

## 1. How a tile gets its color (the pipeline)

Every treemap tile derives its pixels from a single **base color** plus
cushion shading. The base color is the only scheme-specific part; the shading
math is shared.

```
KTreemapTile::paint()                         (ktreemaptile.cpp)
  └─ cushion shading on?  ── yes ─▶ renderCushion()
                                      └─ QColor base = parentView()->tileColor(file)   // ← the seam
                                         shade each pixel: rgb *= cosa(lightModel) + ambient
                          ── no  ─▶ setBrush(parentView()->tileColor(file)); drawRect()
```

- `KTreemapView::tileColor(KFileInfo*)` (`ktreemapview.cpp`) is the **one entry
  point** that maps a file to a base `QColor`.
- `renderCushion()` takes that base color and multiplies each RGB channel by a
  per-pixel lighting coefficient derived from the cushion surface polynomial,
  then adds ambient light. So **the scheme only chooses the base hue**; bright/
  dark gradients are identical across schemes.
- Directories never go through `tileColor()` in cushion mode (they are drawn as
  a plain rect); in non-cushion mode they use `dirFillColor()`. So the color
  scheme effectively governs **file** tiles.

This is why a new color scheme is cheap: implement one function that returns a
`QColor` for a `KFileInfo*`, and the rest of the treemap is unchanged.

---

## 2. The seam: `ColorScheme`

`tileColor()` is a dispatcher over an enum:

```cpp
// ktreemapview.h
enum ColorScheme { ClassicColors, QDirStatColors };

// ktreemapview.cpp
QColor KTreemapView::tileColor(KFileInfo *file) {
  switch (_colorScheme) {
  case QDirStatColors: return qdirstatTileColor(file);
  case ClassicColors:
  default:             return classicTileColor(file);
  }
}
```

`_colorScheme` is read in `KTreemapView::readConfig()` from the `Treemaps`
config group:

```ini
[Treemaps]
ColorScheme=classic     ; or "qdirstat" (case-insensitive; default "classic")
```

Config lives in the app's QSettings INI (`~/.config/dirstaq/dirstaq.ini` on
Linux/macOS). There is no settings-dialog control yet — this is intentionally a
config-file-first feature (see Roadmap §6).

Adding a third scheme = add an enum value, a `xxxTileColor()` method, a
`switch` case, and a string in `readConfig()`.

---

## 3. Scheme A — Classic (default)

`classicTileColor()` is the original KDirStat algorithm, preserved verbatim:

- Take the suffix = everything after the **first** `.` in the name
  (`foo.tar.bz2` → `tar.bz2`).
- Walk a long hard-coded `if (ext == "...")` chain, trying progressively
  shorter suffixes (`tar.bz2`, then `bz2`).
- A handful of case-sensitive checks first (`~`, `bak`, `c`, `cpp`, `o`, …),
  then case-insensitive ones for the rest.
- Special cases after the suffix loop: shared libs via regex `lib.*\.so.*`,
  the literal name `core`, and the executable bit (`S_IXUSR`) → magenta.
- **Fallback: `Qt::white`.**

Representative classic colors:

| Color | Examples |
|---|---|
| `Qt::blue` | `c cpp cc h hpp` · `html htm txt doc pdf` |
| orange `#ffa000` | `o lo a la rpm dll` · `lib*.so*` |
| `Qt::green` | `tar.gz tgz bz2 gz zip arj` |
| `Qt::cyan` | `png jpg gif tif bmp xpm` · `ps` |
| `Qt::yellow` | `wav mp3` · `jar` (`#ffff00`) |
| lime `#a0ff00` | `avi mov mpg mpeg wmv` |
| `Qt::red` | `~ bak` · `core` |
| `Qt::magenta` | `exe com` · executable bit |
| navy `#00007f` | `db sqlite sql` |
| white | **everything unrecognized** |

The weaknesses that motivate the roadmap: it is hard-coded, not configurable,
case logic is ad-hoc, and it has no rules for many modern types (`md`, `svg`,
`rs`, `go`, `ts`, `webp`, `zst`, `mkv`, `flac`, …) — all of which fall through
to white.

---

## 4. Scheme B — QDirStat

`qdirstatTileColor()` is a baked-in port of QDirStat's **MIME category** model
(`~/p/gh/qdirstat`, `MimeCategorizer` / `MimeCategory`). Instead of one flat
table, files belong to named **categories**, each owning a color and a set of
patterns.

Matching algorithm (mirrors `MimeCategorizer::category()`):

1. suffix = everything after the first `.`.
2. Look up a **case-sensitive** suffix map, then a **case-insensitive** one.
3. Shorten the suffix (`tar.bz2` → `bz2`) and retry until a hit or empty.
4. If still no hit, test a short list of **wildcard patterns** against the whole
   name (`moc_*.cpp`, `lib*.so.*`, …).
5. Symlinks → blue (mandatory category), executables (`S_IXUSR`) → magenta.
6. **Fallback: `Qt::white`.**

The baked-in default categories (subset of QDirStat's defaults; note
`Qt::green` is the Qt enum `rgb(0,128,0)`):

| Category | Color | Example patterns |
|---|---|---|
| Junk | red | `~ bak core` |
| Compressed Archives | green `0,128,0` | `7z jar rar rpm tar.gz tar.xz tgz zip` |
| Uncompressed Archives | olive `128,128,0` | `tar cpio` |
| Compressed Files | green | `bz2 gz lz lzo xz zst` |
| Images | cyan | `gif jpg png svg tiff webp xpm` |
| Uncompressed Images | red | `bmp pnm ppm xcf` |
| Videos | lime `#a0ff00` | `avi mkv mov mp4 mpeg webm wmv` |
| Music | yellow | `flac mp3 ogg opus wav wma` |
| Documents | blue | `doc pdf txt html md odt xlsx csv tex xml` |
| Source Files | cyan (cs) | `c cpp h py js php java cmake` |
| Object/Generated | orange `#ffa000` (cs) | `o lo moc pyc` · `moc_*.cpp ui_*.cpp` |
| Libraries | orange `#ffa000` | `dll so` · `lib*.so.* lib*.a` |
| Executables | magenta | `S_IXUSR` bit |
| Symlinks | blue | (any symlink) |

(cs = case-sensitive suffix.)

Differences you can see vs Classic on a real tree: `md`/`svg`/`webp`/`zst`/
`mkv`/`flac`/`go`/`rs`-style modern types are **colored** under QDirStat but
**white** under Classic; `jar` is green (archive) here vs yellow in Classic.

What is **not** yet ported: reading QDirStat's on-disk config
(`~/.config/QDirStat/QDirStat-mime.conf`, groups `[MimeCategory_NN]` with keys
`Name`, `Color`, `PatternsCaseInsensitive`, `PatternsCaseSensitive`), the full
default set, and the per-category config UI. The current port hard-codes a
representative default set.

---

## 5. Implementation notes / invariants

- Both schemes return only a **base** color; never pre-shade. Cushion shading
  and `ensureContrast()` run afterward regardless of scheme.
- Suffix extraction must stay "after the **first** dot" to keep multi-part
  suffixes (`tar.bz2`) working; both schemes shorten left-to-right.
- The fallback is `Qt::white` in both schemes — keep it that way so unmatched
  files read as neutral and the cushion gradient still shows.
- The QDirStat maps are built once via function-local `static` initializers
  (GUI-thread only; no locking needed).
- `QRegExp` (via `Core5Compat`) is used for wildcard patterns to match the
  existing classic code; if/when the project drops `Core5Compat`, migrate both
  schemes to `QRegularExpression` with `wildcardToRegularExpression()`.

---

## 6. Roadmap

Ordered roughly by effort/sequence. Each step is independent of the cushion
pipeline (§1) — they only change what `tileColor()` returns.

### 6.1 Modernize the default Classic map
Low effort, high payoff: add rules for common modern suffixes that currently
fall through to white (`md rst svg webp avif heic zst mkv flac opus rs go ts
tsx jsx kt swift toml yaml yml json lock wasm`, …). Keep it data-driven — even
within Classic, replace the `if`-chain with a `static` suffix→color table so
additions are one line.

### 6.2 User-customizable maps via config files
Promote the hard-coded tables to a config-file format. Two viable shapes:

- **Native:** extend our `[Treemaps]` / a new `[TreemapColors]` group with
  `Suffix\<ext\>=#rrggbb` style keys, or category groups.
- **QDirStat-compatible:** read `[MimeCategory_NN]` groups (`Name`, `Color`,
  `PatternsCaseInsensitive`, `PatternsCaseSensitive`) so users can drop in a
  QDirStat `*-mime.conf`. This pairs naturally with §4 — the QDirStat scheme
  becomes "defaults + user overrides" instead of baked-in only.

Resolution order when present: user file → built-in defaults → fallback white.

### 6.3 Settings-dialog UI
Eventually expose category/color editing in the Settings dialog (QDirStat has
`MimeCategoryConfigPage` as a reference: a category list, a color well, and
case-sensitive/insensitive pattern editors, with a live treemap preview). This
is the last step precisely because the config-file layer (§6.2) does the real
work; the UI is just an editor over it.

### 6.4 Algorithmic color chooser
A third scheme for trees full of types no map covers. Idea: derive a stable
color from the file's **extension or MIME type** by hashing.

- Hash the lowercased suffix (or MIME string) with a stable 64-bit hash, take
  ~24 bits of entropy.
- **Do not** map those 24 bits straight to RGB — random RGB yields muddy,
  low-contrast, sometimes-near-white tiles that fight the cushion shading.
  Instead map into **HSV**: hue from the hash (full 0–360° wheel), with
  saturation and value constrained to a legible band (e.g. S ∈ [0.45, 0.85],
  V ∈ [0.55, 0.85]). This guarantees vivid, distinguishable, non-white tiles.
- Properties: deterministic (same type → same color across runs/sessions),
  zero-config, and visually groups identical types automatically.
- Optional refinements: reserve specific hues for a few well-known classes,
  quantize hue into N buckets to avoid near-duplicate hues, or seed the hash so
  users can "shuffle" the palette.
- Fits the same seam: add `AlgorithmicColors` to the enum and a
  `hashTileColor()` returning the HSV-derived `QColor`.

### 6.5 Full QDirStat parity
If desired, port QDirStat's complete default category set and its config file
loader so "QDirStat mode" is faithful and round-trips real QDirStat configs.

---

## 7. Quick reference — where things live

| Concern | Location |
|---|---|
| Color seam / dispatcher | `KTreemapView::tileColor()` — `ktreemapview.cpp` |
| Classic algorithm | `KTreemapView::classicTileColor()` |
| QDirStat algorithm + baked defaults | `KTreemapView::qdirstatTileColor()` |
| Scheme enum | `KTreemapView::ColorScheme` — `ktreemapview.h` |
| Config read | `KTreemapView::readConfig()` (`[Treemaps] ColorScheme`) |
| Cushion shading (consumes base color) | `KTreemapTile::renderCushion()` — `ktreemaptile.cpp` |
| QDirStat reference impl | `~/p/gh/qdirstat/src/MimeCategorizer.{cpp,h}`, `MimeCategory.{cpp,h}`, `MimeCategoryConfigPage.{cpp,h}` |
