/*
 *   kconfigcompat.cpp - application-wide QSettings store.
 */

#include "kconfigcompat.h"
#include <QCoreApplication>

QSettings &k4dirstatConfig() {
  // Function-local static: constructed on first use, after QCoreApplication has
  // set the organization/application names in main().
  static QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                            QCoreApplication::organizationName().isEmpty()
                                ? QStringLiteral("k4dirstat")
                                : QCoreApplication::organizationName(),
                            QStringLiteral("k4dirstat"));
  return settings;
}
