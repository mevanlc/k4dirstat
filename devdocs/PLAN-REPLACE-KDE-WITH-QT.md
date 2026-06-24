# Plan: Replace KDE Frameworks with pure Qt

**Status:** Draft / proposal — key decisions resolved (see §0)
**Goal:** Remove all KDE Frameworks 5 (KF5) and Extra CMake Modules (ECM) dependencies from k4dirstat so it builds and runs against **pure Qt 6 only**, with no `find_package(KF5)` / `find_package(ECM)`.

---

## 0. Decisions (resolved)

These were settled with the maintainer and drive the rest of the plan:

| # | Decision | Choice |
|---|---|---|
| 1 | **Qt version + sequencing** | Final target **Qt 6** (min **Qt 6.5 LTS**). **Sequencing: remove KDE while staying on Qt 5 first, then flip Qt 5 → Qt 6 as the last phase.** Keeps the tree continuously buildable/testable; the final flip is a small, well-understood API pass (`qt5_*`→`qt_*` macros, minor widget API deltas). |
| 2 | **Remote / network filesystems** | **Dropped.** Traditional local FS only. `KioDirReadJob` is deleted; `openURL` accepts local paths only. |
| 3 | **Parity bar** | **Functional** parity for retained features — not visual/thematic parity. |
| 4 | **Theming** | **No explicit theme support** beyond what Qt provides built-in. `KColorScheme`-derived defaults become plain hardcoded `QColor`/`QPalette` defaults. |
| 5 | **Icons** | `QIcon::fromTheme` with a **bundled FOSS fallback icon set** (e.g. a Breeze/Tango/Papirus subset) shipped in a `.qrc`, so icons appear without a system icon theme. |
| 6 | **Trash** | `QFile::moveToTrash()`. **Undo deferred** (no `FileUndoManager` replacement). |
| 7 | **"Open With…"** | **`QFileDialog`** to choose an executable + **`QProcess::startDetached(exe, {path})`** to launch. Cross-platform, no `.desktop` parsing. Trade-off: user picks a binary path, not a curated app list. |
| 8 | **User config migration** | **Clean break.** Fresh `QSettings` store; existing `~/.config/k4dirstatrc` is *not* imported. |
| 9 | **Translations** | **Abandon** the 12 gettext `.po` catalogs + `.tx/`. Ship **English baseline** with `tr()` + Qt Linguist `.ts` scaffolding for future community translation. |
| 10 | **Documentation port** | **Deferred.** Drop the KDocTools docbook build now; Help→Contents points at an online URL (or is stubbed). |
| 11 | **Target platforms** | **Linux, macOS, BSD** as first-class. **Windows** kept in mind as eventual — only low-effort affordances for now, no Windows-specific work that adds significant cost. |
| 12 | **"Send Mail to Owner" feature** | **Cut (deferred, likely permanent).** Remove the `report_mail_to_owner` action, `KDirTreeView::sendMailToOwner()`, and the owner-lookup it needs. Also removes the only reason to reimplement `KIO::stat` owner / `getpwuid`. |
| 13 | **PacMan reading animation** | **Drop `KPacMan`.** Replace the "reading in progress" indicator with a plain busy indicator (`QProgressBar` in busy/indeterminate mode, or status-bar text). |
| 14 | **Feedback machinery** | **Delete** `KFeedbackDialog`, `KActivityTracker`, the commented-out send-feedback-mail slots, and the Help→Send Feedback action. (Already inert.) |

**Note on Qt 6.5 floor:** `QFile::moveToTrash` exists since Qt 5.15 / all of Qt 6, so the floor is driven by convenience APIs and LTS availability, not trash. 6.5 LTS is a safe, widely-packaged baseline; lower (6.2 LTS) is possible if a distro target needs it. Confirm against the oldest distro you must support.

**Note on sequencing (decision 1):** the KDE-removal phases (1–7) run on **Qt 5** so the build stays green; a final **Phase 8** flips to Qt 6. The earlier "jump straight to Qt 6 and accept a non-compiling window" option was rejected in favor of continuous buildability.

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
- **Settings:** one `Settings` facade over `QSettings` (org/app set in `main()`), replacing both `KSharedConfig::openConfig()->group(...)` call sites and the KConfigXT `Settings` singleton. Group names map 1:1 to `QSettings` groups ("Directory Reading", "Exclude", "Treemaps", "Preferences", window-state group). Colors stored as `QColor` strings. **Clean break** — no import of the old KDE `k4dirstatrc`. Default colors are hardcoded constants (formerly from `KColorScheme`), since there is no theme integration.
- **Dialogs:** `kdirstatsettings.*` is *already* a `QDialog` subclass with its own paging — only KDE widgets inside it (`KColorButton`, `KUrlRequesterDialog`, `KStandardGuiItem`, `KMessageBox`) need swapping.
- **i18n:** `tr()` everywhere; English baseline. `.ts` scaffolding generated with `qt_add_translations`/`lupdate` for future translators; existing `.po` catalogs are dropped.
- **Icons:** `QIcon::fromTheme` with a bundled FOSS fallback set (`.qrc`) so the app still has icons on platforms without a freedesktop icon theme (notably macOS/Windows).
- **Cross-platform shims (Linux/macOS/BSD; Windows eventual):** a tiny `platform` helper centralizes the few OS-specific actions — "open in file manager" (`QDesktopServices::openUrl` on the dir), "open in terminal" (no Qt API — per-OS default command), and "open with" (QFileDialog+QProcess). Everything else is portable Qt.

---

## 4. Execution phases

Phases 1–7 run on **Qt 5** so the tree stays compilable/testable at the end of every phase; **Phase 8** flips to Qt 6. Each phase ends with `cmake --build` + a manual smoke test.

### Phase 0 — Baseline & safety net
- Build the current KF5 version; capture a working screenshot/behavior list (open dir, scan, treemap, cleanups, trash, prefs, recent files) as the regression checklist.
- Add a `devdocs/` note of the exact KF5 versions in the current toolchain.
- All contentious items are resolved up front — see §0.

### Phase 1 — Build system de-KDE-ification (stay on Qt 5)
- New `CMakeLists.txt`: drop `find_package(ECM)` and the `KDE*` includes; replace with `find_package(Qt5 REQUIRED COMPONENTS Widgets LinguistTools)`. Keep `ZLIB`. Set `CMAKE_AUTOMOC/AUTORCC/AUTOUIC`.
- Replace KDE install-dir variables (`XDG_APPS_INSTALL_DIR`, `KCFG_INSTALL_DIR`, `HTML_INSTALL_DIR`) with `GNUInstallDirs`.
- Keep `qt5_add_resources` for now; drop `kconfig_add_kcfg_files` as the KConfigXT code is ported (Phase 3).
- Keep KF5 link/include lines (still Qt 5) so the tree builds throughout; they're removed incrementally as each subsystem is ported, with the last gone by Phase 7. The Qt 5 → Qt 6 macro/API switch happens in Phase 8.

### Phase 2 — i18n shim
- Replace `i18n(...)` → `tr(...)` (context-by-context; many are in non-`QObject` scopes and need `QObject::tr` or a translation context). `I18N_NOOP` → `QT_TR_NOOP`.
- Remove `KLocalizedString` includes and `setApplicationDomain`.
- Add `QTranslator` loading in `main.cpp`.
- **Abandon** the gettext `.po` catalogs and `.tx/`; generate fresh `.ts` scaffolding via `qt_add_translations`. English is the shipped baseline.
- *Rationale for early placement:* it's mechanical, touches every file, and unblocks deleting the KI18n dependency.

### Phase 3 — Settings (`QSettings`)
- Introduce `Settings` facade. Port every `KSharedConfig::openConfig()->group("X")` + `KConfigGroup` read/write to it.
- Replace the KConfigXT `Settings::self()` singleton (3 entries; drop the vestigial `val_time`) with the facade; delete `k4dirstat.kcfg`, `settings.kcfgc`, and the `kconfig_add_kcfg_files` call.
- Replace `KColorScheme`-derived defaults with **hardcoded `QColor` constants** (no theme integration per §0).
- Window geometry/state: replace KDE auto-save with `QMainWindow::saveState/restoreState` + `saveGeometry/restoreGeometry` via `QSettings`.

### Phase 4 — Actions, menus, window (drop XMLGUI)
- Convert `k4dirstat` from `KXmlGuiWindow` → `QMainWindow`.
- Replace `setupGUI()` + `.rc` with explicit `QMenuBar`/`QToolBar`/`QMenu` construction mirroring `k4dirstatui.rc` exactly (file/actions/treemap/settings/report/help menus + main toolbar + 2 context menus).
- Replace `KActionCollection` registration in `k4dirstat.cpp` and `kcleanupcollection.cpp` with direct `QAction` ownership.
- Replace `KStandardAction`, `KToggleAction`, `KRecentFilesAction`, `KStandardGuiItem`, `KHelpMenu`/`aboutKDE` with Qt equivalents (custom recent-files helper; custom About dialog).
- **Cut features (per §0):** remove the `report_mail_to_owner` action + `KDirTreeView::sendMailToOwner()`; delete the `KPacMan` toolbar animation and replace the read-in-progress indicator with a busy `QProgressBar` (or status-bar text); delete the inert feedback/`KActivityTracker` machinery and the Help→Send Feedback action.
- Delete `k4dirstatui.rc` + `.qrc` entry.

### Phase 5 — Dialogs & misc widgets
- `kdirstatsettings.cpp`: swap `KColorButton` → custom color button, `KUrlRequesterDialog` → `QFileDialog`/`QInputDialog`, `KMessageBox` → `QMessageBox`, `KToolInvocation` → `QDesktopServices`.
- `KMessageBox` everywhere else (`k4dirstat.cpp`, `kcleanup.cpp`) → `QMessageBox`.
- Icons: `KIconLoader`/`KIconEngine` → `QIcon::fromTheme` + fallback `.qrc`.

### Phase 6 — KIO replacement (the hard part — see §5)
- **6a. Cleanups (`kstdcleanup.cpp`):** move-to-trash via `QFile::moveToTrash`; hard delete via `QFile::remove` / `QDir::removeRecursively`; copy via `QFile::copy`. **Undo dropped.** KIO's automatic confirmation dialogs become explicit `QMessageBox` prompts. Update default "open in file manager" (ex-Konqueror) and "open in terminal" command strings to portable per-OS defaults.
- **6b. Open-with (`k4dirstat.cpp`):** `QFileDialog::getOpenFileName` to choose an executable, then `QProcess::startDetached(exe, {path})`. "Open in default app" elsewhere uses `QDesktopServices::openUrl`.
- **6c. Directory reading (`kdirreadjob.cpp`):** **delete `KioDirReadJob` entirely** (no remote support). `KLocalDirReadJob` already uses `lstat`/`readdir` and stays. `openURL` rejects/normalizes non-local URLs to local paths.
- Remove `KFileItem`/`KIO::UDSEntry` usage from `kdirinfo`/`kfileinfo`; the `KFileItem` constructors get a local replacement built from `lstat`/`QFileInfo`/`QMimeDatabase`. (Owner lookup / `getpwuid` is *not* needed — the only consumer, Send-Mail-to-Owner, is cut in Phase 4.)

### Phase 7 — Final teardown
- Remove all remaining `KF5::*` from `target_link_libraries`; delete leftover `#include <k*.h>`.
- Drop KDocTools handbook build (`doc/en/index.docbook`); Help→Contents → online URL stub (doc port deferred).
- Delete `po/`, `.tx/`, `Messages.sh` (translations abandoned).
- Update `.desktop`, README, packaging notes.
- Full regression pass against the Phase 0 checklist, **still on Qt 5** with **no KF5/ECM present**. This is the clean "pure-Qt5" checkpoint before the Qt 6 flip.

### Phase 8 — Flip Qt 5 → Qt 6
- `find_package(Qt5 ...)` → `find_package(Qt6 ...)`; `qt5_add_resources` → `qt_add_resources`; add `qt_add_translations`. Bump min to **Qt 6.5**.
- Mechanical API pass for Qt 6 deltas (removed `QString`/container overloads, `QRegExp`→`QRegularExpression`, enum/namespace moves, `endl`→`Qt::endl`, etc.). Scope is small for this app's widget usage.
- Re-run the full regression pass on Qt 6, Linux + macOS (BSD where available).
- *Why last:* keeps Phases 1–7 continuously buildable on a stable toolkit; isolates Qt-6 API churn into one reviewable diff rather than entangling it with KDE removal.

---

## 5. KIO — the hard part (detail, with decisions applied)

KIO is the only place where "just use Qt" isn't a clean 1:1. Three sub-problems, all now resolved per §0:

### 5.1 Remote directory reading (`KioDirReadJob` in `kdirreadjob.cpp`) — **deleted**
Used `KIO::listDir`/`KIO::stat`/`KIO::UDSEntryList`/`KFileItem` to scan non-local URLs. **Dropped** — local FS only. `KioDirReadJob` is removed; `KLocalDirReadJob` (raw `lstat`/`readdir`) is the only reader. `openURL` normalizes its argument to a local path and rejects non-local schemes with a `QMessageBox`.

### 5.2 Trash / delete / copy (`kstdcleanup.cpp`)
Replaced `KIO::trash` / `KIO::DeleteOrTrashJob` / `KIO::CopyJob` / `KIO::FileUndoManager` with:
- Move to trash → **`QFile::moveToTrash()`** (cross-platform: freedesktop trash on Linux/BSD, Finder trash on macOS).
- Hard delete → `QFile::remove` / `QDir(path).removeRecursively()`.
- Copy → `QFile::copy` (most "compress/cleanup" actions are already user shell commands run via `QProcess`).
- **Undo → dropped** (deferred). Rely on the OS trash for recovery.
- KIO's automatic confirmation dialogs → explicit `QMessageBox` prompts.

### 5.3 "Open With…" (`cleanupOpenWith` in `k4dirstat.cpp`)
Replaced `KIO::ApplicationLauncherJob` (KDE app chooser) with:
- **`QFileDialog::getOpenFileName`** to pick an executable, then **`QProcess::startDetached(exe, {targetPath})`**.
- "Open in default app" (where used) → `QDesktopServices::openUrl(QUrl::fromLocalFile(path))`.
- Trade-off accepted: user selects a binary path rather than a curated app-name list.

### 5.4 The two command-string cleanups ("Open in Konqueror", "Open in Terminal")
These are *not* KIO — they're default shell-command cleanups in `kstdcleanup.cpp`, user-editable. Only their **default command strings** change:
- "Open in Konqueror" → **"Open in File Manager"**, default `QDesktopServices::openUrl(dir)` (opens the platform file manager).
- "Open in Terminal" → portable per-OS default (see §6).

---

## 6. Cross-platform implementation notes

Targets: **Linux, macOS, BSD** first-class; **Windows** eventual (low-effort affordances only). A small `platform` helper isolates the handful of OS-specific actions; everything else is portable Qt.

| Action | Linux / BSD | macOS | Windows (eventual) |
|---|---|---|---|
| Move to trash | `QFile::moveToTrash` (freedesktop) | `QFile::moveToTrash` (Finder) | `QFile::moveToTrash` (Recycle Bin) |
| Open in file manager | `QDesktopServices::openUrl(dir)` | same (`open`) | same (Explorer) |
| Open in terminal | `$TERMINAL`/`x-terminal-emulator`/detected emulator | `open -a Terminal <dir>` | `cmd /c start` (later) |
| Open with… | `QFileDialog` + `QProcess::startDetached` | same | same |
| Icons | `QIcon::fromTheme` + bundled FOSS fallback | bundled fallback (no system XDG theme) | bundled fallback |

Notes:
- **"Open in terminal"** is the one action with no portable Qt API. Ship a sensible per-OS default command (user-editable, since it's a cleanup command string). On Linux, probe a short list of known emulators.
- **No theme integration:** default tree/treemap colors are hardcoded constants (replacing `KColorScheme` roles). Acceptable since parity is functional, not visual.
- **Windows** items above are cheap because they reuse the same Qt calls; anything requiring Windows-specific code (e.g. terminal nuances) is out of scope for now.

---

## 7. Risks & gotchas

- **Qt 5 / Qt 6 link incompatibility (mitigated by sequencing):** KF5 links against Qt 5, so KDE removal happens entirely on Qt 5 (Phases 1–7) and the Qt 6 flip is isolated to Phase 8. This keeps the tree buildable throughout and confines Qt-6 API churn to one diff — the reason decision §0.1 chose "Qt 5 first, flip last."
- **Behavioral parity of menus/shortcuts:** XMLGUI gave standard KDE shortcuts and the "Configure Shortcuts/Toolbars" dialogs for free. Hand-built menus lose runtime shortcut customization — acceptable (functional parity), but note in release notes.
- **`KColorScheme` default colors** become hardcoded constants; default tree colors may shift slightly vs. the KDE build. Acceptable.
- **Icon availability** on macOS/Windows (and minimal Linux) — must bundle the FOSS fallback set or buttons/menus render iconless.
- **`KFileItem` semantics** (mime detection) in `kfileinfo`/`kdirinfo` — local replacements via `QFileInfo`/`QMimeDatabase`/`lstat`. Owner lookup is gone with the Send-Mail-to-Owner cut, so no `getpwuid` is needed.
- **Session management** (`kRestoreMainWindows`) removed: ensure `main.cpp` startup path is clean without it.
- Many `i18n()` sites are in static/global scope (`main.cpp` `description[]`, `KAboutData`) — `tr()` needs a `QObject` context or `QCoreApplication::translate("ctx", ...)`.
- **Cut, don't port:** `KPacMan` (→ busy indicator), `report_mail_to_owner`/`sendMailToOwner()`, `KFeedbackDialog`, `KActivityTracker`, the commented-out feedback-mail slots — delete during the relevant phase (§0 rows 12–14).

---

## 8. File-by-file change checklist

| File | KDE removed | Work |
|---|---|---|
| `CMakeLists.txt` | ECM, KF5, KDE includes, kcfg/docbook install vars | Qt 5 + GNUInstallDirs (Phase 1) → Qt 6 (Phase 8) |
| `src/CMakeLists.txt` | `kconfig_add_kcfg_files`, KF5 links, `.qrc`(rc) | Qt 5→6 links, LinguistTools (`qt_add_translations`), fallback-icon qrc |
| `src/main.cpp` | `KAboutData`, `KLocalizedString`, `kRestoreMainWindows` | `QApplication` metadata, `QTranslator`, custom about data |
| `src/k4dirstat.{h,cpp}` | `KXmlGuiWindow`, `KActionCollection`, `KStandardAction`, `KToggleAction`, `KRecentFilesAction`, `KMessageBox`, `KIO::ApplicationLauncherJob`, `KIconLoader`, `KHelpClient`, `KConfig*`, **`KPacMan`** | `QMainWindow`, hand-built menus/toolbars, recent-files helper, open-with via `QFileDialog`+`QProcess`, `QSettings`; **PacMan → busy `QProgressBar`; cut `report_mail_to_owner` + feedback action** |
| `src/kcleanup.{h,cpp}` | `KActionCollection`, `KConfig*`, `KMessageBox` | `QAction`, `Settings` facade, `QMessageBox` |
| `src/kcleanupcollection.{cpp,h}` + `_p.h` | `KActionCollection` | own the `QAction`s directly |
| `src/kstdcleanup.{cpp,h}` | `KIO::CopyJob/FileUndoManager/DeleteOrTrashJob/trash`, `JobUiDelegate` | `QFile::moveToTrash`/`remove`, `QDir::removeRecursively`; undo dropped; retarget file-manager/terminal default commands |
| `src/kdirreadjob.{h,cpp}` | `KIO::listDir/stat`, `KFileItem`, `UDSEntry` | **delete `KioDirReadJob`**; keep local `lstat`/`readdir` reader |
| `src/kdirinfo.{h,cpp}`, `src/kfileinfo.{h,cpp}` | `KFileItem` ctors | `QFileInfo`/`QMimeDatabase`/`lstat` based (no owner lookup) |
| `src/kdirtree.{h,cpp}` | `KConfig*` | `Settings` facade |
| `src/kdirtreeview.{cpp,h}` | `KColorScheme`, `KIcon*`, `KConfig*`, **`KPacMan`, `sendMailToOwner()`** | hardcoded `QColor` defaults, `QIcon::fromTheme`, `Settings`; **remove PacMan + mail-to-owner** |
| `src/ktreemapview.{cpp,h}` | `KConfig*` | `Settings` facade |
| `src/kdirstatsettings.{h,cpp}` | `KColorButton`, `KUrlRequesterDialog`, `KMessageBox`, `KStandardGuiItem`, `KToolInvocation`, `KConfig*` | custom color button, `QFileDialog`/`QInputDialog`, `QMessageBox`, `QDesktopServices`, `Settings` (already a `QDialog`) |
| `src/kactivitytracker.h` | (whole file) | **delete** — feedback-reminder machinery cut (§0 row 14) |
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
- Project configures and builds on a machine with **only Qt 6 (≥6.5 assumed) + ZLIB**, no KDE Frameworks installed — verified on Linux and macOS (BSD where available).
- Phase 0 regression checklist passes: open local dir, scan, treemap show/zoom/rebuild, all cleanups incl. move-to-trash and hard-delete, open-with, recent files, preferences (colors, cleanups, treemap), about box, save/read cache.
- App still shows icons and a working menu/toolbar; window geometry persists across runs.
