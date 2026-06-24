/*
 *   License:	LGPL - See file COPYING.LIB for details.
 *   Author:	Stefan Hundhammer <sh@suse.de>
 *              Joshua Hodosh <kdirstat@grumpypenguin.org>
 */

#include "k4dirstat.h"
#include "kcleanup.h"
#include "kstdcleanup.h"
#include "i18ncompat.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>

using namespace KDirStat;

KCleanup *KStdCleanup::openInKonqueror(QString &icon, QKeySequence &shortcut) {
#ifdef Q_OS_MACOS
  const char *fileManagerCommand = "open %p";
#else
  const char *fileManagerCommand = "xdg-open %p";
#endif
  KCleanup *cleanup = new KCleanup("cleanup_open_in_konqueror", fileManagerCommand,
                                   i18n("Open a file &browser"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(true);
  cleanup->setWorksForDotEntry(true);
  cleanup->setWorksLocalOnly(false);
  cleanup->setRefreshPolicy(KCleanup::noRefresh);
  icon = "system-file-manager";
  shortcut = QKeySequence(Qt::CTRL | Qt::Key_K);
  return cleanup;
}

KCleanup *KStdCleanup::openInTerminal(QString &icon, QKeySequence &shortcut) {
#ifdef Q_OS_MACOS
  const char *terminalCommand = "open -a Terminal %p";
#else
  const char *terminalCommand = "konsole --workdir %p";
#endif
  KCleanup *cleanup = new KCleanup("cleanup_open_in_terminal", terminalCommand,
                                   i18n("Open in &Terminal"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(true);
  cleanup->setWorksForDotEntry(true);
  cleanup->setRefreshPolicy(KCleanup::noRefresh);
  icon = "utilities-terminal";
  shortcut = QKeySequence(Qt::CTRL | Qt::Key_T);

  return cleanup;
}

KCleanup *KStdCleanup::compressSubtree(QString &iconFile, QKeySequence &) {
  // Create a bzip2 tarball of the subtree alongside it. The original folder
  // is deliberately left in place (the user removes it themselves if desired).
  KCleanup *cleanup = new KCleanup("cleanup_compress_subtree",
                                   "cd ..; tar cjvf %n.tar.bz2 %n",
                                   i18n("&Compress"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(false);
  cleanup->setWorksForDotEntry(false);
  cleanup->setRefreshPolicy(KCleanup::refreshParent);
  iconFile = "utilities-file-archiver";

  return cleanup;
}

KCleanup *KStdCleanup::makeClean(QString &, QKeySequence &) {
  KCleanup *cleanup =
      new KCleanup("cleanup_make_clean", "make clean", i18n("&make clean"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(false);
  cleanup->setWorksForDotEntry(true);
  cleanup->setRefreshPolicy(KCleanup::refreshThis);

  return cleanup;
}

KCleanup *KStdCleanup::deleteTrash(QString &, QKeySequence &) {
  KCleanup *cleanup =
      new KCleanup("cleanup_delete_trash", "rm -f *.o *~ *.bak *.auto core",
                   i18n("Delete T&rash Files"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(false);
  cleanup->setWorksForDotEntry(true);
  cleanup->setRefreshPolicy(KCleanup::refreshThis);
  cleanup->setRecurse(true);

  return cleanup;
}

KCleanup *KStdCleanup::moveToTrashBin(QString &icon, QKeySequence &shortcut) {
  KCleanup *cleanup = new TrashBinCleanup();
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(true);
  cleanup->setWorksForDotEntry(false);
  cleanup->setRefreshPolicy(KCleanup::assumeDeleted);
  /* The icon standard says the action should be "edit-trash"
     However, Oxygen doesn't have that icon, so I'm setting
     "user-trash" which will probably be the same in most
     icon sets. */
  // cleanup->setIcon(KIcon( "edit-trash" ));
  icon = "user-trash";
  shortcut = QKeySequence(Qt::CTRL | Qt::Key_X);

  return cleanup;
}

KCleanup *KStdCleanup::hardDelete(QString &icon, QKeySequence &shortcut) {
  KCleanup *cleanup = new KCleanup("cleanup_hard_delete", "rm -rf %p",
                                   i18n("&Delete (no way to undelete!)"));
  Q_CHECK_PTR(cleanup);
  cleanup->setWorksForDir(true);
  cleanup->setWorksForFile(true);
  cleanup->setWorksForDotEntry(false);
  cleanup->setAskForConfirmation(true);
  cleanup->setRefreshPolicy(KCleanup::assumeDeleted);
  icon = "edit-delete";
  shortcut = QKeySequence(Qt::CTRL | Qt::Key_Delete);

  return cleanup;
}

TrashBinCleanup::TrashBinCleanup()
    : KCleanup("cleanup_move_to_trash_bin", "",
               i18n("Delete (to Trash &Bin)")) {}

void TrashBinCleanup::execute(KDirTree * tree) {
  // Collect the paths to trash first, then confirm once for the whole batch.
  std::vector<KFileInfo *> toTrash;
  QStringList paths;
  for(auto it = tree->selection().begin(); it != tree->selection().end(); ++it) {
    if (worksFor(*it, tree)) {
      toTrash.push_back(*it);
      paths.append((*it)->url());
    }
  }

  if (toTrash.empty())
    return;

  QString msg = paths.size() == 1
      ? i18n("Move this item to the trash?\n%1", paths.first())
      : i18n("Move these %1 items to the trash?", paths.size());

  if (QMessageBox::question(k4dirstat::instance(), i18n("Move to Trash"), msg,
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
    return;

  for (size_t i = 0; i < toTrash.size(); i++) {
    const QString path = paths.at(static_cast<int>(i));
    if (QFile::moveToTrash(path)) {
      tree->deleteSubtree(toTrash[i]);
    } else {
      QMessageBox::warning(k4dirstat::instance(), i18n("Move to Trash"),
                           i18n("Could not move to trash:\n%1", path));
    }
  }
}

