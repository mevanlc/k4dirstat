/*
 *   File name:	k4dirstat.h
 *   Summary:	The K4DirStat Application
 *   License:	GPL - See file COPYING for details.
 *
 *   Author:	Stefan Hundhammer <kdirstat@gmx.de>
 *		Joshua Hodosh <kdirstat@grumpypenguin.org>
 */

#ifndef K4DIRSTAT_H
#define K4DIRSTAT_H

#include <QMainWindow>
#include <QStringList>
#include <QUrl>

class QSplitter;
class QLabel;
class QMenu;
class QAction;

namespace KDirStat {
class KCleanupCollection;
class KDirTreeView;
class KDirTreeViewItem;
class KDirTree;
class KFileInfo;
class KSettingsDialog;
class KTreemapView;
class KTreemapTile;
} // namespace KDirStat

using namespace KDirStat;

/**
 * Main window for k4dirstat. Handles the menus, toolbars and status bar.
 *
 * @short Main window class
 **/
class k4dirstat : public QMainWindow {
  Q_OBJECT
public:
  k4dirstat();

  static k4dirstat *instance() { return instance_; }

  virtual ~k4dirstat();

  /**
   * Open a local directory URL.
   **/
  void openURL(const QUrl &url);

  /**
   * Return the main window's @ref KDirTreeView.
   **/
  KDirTreeView *treeView() const { return _treeView; }

  /**
   * Returns the main window's @ref KTreemapView or 0 if there is none.
   **/
  KTreemapView *treemapView() const { return _treemapView; }

public slots:
  /**
   * Ask the user for a directory tree to open.
   **/
  void fileAskOpenDir();

  void refreshAll();
  void refreshSelected();
  void stopReading();

  /**
   * Open a directory tree from the "recent" menu.
   **/
  void fileOpenRecent(const QUrl &url);

  void fileCloseDir();
  void editCopy();

  /**
   * Notification that the view's selection has changed.
   **/
  void selectionChanged(KDirTree *);

  /**
   * Ask user what application to open a file or directory with.
   **/
  void cleanupOpenWith();

  void toggleTreemapView();
  void treemapZoomIn();
  void treemapZoomOut();
  void treemapSelectParent();
  void treemapRebuild();

  /**
   * Invoke online help about treemaps.
   **/
  void treemapHelp();

  /**
   * Open settings dialog.
   **/
  void preferences();

  /**
   * Show the about box.
   **/
  void about();

  void statusMsg(const QString &text);

  void contextMenu(const QPoint &pos);
  void contextMenu(KTreemapTile *tile, const QPoint &pos);

  void createTreemapView();
  void createTreemapViewDelayed();
  void deleteTreemapView();

  void readMainWinConfig();
  void saveMainWinConfig();

  void revertCleanupsToDefaults();

  KCleanupCollection *cleanupCollection() { return _cleanupCollection; }

  void updateActions();

  void askWriteCache();
  void askReadCache();

private slots:
  void triggerSaveConfig();
  void openRecentTriggered(QAction *action);

signals:
  void readConfig();
  void saveConfig();

protected:
  void initCleanups();
  void initStatusBar();
  void setupActions();
  void setupMenus();

  // Recent directories handling (replaces KRecentFilesAction).
  void addRecentUrl(const QUrl &url);
  void loadRecentUrls();
  void saveRecentUrls();
  void rebuildRecentMenu();

  /**
   * Find a cleanup QAction by its id (objectName), or 0 if not present.
   **/
  QAction *cleanupAction(const QString &id) const;

  // Widgets

  QSplitter *_splitter;
  KDirTreeView *_treeView;
  KTreemapView *_treemapView;
  QMenu *_treeViewContextMenu;
  QMenu *_treemapContextMenu;
  KDirStat::KSettingsDialog *_settingsDialog;
  QLabel *_freeSpaceLabel;

  QAction *_fileAskOpenDir;
  QMenu *_fileOpenRecent;
  QAction *_fileCloseDir;
  QAction *_fileRefreshAll;
  QAction *_fileRefreshSelected;
  QAction *_fileReadExcludedDir;
  QAction *_fileContinueReadingAtMountPoint;
  QAction *_fileStopReading;
  QAction *_fileAskWriteCache;
  QAction *_fileAskReadCache;
  QAction *_fileQuit;
  QAction *_editCopy;
  QAction *_cleanupOpenWith;
  QAction *_treemapZoomIn;
  QAction *_treemapZoomOut;
  QAction *_treemapSelectParent;
  QAction *_treemapRebuild;
  QAction *_treemapHelp;
  QAction *_preferences;
  QAction *_showTreemapView;

  QStringList _recentUrls;

  KCleanupCollection *_cleanupCollection;

  int _treemapViewHeight;

private:
  static k4dirstat *instance_;
};

#endif // K4DIRSTAT_H
