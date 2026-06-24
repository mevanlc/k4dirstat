/*
 *   License:	LGPL - See file COPYING.LIB for details.
 *   Author:	Stefan Hundhammer <sh@suse.de>
 *              Joshua Hodosh <kdirstat@grumpypenguin.org>
 */

#include "kcleanupcollection.h"
#include "kcleanupcollection_p.h"
#include "kstdcleanup.h"
#include "i18ncompat.h"
#include <QIcon>
#include <QWidget>

using namespace KDirStat;

void CleanupAction::selectionChanged(KDirTree * tree) {
  tree_ = tree;
  setEnabled(cleanup_.isEnabledFromSelection(tree));
}

KCleanupCollection::KCleanupCollection(QWidget *parent)
    : _parent(parent) {
  _nextUserCleanupNo = 0;
}

KCleanupCollection::~KCleanupCollection() {
  // No need to delete the cleanups: _cleanupList takes care of that
  // (autoDelete!).
}

CleanupAction *KCleanupCollection::add(KCleanup *newCleanup) {
  CleanupAction *action = new CleanupAction(*newCleanup, this);
  action->setObjectName(newCleanup->id());
  if (_parent)
    action->setParent(_parent);
  delete newCleanup;
  cleanupActions.append(action);

  connect(this, SIGNAL(selectionChanged(KDirTree*)), action,
          SLOT(selectionChanged(KDirTree*)));

  connect(action, SIGNAL(executed()), this, SLOT(cleanupExecuted()));
  return action;
}

void KCleanupCollection::readConfig() {
  for (int i = 0; i < cleanupActions.count(); i++) {
    cleanupActions[i]->cleanup().readConfig();
    cleanupActions[i]->refresh();
  }
}

void KCleanupCollection::saveConfig() {
  for (int i = 0; i < cleanupActions.count(); i++) {
    cleanupActions[i]->cleanup().saveConfig();
  }
}

void KCleanupCollection::add(KCleanup *(*factory)(QString &iconName,
                                                  QKeySequence &shortcut)) {
  QString iconName;
  QKeySequence shortcut;
  QAction *action;
  action = add(factory(iconName, shortcut));
  if (!shortcut.isEmpty())
    action->setShortcut(shortcut);
  if (!iconName.isEmpty())
    action->setIcon(QIcon::fromTheme(iconName));
}

void KCleanupCollection::addStdCleanups() {
  add(KStdCleanup::openInKonqueror);
  add(KStdCleanup::openInTerminal);
  add(KStdCleanup::compressSubtree);
  add(KStdCleanup::makeClean);
  add(KStdCleanup::deleteTrash);
  add(KStdCleanup::moveToTrashBin);
  add(KStdCleanup::hardDelete);
}

void KCleanupCollection::addUserCleanups(int number) {
  for (int i = 0; i < number; i++) {
    QString id = QString("cleanup_user_defined_%1").arg(_nextUserCleanupNo);
    QString title;

    if (_nextUserCleanupNo <= 9)
      // Provide a keyboard shortcut for cleanup #0..#9
      title = i18n("User Defined Cleanup #&%1", _nextUserCleanupNo);
    else
      // No keyboard shortcuts for cleanups #10.. - they would be duplicates
      title = i18n("User Defined Cleanup #%1", _nextUserCleanupNo);

    _nextUserCleanupNo++;

    KCleanup *cleanup = new KCleanup(id, "", title);
    Q_CHECK_PTR(cleanup);
    cleanup->setEnabled(false);

    CleanupAction *action = add(cleanup);
    if (i <= 9) {
      // Provide an application-wide keyboard accelerator for cleanup #0..#9
      action->setShortcut(
          QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_0 + i)));
    }
  }
}

void KCleanupCollection::cleanupExecuted() { emit userActivity(10); }

void KCleanupCollection::revertToDefault(int nbUserCleanups) {
  // Rebuild the default cleanup values and copy them into the existing actions.
  // We deliberately keep the QAction objects (and thus the menu/toolbar entries
  // that reference them) intact rather than deleting and recreating them.
  KCleanup *(*factories[])(QString &, QKeySequence &) = {
      KStdCleanup::openInKonqueror, KStdCleanup::openInTerminal,
      KStdCleanup::compressSubtree, KStdCleanup::makeClean,
      KStdCleanup::deleteTrash,     KStdCleanup::moveToTrashBin,
      KStdCleanup::hardDelete};

  QList<KCleanup> defaults;
  for (auto *factory : factories) {
    QString iconName;
    QKeySequence shortcut;
    KCleanup *c = factory(iconName, shortcut);
    defaults.append(*c);
    delete c;
  }

  for (int i = 0; i < nbUserCleanups; i++) {
    QString id = QString("cleanup_user_defined_%1").arg(i);
    QString title = i <= 9 ? i18n("User Defined Cleanup #&%1", i)
                           : i18n("User Defined Cleanup #%1", i);
    KCleanup c(id, "", title);
    c.setEnabled(false);
    defaults.append(c);
  }

  if (defaults.size() == cleanupActions.size())
    setCleanups(defaults);
}

QList<KCleanup> KCleanupCollection::cleanupsCopy() {
  QList<KCleanup> toReturn;
  toReturn.reserve(cleanupActions.size());
  for (int i = 0; i < cleanupActions.size(); i++)
    toReturn.append(cleanupActions[i]->cleanup());
  return toReturn;
}

void KCleanupCollection::setCleanups(QList<KCleanup> &cleanups) {
  Q_ASSERT(cleanups.size() == cleanupActions.size());
  for (int i = 0; i < cleanups.size(); i++) {
    cleanupActions[i]->cleanup() = cleanups[i];
    cleanupActions[i]->refresh();
  }
}

