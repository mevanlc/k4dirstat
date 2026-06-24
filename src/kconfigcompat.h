#pragma once
/*
 *   kconfigcompat.h - pure-Qt replacement for the slice of KConfig the app used.
 *
 *   Provides KConfigGroup / KSharedConfig backed by a single application-wide
 *   QSettings (INI format, organization/application "k4dirstat"). This replaces
 *   both the scattered KSharedConfig::openConfig()->group(...) call sites and the
 *   former KConfigXT "Settings" singleton. Clean break: a fresh QSettings store is
 *   used; the legacy ~/.config/k4dirstatrc is intentionally not imported.
 */

#include <QColor>
#include <QSettings>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariant>

/**
 * The single application-wide settings store. Org/app names are taken from
 * QCoreApplication (set in main()); the INI format keeps things portable and
 * human-readable across Linux/macOS/BSD.
 */
QSettings &k4dirstatConfig();

class KConfigGroup {
public:
  KConfigGroup() = default;
  explicit KConfigGroup(QString group) : _group(std::move(group)) {}

  template <typename T> T readEntry(const QString &key, const T &def) const {
    QSettings &s = k4dirstatConfig();
    s.beginGroup(_group);
    const QVariant v = s.value(key, QVariant::fromValue(def));
    s.endGroup();
    return v.template value<T>();
  }

  // Overload so a string literal default deduces to QString, not const char*.
  QString readEntry(const QString &key, const char *def) const {
    return readEntry<QString>(key, QString::fromUtf8(def));
  }

  // No-default read (returns an empty QString when the key is absent).
  QString readEntry(const QString &key) const {
    return readEntry<QString>(key, QString());
  }

  template <typename T> void writeEntry(const QString &key, const T &value) {
    QSettings &s = k4dirstatConfig();
    s.beginGroup(_group);
    s.setValue(key, QVariant::fromValue(value));
    s.endGroup();
  }

  void writeEntry(const QString &key, const char *value) {
    writeEntry<QString>(key, QString::fromUtf8(value));
  }

private:
  QString _group;
};

class KConfig {
public:
  KConfigGroup group(const QString &name) const { return KConfigGroup(name); }
};

class KSharedConfig {
public:
  static KConfig *openConfig() {
    static KConfig instance;
    return &instance;
  }
};
