# Porting notes — KDE→Qt6 execution

## Environment reality (2026-06-23)
- This machine has **Qt 6.11.1** (Homebrew) only. **No Qt 5, no KF5 frameworks, no ECM.**
  `qt@5` and `extra-cmake-modules` are installable via brew, but the KDE Frameworks
  themselves (KXmlGui, KIO, KConfig, KI18n, KIconThemes, …) are **not packaged on Homebrew**.
- Consequence: the plan's "stay on Qt 5 through phases 1–7, flip to Qt 6 in phase 8"
  sequencing is impossible here — there is no KF5 build to keep green. The current tree
  does not build at all as-is.

## Adaptation (approved by maintainer)
- **Port directly to Qt 6**, collapsing Phase 8 into the work. Break the tree freely;
  converge on a compiling, KDE-free Qt 6 build as the single milestone.

## Implementation strategy
To keep the diff focused on genuinely KDE-specific logic (not mechanical noise), two
thin in-house compatibility shims were introduced, both pure Qt:
- `i18ncompat.h` — `i18n(...)` / `I18N_NOOP` passthrough doing `QString::arg` placeholder
  substitution. Translations are abandoned per decision §9; this ships the English baseline
  with zero changes to ~180 call sites. (A future `tr()`/`.ts` pass can replace it.)
- `kconfigcompat.h/.cpp` — `KConfigGroup` / `KSharedConfig` API backed by a single
  `QSettings` (INI, org/app = k4dirstat). Replaces both the KConfig call sites and the
  KConfigXT `Settings` singleton (which was only referenced from dead code). Clean break:
  fresh QSettings store, old `k4dirstatrc` not imported.
- `kcolorbutton.h/.cpp` — small `QPushButton` swatch that opens `QColorDialog`, replacing
  `KColorButton` (same class name to avoid churn).

`QRegExp`/`QTextCodec`-era APIs are kept via `Qt6::Core5Compat`.

## Cut features (per plan §0)
report_mail_to_owner + KDirTreeView::sendMailToOwner(); KPacMan toolbar animation;
KFeedbackDialog + KActivityTracker; remote/KIO directory reading (local FS only).
