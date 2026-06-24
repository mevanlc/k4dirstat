# Plan: Replace KDE Frameworks with pure Qt

**Status:** Draft / proposal
**Goal:** Remove all KDE Frameworks 5 (KF5) and Extra CMake Modules (ECM) dependencies from k4dirstat so it builds and runs against **pure Qt only** (Qt 5, with an eye toward Qt 6 compatibility), with no `find_package(KF5)` / `find_package(ECM)`.

---

## 1. Why / scope

k4dirstat is a Qt Widgets desktop application that currently depends on a fairly large slice of KF5:
KXmlGui, KIO, KConfig (+ KConfigXT codegen), KCoreAddons (`KAboutData`), KI18n, KIconThemes, KJobWidgets, KDocTools, KColorScheme/KConfigWidgets, KWidgetsAddons.

Removing KDE buys us:

- A much lighter dependency tree (just Qt), easier to package on non-KDE distros, macOS, and Windows.
- A path to Qt 6.
- Removal of dead/legacy code paths (feedback mailer, pacman, KDE3-era XMLGUI artifacts).

The cost is that **KIO** does real work here (remote directory listing, trash/delete with undo, "open with" application launching). Those are the hard parts and get their own sections below.

This document is the migration map: an inventory of every KDE touch point, the chosen Qt replacement, a phased execution order, and the risks/decisions that need sign-off.

---

## 2. Current KDE dependency inventory

### 2.1 Build system

`CMakeLists.txt` (top level):

```cmake
find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_KDE_MODULE_DIR})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings)
include(FeatureSummary)
find_package(Qt5 REQUIRED COMPONENTS Widgets)
find_package(KF5 REQUIRED COMPONENTS CoreAddons I18n DocTools XmlGui KIO JobWidgets IconThemes)
find_package(ZLIB)
```

`src/CMakeLists.txt`:

```cmake
qt5_add_resources(UI_RCC k4dirstatui.qrc)
kconfig_add_kcfg_files(k4dirstat_SRCS settings.kcfgc)   # KConfigXT codegen
target_link_libraries(k4dirstat KF5::XmlGui KF5::KIOCore
    KF5::KIOWidgets KF5::I18n KF5::IconThemes
    ${QT_QTGUI_LIBS} ${ZLIB_LIBRARIES})
install(FILES k4dirstat.kcfg DESTINATION ${KCFG_INSTALL_DIR})
```

Sub-CMakeLists referencing KDE machinery:
- `doc/en/CMakeLists.txt` → `kdoctools_create_handbook(index.docbook ...)` (KDocTools / docbook handbook).
- `po/CMakeLists.txt` → gettext `msgfmt` based `.po` install (this part is plain gettext, not strictly KDE, but tied to the KI18n translation model).
- `icons/CMakeLists.txt` → `ecm_install_icons` (needs checking; ECM helper).

### 2.2 Source-level KDE usage (the real work)

Total source: ~11.6k LOC across `src/*.cpp` / `src/*.h`. KDE usage by subsystem:

| KDE API | Files | Role | Qt replacement (summary) |
|---|---|---|---|
| `KXmlGuiWindow` + `setupGUI()` + `k4dirstatui.rc` XMLGUI | `k4dirstat.{h,cpp}` | main window, menus, toolbars, context menus | `QMainWindow` + hand-built `QMenuBar`/`QToolBar`/`QMenu` |
| `KActionCollection` / `actionCollection()` | `k4dirstat.cpp`, `kcleanup*.{h,cpp}` | action registry + shortcut config | plain `QAction` members + `QMenu::addAction` |
| `KStandardAction` | `k4dirstat.cpp`, `kdirstatsettings.cpp` | standard Open/Quit/Prefs/Help actions | `QAction` with `QKeySequence::StandardKey` + themed icons |
| `KToggleAction` | `k4dirstat.{h,cpp}` | "show treemap" toggle | `QAction` with `setCheckable(true)` |
| `KRecentFilesAction` | `k4dirstat.{h,cpp}` | recent-dirs menu | custom recent-files helper backed by `QSettings` |
| `KConfig` / `KConfigGroup` / `KSharedConfig` | `k4dirstat.cpp`, `kcleanup.cpp`, `kdirtree.cpp`, `kdirtreeview.cpp`, `ktreemapview.cpp`, `kdirstatsettings.cpp`, `kactivitytracker.h` | all persisted settings (window state, colors, cleanups, treemap params) | `QSettings` (INI format, app/org name) via a thin wrapper |
| KConfigXT: `k4dirstat.kcfg` + `settings.kcfgc` → generated `Settings` singleton | referenced where `Settings::self()` is used | typed settings singleton (3 entries: bg color, fg color, val_time) | hand-written `Settings` singleton over `QSettings`, or fold into the wrapper |
| `KConfigDialog`/`KPageDialog`-style settings UI | `kdirstatsettings.{h,cpp}` (already `QDialog`!) | multi-page preferences | already `QDialog` + custom paging — minor cleanup only |
| **`KIO` (listDir/stat/UDSEntry)** + `KFileItem` | `kdirreadjob.{h,cpp}`, `kdirinfo.{h,cpp}`, `kfileinfo.{h,cpp}` | **remote** directory reading (local already uses `lstat`/`readdir`) | see §5 — drop remote, or shell to `gio`/keep behind a flag |
| **`KIO` trash/delete + `FileUndoManager`** + `KIO::CopyJob` | `kstdcleanup.cpp` | move-to-trash, hard delete, copy, undo | `QFile::moveToTrash` (Qt 5.15+), `QFile::remove`, `QDir::removeRecursively`, `QFile::copy` (undo dropped or reimplemented) |
| **`KIO::ApplicationLauncherJob`** + `JobUiDelegate` | `k4dirstat.cpp` (`cleanupOpenWith`) | "open with…" app chooser/launch | `QDesktopServices::openUrl` and/or an `xdg`/`open` shell-out; app-chooser UI is the gap |
| `KMessageBox` | `k4dirstat.cpp`, `kcleanup.cpp`, `kdirstatsettings.cpp` | warnings/confirmations | `QMessageBox` |
| `KLocalizedString` / `i18n()` (~180 call sites) + `I18N_NOOP` | nearly every file | translations | `tr()` / `QObject::tr()` / `QCoreApplication::translate`, Qt Linguist `.ts` |
| `KAboutData` + `aboutKDE` + `KHelpClient` | `main.cpp`, `k4dirstat.cpp`, `kdirstatsettings.cpp` | about box, "About KDE", help invocation | custom About `QMessageBox`/dialog; `QDesktopServices` for help URL; drop "About KDE" |
| `KColorScheme` | `kdirtreeview.cpp` (`ActiveBackground`), default colors | theme-derived default colors | `QPalette` roles (`QPalette::Base`, etc.) |
| `KColorButton` | `kdirstatsettings.{h,cpp}` | color picker buttons in prefs | small custom `QPushButton` that opens `QColorDialog` |
| `KUrlRequesterDialog` | `kdirstatsettings.cpp` | URL entry in prefs | `QInputDialog`/`QFileDialog` |
| `KIconLoader` / `KIconEngine` / `KIconTheme` | `k4dirstat.cpp`, `kdirtreeview.cpp` | icons | `QIcon::fromTheme` (+ bundled fallback icons in a `.qrc`) |
| `KToolInvocation` | `kdirstatsettings.cpp`, `k4dirstat.cpp` | launch help/browser/mail | `QDesktopServices::openUrl` |
| `kRestoreMainWindows` / KDE session mgmt | `main.cpp` | KDE session restore | drop (Qt session mgmt is optional; likely just remove) |

### 2.3 Resource / packaging files

- `src/k4dirstatui.rc` — KDE3-era XMLGUI menu/toolbar layout (DOCTYPE points at `/opt/kde3/...`). Defines `MenuBar`, `ToolBar`, and two context menus by action name. **Becomes dead** once menus are hand-built; delete with the `.qrc` entry.
- `src/k4dirstatui.qrc` — only ships the `.rc`; delete or repurpose for fallback icons.
- `src/k4dirstat.kcfg` + `src/settings.kcfgc` — KConfigXT; replaced by hand-written settings.
- `src/k4dirstat.desktop` — freedesktop `.desktop` file; **keep** (not KDE-specific), maybe drop KDE-only keys.
- `icons/` — app icons; keep, but switch install away from `ecm_install_icons` if used.
- `po/*.po` (12 languages) + `po/k4dirstat.pot` + `Messages.sh` + `.tx/` (Transifex) — gettext translation catalogs tied to KI18n. Migrating to Qt Linguist (`.ts`) means **abandoning or converting** the existing translations (see §6, a real decision point).
- `doc/en/index.docbook` — KDE docbook handbook via KDocTools; replace with plain HTML/Markdown help or drop.

---

## 3. Target architecture (pure Qt)

- **Window:** `QMainWindow` directly. Menus/toolbars/context-menus constructed in code from a single `setupActions()` + `setupMenus()` pair. Each former XMLGUI `<Action name="...">` becomes an explicit `QAction*` added to the right `QMenu`/`QToolBar`. The two context menus (`treeViewContextMenu`, `treemapContextMenu`) are built once and `exec()`-ed at the cursor.
- **Actions:** plain `QAction` members on the window / on `KCleanup`. Standard ones get `QKeySequence::Open`, `::Quit`, `::Preferences`, `::HelpContents`, etc. and `QIcon::fromTheme("document-open")`-style icons.
- **Settings:** one `Settings` facade over `QSettings` (org/app set in `main()`), replacing both `KSharedConfig::openConfig()->group(...)` call sites and the KConfigXT `Settings` singleton. Group names map 1:1 to `QSettings` groups ("Directory Reading", "Exclude", "Treemaps", "Preferences", window-state group). Colors stored as `QColor` strings.
- **Dialogs:** `kdirstatsettings.*` is *already* a `QDialog` subclass with its own paging — only KDE widgets inside it (`KColorButton`, `KUrlRequesterDialog`, `KStandardGuiItem`, `KMessageBox`) need swapping.
- **i18n:** `tr()` everywhere; build `.ts` with `lupdate`, ship `.qm`, load via `QTranslator` in `main()`.
- **Icons:** `QIcon::fromTheme` with a bundled fallback theme (`.qrc`) so the app still has icons on platforms without a freedesktop icon theme.

---

## 4. Execution phases

Ordered to keep the tree compiling at the end of each phase wherever possible. Each phase ends with `cmake --build` + a manual smoke test.

### Phase 0 — Baseline & safety net
- Build the current KF5 version; capture a working screenshot/behavior list (open dir, scan, treemap, cleanups, trash, prefs, recent files) as the regression checklist.
- Add a `devdocs/` note of the exact KF5 versions in the current toolchain.
- Decide the contentious items up front (see §6): **remote KIO support**, **trash/undo semantics**, **translations**.

### Phase 1 — Build system de-KDE-ification (scaffolding)
- New `CMakeLists.txt`: drop `find_package(ECM)` and the `KDE*` includes; replace with plain `Qt5 Widgets` (+ later `LinguistTools`). Keep `ZLIB`.
- Replace KDE install-dir variables (`XDG_APPS_INSTALL_DIR`, `KCFG_INSTALL_DIR`, `HTML_INSTALL_DIR`) with `GNUInstallDirs`.
- Temporarily keep KF5 link/include lines so the tree still builds; this phase only proves the non-KDE CMake skeleton works alongside.
- Replace `kconfig_add_kcfg_files` / `qt5_add_resources` wiring as the corresponding code is ported (later phases).

### Phase 2 — i18n shim
- Replace `i18n(...)` → `tr(...)` (context-by-context; many are in non-`QObject` scopes and need `QObject::tr` or a translation context). `I18N_NOOP` → `QT_TR_NOOP`.
- Remove `KLocalizedString` includes and `setApplicationDomain`.
- Add `QTranslator` loading in `main.cpp`.
- Defer actual catalog conversion to §6; ship English-only first if needed.
- *Rationale for early placement:* it's mechanical, touches every file, and unblocks deleting the KI18n dependency.

### Phase 3 — Settings (`QSettings`)
- Introduce `Settings` facade. Port every `KSharedConfig::openConfig()->group("X")` + `KConfigGroup` read/write to it.
- Replace the KConfigXT `Settings::self()` singleton (3 entries) with the facade; delete `k4dirstat.kcfg`, `settings.kcfgc`, and the `kconfig_add_kcfg_files` call.
- Port `KColorScheme`-derived defaults to `QPalette`.
- Window geometry/state: replace KDE auto-save with `QMainWindow::saveState/restoreState` + `saveGeometry/restoreGeometry` via `QSettings`.

### Phase 4 — Actions, menus, window (drop XMLGUI)
- Convert `k4dirstat` from `KXmlGuiWindow` → `QMainWindow`.
- Replace `setupGUI()` + `.rc` with explicit `QMenuBar`/`QToolBar`/`QMenu` construction mirroring `k4dirstatui.rc` exactly (file/actions/treemap/settings/report/help menus + main toolbar + 2 context menus).
- Replace `KActionCollection` registration in `k4dirstat.cpp` and `kcleanupcollection.cpp` with direct `QAction` ownership.
- Replace `KStandardAction`, `KToggleAction`, `KRecentFilesAction`, `KStandardGuiItem`, `KHelpMenu`/`aboutKDE` with Qt equivalents (custom recent-files helper; custom About dialog).
- Delete `k4dirstatui.rc` + `.qrc` entry.

### Phase 5 — Dialogs & misc widgets
- `kdirstatsettings.cpp`: swap `KColorButton` → custom color button, `KUrlRequesterDialog` → `QFileDialog`/`QInputDialog`, `KMessageBox` → `QMessageBox`, `KToolInvocation` → `QDesktopServices`.
- `KMessageBox` everywhere else (`k4dirstat.cpp`, `kcleanup.cpp`) → `QMessageBox`.
- Icons: `KIconLoader`/`KIconEngine` → `QIcon::fromTheme` + fallback `.qrc`.

### Phase 6 — KIO replacement (the hard part — see §5)
- **6a. Cleanups (`kstdcleanup.cpp`):** trash/delete/copy via `QFile`/`QDir`. Decide undo policy.
- **6b. Open-with (`k4dirstat.cpp`):** `QDesktopServices::openUrl` + decision on app-chooser UI.
- **6c. Directory reading (`kdirreadjob.cpp`):** decide on remote support (drop vs. `gio` shell-out). Local path already uses `lstat`/`readdir` and stays.
- Remove `KFileItem`/`KIO::UDSEntry` usage from `kdirinfo`/`kfileinfo`; those constructors that take a `KFileItem` get a local-stat-based replacement.

### Phase 7 — Final teardown
- Remove all remaining `KF5::*` from `target_link_libraries`; delete leftover `#include <k*.h>`.
- Drop KDocTools handbook (`doc/en/index.docbook`) → plain help, or remove the help action's docbook target.
- Clean `Messages.sh`, `.tx/`, and reconcile `po/` with the §6 decision.
- Update `.desktop`, README, packaging notes.
- Full regression pass against the Phase 0 checklist. Verify a build with **no KF5/ECM present** on the system.

### Phase 8 (optional, follow-up) — Qt 6
- With KDE gone, the remaining blockers to Qt 6 are Qt5→Qt6 API changes (`QString` overloads, container changes, `qmake`/cmake module renames). Track separately.

---

## 5. KIO — the hard problem (detail)

KIO is the only place where "just use Qt" isn't a clean 1:1. Three sub-problems:

### 5.1 Remote directory reading (`KioDirReadJob` in `kdirreadjob.cpp`)
Uses `KIO::listDir`, `KIO::stat`, `KIO::UDSEntryList`, `KFileItem` to scan **non-local** URLs (e.g. `smb://`, `ftp://`). Local scanning (`KLocalDirReadJob`) already uses raw `lstat`/`readdir` and is **unaffected**.

Options (needs a decision — §6):
- **(A) Drop remote support.** k4dirstat is overwhelmingly used on local disks. Removes `KioDirReadJob` entirely; `openURL` only accepts local paths. Simplest, biggest KIO win. **Recommended.**
- **(B) Shell out to `gio`/`gvfs`** for remote listing. Keeps the feature without KIO but adds a runtime dependency and a lot of parsing code.
- **(C) Keep KIO only for this one path** behind an optional `find_package(KF5KIO QUIET)` — contradicts the "pure Qt" goal; not recommended.

### 5.2 Trash / delete / copy + undo (`kstdcleanup.cpp`)
Current: `KIO::trash`, `KIO::DeleteOrTrashJob`, `KIO::CopyJob`, `KIO::FileUndoManager` (records trash for undo).

Replacements:
- Move to trash → **`QFile::moveToTrash()`** (Qt 5.15+, cross-platform). Good fit.
- Hard delete → `QFile::remove` / `QDir(path).removeRecursively()`.
- Copy (compress-subtree etc. use copy?) → `QFile::copy` or shell-out to the cleanup command (cleanups are user shell commands anyway).
- **Undo** (`FileUndoManager`) → **no direct Qt equivalent.** Decision: drop undo, or implement a minimal "remember last trash op" using the freedesktop trash spec. **Recommend dropping undo** (rely on the OS trash for recovery).
- Confirmation dialogs that KIO showed automatically must become explicit `QMessageBox` prompts.

### 5.3 "Open with…" (`cleanupOpenWith` in `k4dirstat.cpp`)
Current: `KIO::ApplicationLauncherJob` shows the KDE app chooser and launches.

Replacements:
- Simple "open in default app" → `QDesktopServices::openUrl(QUrl::fromLocalFile(path))`. Trivial.
- The **app-chooser UI** ("open *with* a chosen app") has no Qt equivalent. Options: shell out to `xdg-mime`/platform open-with, build a minimal chooser by parsing `.desktop` files, or **reduce the feature to "open with default app"** and drop the chooser. **Recommend** default-app open on first cut; revisit chooser if users complain.

---

## 6. Decisions needed before / during work

These change the amount of code written. Flagging for explicit sign-off:

1. **Remote URL scanning (KIO listDir):** drop entirely (recommended) vs. keep via `gio` shell-out.
2. **Trash undo:** drop `FileUndoManager` undo (recommended) vs. reimplement against freedesktop trash spec.
3. **"Open with" chooser:** reduce to default-app open (recommended) vs. reimplement an app chooser.
4. **Translations:** the 12 existing gettext `.po` catalogs cannot be reused directly by Qt Linguist.
   - (a) **Abandon** existing translations, start fresh `.ts` (English-only ship, community re-translates). Simplest.
   - (b) **Convert** `.po` → `.ts` (`lconvert` can read `.po`); viable but msgids must match the new `tr()` source strings exactly, which they won't after `i18n→tr` reformatting — so expect heavy fuzzy-matching cleanup.
   - Recommendation: (b) as a best-effort one-shot `lconvert`, accept fuzzies, ship English as the guaranteed-correct baseline.
5. **Docbook handbook:** drop (recommended; replace Help→Contents with an online URL or short HTML) vs. convert to Qt Help.
6. **Qt version target:** stay on Qt 5 for this migration (recommended — smaller diff) and do Qt 6 as a separate follow-up, vs. jump straight to Qt 6.
7. **Min Qt version:** `QFile::moveToTrash` needs **Qt 5.15**. Confirm that's an acceptable floor (it is current/LTS).

---

## 7. Risks & gotchas

- **Behavioral parity of menus/shortcuts:** XMLGUI gave standard KDE shortcuts and the "Configure Shortcuts/Toolbars" dialogs for free. Hand-built menus lose runtime shortcut customization — acceptable, but call it out in release notes.
- **`KColorScheme` default colors** differ from `QPalette`; default tree colors may shift slightly. Verify against the config screenshots.
- **Icon availability** on non-freedesktop platforms — must bundle a fallback icon set or buttons/menus render iconless.
- **`KFileItem` semantics** (mime detection, owner lookup `KIO::stat` owner) used in `kfileinfo`/`kdirinfo` — local replacements via `QFileInfo`/`QMimeDatabase` and `stat()` `st_uid` → `getpwuid`.
- **Session management** (`kRestoreMainWindows`) removal: ensure `main.cpp` startup path is clean without it.
- **`po/` + `.tx/` Transifex** workflow dies with gettext; update contributor docs.
- Many `i18n()` sites are in static/global scope (`main.cpp` `description[]`, `KAboutData`) — `tr()` needs a `QObject` context or `QCoreApplication::translate("ctx", ...)`.

---

## 8. File-by-file change checklist

| File | KDE removed | Work |
|---|---|---|
| `CMakeLists.txt` | ECM, KF5, KDE includes, kcfg/docbook install vars | rewrite to Qt5 + GNUInstallDirs |
| `src/CMakeLists.txt` | `kconfig_add_kcfg_files`, KF5 links, `.qrc`(rc) | Qt5 links, LinguistTools, fallback-icon qrc |
| `src/main.cpp` | `KAboutData`, `KLocalizedString`, `kRestoreMainWindows` | `QApplication` metadata, `QTranslator`, custom about data |
| `src/k4dirstat.{h,cpp}` | `KXmlGuiWindow`, `KActionCollection`, `KStandardAction`, `KToggleAction`, `KRecentFilesAction`, `KMessageBox`, `KIO::ApplicationLauncherJob`, `KIconLoader`, `KHelpClient`, `KConfig*` | `QMainWindow`, hand-built menus/toolbars, recent-files helper, open-with via `QDesktopServices`, `QSettings` |
| `src/kcleanup.{h,cpp}` | `KActionCollection`, `KConfig*`, `KMessageBox` | `QAction`, `Settings` facade, `QMessageBox` |
| `src/kcleanupcollection.{cpp,h}` + `_p.h` | `KActionCollection` | own the `QAction`s directly |
| `src/kstdcleanup.{cpp,h}` | `KIO::CopyJob/FileUndoManager/DeleteOrTrashJob/trash`, `JobUiDelegate` | `QFile::moveToTrash`/`remove`, `QDir::removeRecursively`, undo decision |
| `src/kdirreadjob.{h,cpp}` | `KIO::listDir/stat`, `KFileItem`, `UDSEntry` | drop `KioDirReadJob` (remote decision) |
| `src/kdirinfo.{h,cpp}`, `src/kfileinfo.{h,cpp}` | `KFileItem` ctors, `KIO` owner lookup | `QFileInfo`/`QMimeDatabase`/`stat` based |
| `src/kdirtree.{h,cpp}` | `KConfig*` | `Settings` facade |
| `src/kdirtreeview.{cpp,h}` | `KColorScheme`, `KIcon*`, `KConfig*` | `QPalette`, `QIcon::fromTheme`, `Settings` |
| `src/ktreemapview.{cpp,h}` | `KConfig*` | `Settings` facade |
| `src/kdirstatsettings.{h,cpp}` | `KColorButton`, `KUrlRequesterDialog`, `KMessageBox`, `KStandardGuiItem`, `KToolInvocation`, `KConfig*` | custom color button, `QFileDialog`/`QInputDialog`, `QMessageBox`, `QDesktopServices`, `Settings` (already a `QDialog`) |
| `src/kactivitytracker.h` | `KConfig` doc refs | `Settings` facade (low usage) |
| `src/k4dirstat.kcfg`, `src/settings.kcfgc` | KConfigXT | delete (folded into `Settings`) |
| `src/k4dirstatui.rc`, `src/k4dirstatui.qrc` | XMLGUI | delete |
| `src/Messages.sh` | gettext extract | delete / replace with `lupdate` |
| `doc/en/index.docbook`, `doc/*/CMakeLists.txt` | KDocTools | drop or convert to HTML/Qt Help |
| `po/*`, `.tx/` | gettext/KI18n catalogs | convert to `.ts` or abandon (§6.4) |
| `icons/CMakeLists.txt` | `ecm_install_icons` (if used) | plain `install(FILES ...)` |
| `src/k4dirstat.desktop` | KDE-only keys (if any) | keep, trim |

---

## 9. Definition of done

- `grep -rIE 'KF5|ECM|#include *[<"]k[a-z].*\.h|KIO::|KConfig|KAboutData|KXmlGui|i18n\(' src/` returns only intentional, non-KDE matches.
- `find_package(KF5 ...)` and `find_package(ECM ...)` are gone from all `CMakeLists.txt`.
- Project configures and builds on a machine with **only Qt 5 (≥5.15) + ZLIB**, no KDE Frameworks installed.
- Phase 0 regression checklist passes: open local dir, scan, treemap show/zoom/rebuild, all cleanups incl. move-to-trash and hard-delete, recent files, preferences (colors, cleanups, treemap), about box, save/read cache.
- App still shows icons and a working menu/toolbar; window geometry persists across runs.
