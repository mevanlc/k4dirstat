# Tech Note — Accessibility & GUI Automation of a Qt App on macOS

**Status:** Reference. Written while bringing up GUI testing of the pure-Qt port
(DirStaq / formerly k4dirstat) on macOS via an Accessibility-based automation
tool (`macos-mcp`).

**TL;DR**

- Qt 6 *does* implement the macOS `NSAccessibility` protocol, but it builds its
  accessibility tree **lazily** — the tree is empty until the first AX query
  flips Qt active process-wide.
- `QT_ACCESSIBILITY=1` is a **no-op on macOS** (and on Windows). It is a legacy
  Unix/X11 / AT-SPI knob only. Do not expect it to change anything here.
- Two *different* TCC permissions are in play and people constantly conflate
  them: **Accessibility** (read another app's AX tree + synthesize input) and
  **Screen Recording** (any screenshot path). They are granted separately.
- A **bare Mach-O launched from a terminal** is a second-class GUI process on
  macOS: no Dock item, mis-attributed TCC identity, flaky AX exposure. Wrap it
  in a minimal `.app` bundle and launch via `open`.
- **RESOLVED (2026-06-24):** the AX tree *does* fully surface this Qt app's
  controls — menus, toolbar buttons, the directory outline, even per-cell row
  text. An independent AX dumper (`macapptree`) saw them all along. The reason
  our automation tool (`macos-mcp`) showed "only the top-level window" was a bug
  **in the tool, not in Qt**: it resolved an app's bundle id by iterating
  `NSWorkspace.runningApplications()`, whose KVO-cached array never refreshes in
  a long-running server with no AppKit run loop, so any app launched *after* the
  server started came back with `bundle_id=None` and was silently skipped. Fixed
  by resolving via the run-loop-independent `NSRunningApplication` class methods
  (`runningApplicationWithProcessIdentifier_` /
  `runningApplicationsWithBundleIdentifier_`). See §7.
- Vision (screenshot) + absolute-coordinate clicking still works and is a fine
  fallback, but AX-tree-driven automation is now the better path for this app.

---

## 1. What we actually observed (empirical, this project)

Testing `k4dirstat`/DirStaq on macOS 15 (arm64), Qt 6.11, driving it with
`macos-mcp` (a Python tool that reads the macOS Accessibility tree via
`AXUIElement*` and posts input via CGEvent, and screenshots via PIL
`ImageGrab`):

| Symptom | Cause (confirmed below) |
|---|---|
| App ran fine but `screencapture` / PIL `ImageGrab` failed: *"could not create image from display"* while a direct in-process `CGWindowListCreateImage` succeeded | Screen Recording TCC denied to the **subprocess** (`screencapture`), attributed to the wrong responsible process (§5) |
| Bare binary launched from terminal: no Dock item, not in `NSWorkspace.runningApplications`, AX tree not exposed, window composited as wallpaper | Not a LaunchServices app launch; second-class GUI identity (§4) |
| After wrapping in a `.app` + `open`: Dock item appears, window composites, correct title — but the automation tool's snapshot exposed only the top-level window, never the menus/tree/buttons | **Tool bug, since fixed:** stale `NSWorkspace.runningApplications()` cache → `bundle_id=None` → active window skipped (§7) |
| `QT_ACCESSIBILITY=1` via `LSEnvironment` changed nothing | It is inert on macOS (§3) |
| Reboot fixed screenshot capture | TCC/window-server state cleared; the responsible-process grant took effect |

Net (original session): we drove the app reliably with **screenshots +
coordinate clicks**. **Update 2026-06-24:** after fixing the tool bug in §7, the
**accessibility tree fully drives the app** — the menu bar items, toolbar
buttons (`Open Directory`, `Refresh All`, …), the window, and the directory
outline rows all appear as addressable nodes with coordinates.

---

## 2. How Qt implements accessibility on macOS

Qt exposes one cross-platform abstraction — the `QAccessibleInterface` tree —
and bridges it to each OS's native AT API. On macOS the bridge is in the Cocoa
platform plugin (`qtbase/src/plugins/platforms/cocoa/`):

- **`QCocoaAccessibility`** (`qcocoaaccessibility.mm`) subclasses
  `QPlatformAccessibility`. It maps `QAccessible::Role` → `NSAccessibility` role
  constants (`macRole()`) and translates `QAccessibleEvent`s →
  `NSAccessibility…Notification`s. It guards every update with
  `if (!isActive() || …) return;`.
- **`QMacAccessibilityElement`** (`qcocoaaccessibilityelement.mm`) is an
  `NSAccessibilityElement` subclass wrapping one `QAccessibleInterface` by id.
  `AXChildren`/`AXParent`/`AXRole` are answered by calling
  `children()`/`parent()`/`role()` on the corresponding Qt interface;
  ignored elements are flattened out by `unignoredChildren`.
- **`QNSView`** (the `NSView` backing each Qt window) declares itself an AX
  container but **hides itself** (`accessibilityIsIgnored` → `YES`) and forwards
  queries down to the window's root `QMacAccessibilityElement`.

So the macOS `AXUIElement` tree is a near 1:1 projection of the
`QAccessibleInterface` tree, with `QNSView` as an ignored wrapper at the top.

Sources: [qcocoaaccessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qcocoaaccessibility.mm),
[qcocoaaccessibilityelement.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qcocoaaccessibilityelement.mm),
[qnsview_accessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qnsview_accessibility.mm),
[QAccessibleInterface](https://doc.qt.io/qt-6/qaccessibleinterface.html).

---

## 3. Lazy activation — the crux

**Qt accessibility on macOS is lazily activated, not always-on.**
`QAccessible::isActive()` is documented as: *"This function will return false
until a tool such as a screen reader accessed the accessibility framework."*

The activation lives in `qnsview_accessibility.mm`:

```objc
- (void)activateQtAccessibility {
    QCocoaIntegration::instance()->accessibility()->setActive(true);
}
```

It is called at the top of three `QNSView` AX entry points:

1. `accessibilityAttributeValue:` for `NSAccessibilityChildrenAttribute`
2. `accessibilityHitTest:`
3. `accessibilityFocusedUIElement`

Because `QCocoaAccessibility` does not override `isActive`/`setActive`, these
fall through to `QPlatformAccessibility`, where `m_active` defaults to **false**.
Therefore:

- On a freshly launched Qt app, `isActive()` is false and
  `notifyAccessibilityUpdate()` early-returns — **no tree, no notifications.**
- The **first** AX client that asks a `QNSView` for its children, hit-tests it,
  or asks for the focused element flips Qt active **process-wide**. From then on
  the full tree is exposed and notifications flow.

Crucially: **walking the tree is itself the activator.** No VoiceOver is
required, and Qt does **not** implement the `AXManualAccessibility` /
`AXEnhancedUserInterface` enable-handshake that Electron/Chromium use. Interfaces
are still built on demand as the client descends.

**Related crash bugs** (lazy construction returning null/empty, often tripped by
an AX client): QTBUG-70683 (`indexOfAccessibilityElement` on empty array),
QTBUG-49907 (stale cached tree pointers after model clear), QTBUG-56043
(null-model list view under VoiceOver), QTBUG-39008.

Sources: [qnsview_accessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qnsview_accessibility.mm),
[QAccessible](https://doc.qt.io/qt-6/qaccessible.html),
[QTBUG-70683](https://bugreports.qt.io/browse/QTBUG-70683),
[QTBUG-49907](https://bugreports.qt.io/browse/QTBUG-49907).

---

## 4. `QT_ACCESSIBILITY` and other env vars

**`QT_ACCESSIBILITY` has no effect on macOS (or Windows).** It is a Unix/X11
AT-SPI concept. Confirmed three ways:

- **Docs:** accessibility is enabled by default on Windows/macOS; the
  `QT_ACCESSIBILITY=1` instruction was Unix/X11-only.
- **Source:** the string `QT_ACCESSIBILITY` does not appear in the runtime path
  of `qt/qtbase` — none of `qaccessible.cpp`, `qplatformaccessibility.cpp`, or
  the cocoa plugin reads it.
- **Even on Linux**, modern Qt 6 no longer reads it: the AT-SPI bridge gates on
  DBus `org.a11y.Status`, with override `QT_LINUX_ACCESSIBILITY_ALWAYS_ON`.

On macOS there is **no positive runtime env var or QPA flag** to force-enable
accessibility — activation is driven solely by an AX client attaching (§3). The
only macOS-relevant switch is the *build-time* `QT_NO_ACCESSIBILITY`, which
compiles the bridge out entirely.

> We added `LSEnvironment → QT_ACCESSIBILITY=1` to the test bundle's
> `Info.plist`. It is inert and was removed; documented here so nobody re-adds
> it expecting magic.

Sources: [QAccessible (Qt6)](https://doc.qt.io/qt-6/qaccessible.html),
[accessible (Qt5)](https://doc.qt.io/qt-5/accessible.html),
[linux/dbusconnection.cpp](https://code.qt.io/cgit/qt/qtbase.git/plain/src/gui/accessible/linux/dbusconnection.cpp).

---

## 5. Bundled vs non-bundled, and TCC identity

A bare executable launched directly (terminal, `posix_spawn`, `nohup`) is **not**
a Launch Services app launch. Consequences we hit:

- **No GUI app identity.** No `Info.plist`/`CFBundleIdentifier`, so it isn't
  registered with LaunchServices: no Dock tile, may not appear in
  `NSWorkspace.runningApplications`, can't be foregrounded normally.
- **TCC mis-attribution.** Launched from a terminal, TCC makes the **terminal**
  the *responsible process*. AX/Screen-Recording grants and prompts attach to
  the terminal, not your binary — so toggling permissions on "your app" does
  nothing.

**Fix: a minimal `.app` + `open`.** Bundle layout:

```
DirStaq.app/Contents/MacOS/dirstaq        # the executable
DirStaq.app/Contents/Info.plist           # CFBundleExecutable, CFBundlePackageType=APPL, CFBundleIdentifier
```

`open DirStaq.app` routes the launch through LaunchServices/`launchd`, which
**parents the app under `launchd` instead of the terminal**, breaking the
responsibility-inheritance chain. The app becomes its own responsible process,
gets a Dock presence, and TCC grants attach to *it*. (`open` only does this for
**application bundles**, not standalone executables.)

`LSEnvironment` (an `Info.plist` dict of env vars) is applied **only on a
LaunchServices launch** — *"If you run your executable directly from the command
line, these environment variables are not set."* There is **no `open --env`**;
for env vars use `LSEnvironment`, a launchd plist, or a wrapper shim.

Caveat: even bundled, an unsigned/ad-hoc app may show in System Settings →
Accessibility with a generic terminal icon — macOS hasn't resolved a stable
signed identity. For durable TCC, ship a **code-signed** bundle.

Sources: [Qt: The Curious Case of the Responsible Process](https://www.qt.io/blog/the-curious-case-of-the-responsible-process),
[Apple Forums: What is a responsible process?](https://developer.apple.com/forums/thread/731504),
[LSEnvironment](https://developer.apple.com/documentation/bundleresources/information-property-list/lsenvironment),
[Launch Services Keys](https://developer.apple.com/library/archive/documentation/General/Reference/InfoPlistKeyReference/Articles/LaunchServicesKeys.html).

---

## 6. Screenshots vs accessibility: two TCC permissions, and the subprocess trap

Three distinct TCC services; conflating them is the usual bug:

| Capability | TCC service | Settings pane |
|---|---|---|
| Read another app's AX tree (`AXUIElement*`) | `kTCCServiceAccessibility` | Accessibility |
| Synthesize input (`CGEventPost`) | `kTCCServiceAccessibility` | Accessibility |
| Any screenshot (`CGWindowListCreateImage`, `screencapture`, PIL `ImageGrab`, ScreenCaptureKit) | `kTCCServiceScreenCapture` | Screen & System Audio Recording |
| *Listen* to global events (event tap) | `kTCCServiceListenEvent` | Input Monitoring |

So an AX automation tool that both inspects and clicks needs **only
Accessibility** for those two, plus a **separate Screen Recording** grant for
screenshots.

**The subprocess trap we hit.** PIL's `ImageGrab.grab()` shells out to the
`/usr/sbin/screencapture` CLI. TCC attributes that capture to the **responsible
process of the subprocess**, which on recent macOS does **not** cleanly inherit
the parent's grant — especially when a wrapper `exec`s an interpreter
(`python`/`node`), making the interpreter the responsible identity. Result:
in-process `CGWindowListCreateImage` from the *same* Python succeeded, while the
spawned `screencapture` failed with *"could not create image from display."*

**Workarounds:** grant Screen Recording to the actual responsible binary (the
terminal/IDE/interpreter), or use an **in-process** capture
(`CGWindowListCreateImage` pre-macOS 15, or **ScreenCaptureKit** going forward —
`CGWindowListCreateImage` is deprecated in 14 and obsoleted in 15). This is
exactly what we did: a tiny PyObjC helper calling `CGWindowListCreateImage`
in-process, saving a PNG we then read.

> Version caveat: the strongest "subprocess doesn't inherit" reports are macOS
> 15-era. Pin behavior to the macOS version you actually test on.

Sources: [Qt responsible-process](https://www.qt.io/blog/the-curious-case-of-the-responsible-process),
[HackTricks: macOS TCC](https://book.hacktricks.xyz/macos-hardening/macos-security-and-privilege-escalation/macos-security-protections/macos-tcc),
[Rainforest QA: TCC.db deep dive](https://www.rainforestqa.com/blog/macos-tcc-db-deep-dive),
[JUCE #1414 / MacPorts #71136 (CGWindowListCreateImage obsoleted in 15)](https://trac.macports.org/ticket/71136).

---

## 7. Why the AX tree appeared not to expose this Qt app's controls — and the real cause

The original session concluded the Qt app "wouldn't surface its controls" and
blamed Qt lazy activation. **That conclusion was wrong.** When we revisited it
with a second, independent AX dumper (`macapptree`, which reads the same
`AXUIElement*` API), the *full* tree was right there — `AXWindow` → `AXSplitGroup`
→ `AXOutline` with `AXRow`/`AXColumn`, plus every toolbar `AXButton`
(`Open Directory`, `Refresh All`, `Compress`, `Zoom in/out`, …) and the menu bar.
Qt's lazy activation works fine; a normal traversal activates it.

**The actual bug was in the automation tool (`macos-mcp`), not in Qt.** Its
snapshot path only traverses the *active window's application*, looked up by
**bundle id**. It resolved PID→app and bundle id→app by iterating
`NSWorkspace.sharedWorkspace().runningApplications()`. That array is a
**KVO-cached list that only refreshes on the main thread's AppKit run loop**.
The tool runs as a long-lived headless server (uvicorn/asyncio) with **no AppKit
run loop**, so the array is frozen at server-startup membership. Any app launched
*after* the server — i.e. every app you'd actually want to test — is missing from
it. Effects we saw, all explained by this one cause:

- The focused window resolved as `testtree (None)` — `bundle_id=None` — so
  `get_state` **skipped it** and returned only Dock/Control Center items.
- "Open Applications: **No open applications**", because the windows list is
  built from the same stale array.

The codebase already knew `NSWorkspace` is unreliable without a run loop (its
`IsActive`/`GetForegroundWindowPID` use the window server instead) — the app/bundle
lookups had just been missed.

**Fix** (run-loop-independent, queries the system directly per call):

- `ApplicationControl._get_ns_running_app` → `NSRunningApplication
  .runningApplicationWithProcessIdentifier_(pid)`
- `GetRunningApplicationByBundleId` → `NSRunningApplication
  .runningApplicationsWithBundleIdentifier_(bundle_id)`
- `GetRunningApplications` → union PIDs from `CGWindowListCopyWindowInfo`
  (window server, always current) with the cached array, resolve each by PID.

Proof the array is the culprit: prime the cache, launch a new app, then
re-call `runningApplications()` — it still does **not** contain the new app —
while `runningApplicationWithProcessIdentifier_(newpid)` returns it immediately.
After the fix, the live MCP snapshot reports
`testtree (org.dirstaq.DirStaq) - Active` and lists DirStaq's menus, toolbar
buttons, and window controls as addressable nodes.

**One real Qt-side nuance remains** (not a blocker): the outline's row cells are
reported by Qt sometimes as `AXCell` (which the tool treats as interactive) and
sometimes as `AXGroup` (a container it skips), depending on row/selection state.
So tree rows surface intermittently. The menus/buttons/window are always present.
Genuinely custom-painted views (the treemap) would still need explicit
`QAccessibleInterface`s (§9) to be addressable.

Sources: [qnsview_accessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qnsview_accessibility.mm),
[`NSRunningApplication`](https://developer.apple.com/documentation/appkit/nsrunningapplication),
[MacPaw: Parsing macOS app UI](https://research.macpaw.com/publications/how-to-parse-macos-app-ui).

---

## 8. Practical recipe for testing DirStaq on macOS

What worked in this session:

1. **Build, then wrap in a `.app`** (`Contents/MacOS/dirstaq` + minimal
   `Info.plist` with `CFBundlePackageType=APPL` and a `CFBundleIdentifier`).
2. **Launch with `open DirStaq.app --args <dir>`** so it gets a real GUI identity
   and clean TCC attribution.
3. **Grant the automation host (and/or its interpreter) both Accessibility and
   Screen Recording** in System Settings → Privacy & Security. A reboot can be
   needed for the grant to take.
4. **Capture screenshots in-process** via a PyObjC `CGWindowListCreateImage`
   helper (avoids the `screencapture` subprocess trap), and crop windows using
   `CGWindowListCopyWindowInfo` bounds.
5. **Drive by absolute coordinates.** Map screenshot pixels → logical points
   (÷ device scale; our display was 2×), offset by the window's logical origin,
   and use the tool's coordinate-based Click/Type. The global menu bar lives at
   the top of the primary screen.
6. Use a **short, in-tree test directory** (e.g. gitignored `testtree/`) — long
   `/tmp` paths dominate the window title and tree.

---

## 9. If we ever want real AX automation (future)

Making DirStaq fully accessible (good for screen-reader users *and* for tree-
based test automation) means:

- Set `QWidget::setAccessibleName()` / `setAccessibleDescription()` on the
  meaningful widgets; give custom views (`KDirTreeView`, `KTreemapView`)
  `QAccessibleInterface` implementations so their items have roles/names.
- Ship a **code-signed `.app`** so TCC attributes a stable identity.
- Verify with **Accessibility Inspector** (Xcode) or VoiceOver — both are
  activating AX clients that exercise the same path as automation tools.

Until then, the vision + coordinates recipe (§8) is the supported way to test
the GUI on macOS.

---

## Sources (primary)

- Qt cocoa accessibility source: [qnsview_accessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qnsview_accessibility.mm) ·
  [qcocoaaccessibility.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qcocoaaccessibility.mm) ·
  [qcocoaaccessibilityelement.mm](https://code.qt.io/cgit/qt/qtbase.git/plain/src/plugins/platforms/cocoa/qcocoaaccessibilityelement.mm)
- Qt docs: [QAccessible](https://doc.qt.io/qt-6/qaccessible.html) ·
  [macOS issues](https://doc.qt.io/qt-6/macos-issues.html)
- Apple: [LSEnvironment](https://developer.apple.com/documentation/bundleresources/information-property-list/lsenvironment) ·
  [Launch Services Keys](https://developer.apple.com/library/archive/documentation/General/Reference/InfoPlistKeyReference/Articles/LaunchServicesKeys.html) ·
  [AXIsProcessTrustedWithOptions](https://developer.apple.com/documentation/applicationservices/1459186-axisprocesstrustedwithoptions) ·
  [What is a responsible process?](https://developer.apple.com/forums/thread/731504)
- [Qt: The Curious Case of the Responsible Process](https://www.qt.io/blog/the-curious-case-of-the-responsible-process)
- TCC references: [HackTricks macOS TCC](https://book.hacktricks.xyz/macos-hardening/macos-security-and-privilege-escalation/macos-security-protections/macos-tcc) ·
  [Rainforest QA: TCC.db deep dive](https://www.rainforestqa.com/blog/macos-tcc-db-deep-dive)
- Qt bugs: [QTBUG-70683](https://bugreports.qt.io/browse/QTBUG-70683) ·
  [QTBUG-49907](https://bugreports.qt.io/browse/QTBUG-49907) ·
  [qutebrowser #8797 (Qt 6.10.1 AX segfaults)](https://github.com/qutebrowser/qutebrowser/issues/8797)

*Sourcing caveats: bugreports.qt.io pages are JS-rendered (confirmed via search
index); the §3 activation mechanism is confirmed directly from Qt cocoa source,
the strongest available evidence.*
