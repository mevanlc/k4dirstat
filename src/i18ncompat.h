#pragma once
/*
 *   i18ncompat.h - lightweight replacement for KI18n's i18n().
 *
 *   Translations were dropped in the Qt port (English baseline). This provides
 *   a drop-in i18n() that performs the same %1/%2 placeholder substitution KI18n
 *   did, using QString::arg(), so the ~180 existing call sites compile unchanged.
 *   A future pass can migrate these to tr() + Qt Linguist .ts catalogs.
 */

#include <QString>

#ifndef I18N_NOOP
#define I18N_NOOP(x) x
#endif

inline QString i18n(const char *text) { return QString::fromUtf8(text); }

namespace k4dirstat_i18n_detail {
inline QString applyArgs(QString s) { return s; }

template <typename T, typename... Rest>
QString applyArgs(QString s, const T &first, const Rest &...rest) {
  return applyArgs(s.arg(first), rest...);
}
} // namespace k4dirstat_i18n_detail

template <typename... Args>
QString i18n(const char *text, const Args &...args) {
  return k4dirstat_i18n_detail::applyArgs(QString::fromUtf8(text), args...);
}
