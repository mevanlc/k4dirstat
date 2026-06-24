/*
 *   File name:	k4dirstat.cpp
 *   Summary:	The K4DirStat Application
 *   License:	GPL - See file COPYING for details.
 *
 *   Author:	Stefan Hundhammer <kdirstat@gmx.de>
 *		Joshua Hodosh <kdirstat@grumpypenguin.org>
 */

#include "k4dirstat.h"

#include <QtGui/QDropEvent>
#include <QtGui/QPainter>

#include <QClipboard>
#include <QDesktopServices>
#include <QFileDialog>
#include <QGuiApplication>
#include <QIcon>
#include <QLabel>
#include <QList>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QRegExp>
#include <QScreen>
#include <QSplitter>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTimer>
#include <QToolBar>
#include <unistd.h>

#include "i18ncompat.h"
#include "kconfigcompat.h"

#include "kcleanupcollection.h"
#include "kcleanupcollection_p.h"
#include "kdirstatsettings.h"
#include "kdirtree.h"
#include "kdirtreecache.h"
#include "kdirtreeview.h"
#include "kexcluderules.h"
#include "ktreemaptile.h"
#include "ktreemapview.h"

#define USER_CLEANUPS 10 // Number of user cleanup actions
#define RECENT_MAX 10    // Max number of recent directories to remember

using namespace KDirStat;

static QIcon icon(const QString &iconName) {
  return QIcon::fromTheme(iconName);
}

k4dirstat *k4dirstat::instance_ = NULL;

k4dirstat::k4dirstat() : QMainWindow() {
  Q_ASSERT(instance_ == NULL);
  instance_ = this;
  // accept dnd
  setAcceptDrops(true);

  // Those will be created delayed, only when needed

  _settingsDialog = 0;
  _treemapView = 0;
  _treemapViewHeight = 0;

  connect(QCoreApplication::instance(), SIGNAL(aboutToQuit()), this,
          SLOT(triggerSaveConfig()));

  // Set up internal (mainWin -> mainWin) connections

  connect(this, SIGNAL(readConfig(void)), this, SLOT(readMainWinConfig(void)));
  connect(this, SIGNAL(saveConfig(void)), this, SLOT(saveMainWinConfig(void)));

  // Create main window

  _splitter = new QSplitter(Qt::Vertical, this);
  setCentralWidget(_splitter);

  _treeView = new KDirTreeView(_splitter);

  connect(_treeView, SIGNAL(progressInfo(const QString &)), this,
          SLOT(statusMsg(const QString &)));

  connect(_treeView->tree(), SIGNAL(selectionChanged(KDirTree*)), this,
          SLOT(selectionChanged(KDirTree*)));

  connect(_treeView, SIGNAL(contextMenu(const QPoint &)),
          this, SLOT(contextMenu(const QPoint &)));

  connect(this, SIGNAL(readConfig()), _treeView, SLOT(readConfig()));
  connect(this, SIGNAL(saveConfig()), _treeView, SLOT(saveConfig()));

  connect(_treeView, SIGNAL(finished()), this,
          SLOT(createTreemapViewDelayed()));
  connect(_treeView, SIGNAL(aborted()), this, SLOT(createTreemapViewDelayed()));
  connect(_treeView, SIGNAL(startingReading()), this,
          SLOT(deleteTreemapView()));

  connect(_treeView, SIGNAL(startingReading()), this, SLOT(updateActions()));
  connect(_treeView, SIGNAL(finished()), this, SLOT(updateActions()));
  connect(_treeView, SIGNAL(aborted()), this, SLOT(updateActions()));

  // set up the elements of the status bar
  initStatusBar();

  // then, setup our actions
  setupActions();

  // setup the cleanup actions
  initCleanups();

  // build the menus, toolbar and context menus from the actions
  setupMenus();

  _freeSpaceLabel = new QLabel();
  statusBar()->addPermanentWidget(_freeSpaceLabel);
  statusBar()->show();

  loadRecentUrls();
  readMainWinConfig();

  // Disable certain actions at startup

  _editCopy->setEnabled(false);
  _fileRefreshAll->setEnabled(false);
  _fileRefreshSelected->setEnabled(false);
  updateActions();
}

k4dirstat::~k4dirstat() {}

void k4dirstat::setupActions() {
  _fileAskOpenDir = new QAction(icon("document-open"), i18n("&Open Directory..."), this);
  _fileAskOpenDir->setShortcut(QKeySequence::Open);
  connect(_fileAskOpenDir, SIGNAL(triggered()), this, SLOT(fileAskOpenDir()));

  _fileOpenRecent = new QMenu(i18n("Open &Recent"), this);
  _fileOpenRecent->setIcon(icon("document-open-recent"));
  connect(_fileOpenRecent, SIGNAL(triggered(QAction *)), this,
          SLOT(openRecentTriggered(QAction *)));

  _fileCloseDir = new QAction(i18n("&Close"), this);
  _fileCloseDir->setShortcut(QKeySequence::Close);
  connect(_fileCloseDir, SIGNAL(triggered()), this, SLOT(fileCloseDir()));

  _fileRefreshAll = new QAction(icon("document-revert"), i18n("Refresh &All"), this);
  connect(_fileRefreshAll, SIGNAL(triggered()), this, SLOT(refreshAll()));

  _fileRefreshSelected = new QAction(i18n("Refresh &Selected"), this);
  connect(_fileRefreshSelected, SIGNAL(triggered()), this, SLOT(refreshSelected()));

  _fileReadExcludedDir = new QAction(i18n("Read &Excluded Directory"), this);
  connect(_fileReadExcludedDir, SIGNAL(triggered()), this, SLOT(refreshSelected()));

  _fileContinueReadingAtMountPoint =
      new QAction(icon("drive-harddisk"), i18n("Continue Reading at &Mount Point"), this);
  connect(_fileContinueReadingAtMountPoint, SIGNAL(triggered()), this,
          SLOT(refreshSelected()));

  _fileStopReading = new QAction(icon("process-stop"), i18n("Stop Rea&ding"), this);
  connect(_fileStopReading, SIGNAL(triggered()), this, SLOT(stopReading()));

  _fileAskWriteCache = new QAction(icon("document-export"), i18n("&Write to Cache File..."), this);
  connect(_fileAskWriteCache, SIGNAL(triggered()), this, SLOT(askWriteCache()));

  _fileAskReadCache = new QAction(icon("document-import"), i18n("&Read Cache File..."), this);
  connect(_fileAskReadCache, SIGNAL(triggered()), this, SLOT(askReadCache()));

  _fileQuit = new QAction(icon("application-exit"), i18n("&Quit"), this);
  _fileQuit->setShortcut(QKeySequence::Quit);
  connect(_fileQuit, SIGNAL(triggered()), QCoreApplication::instance(), SLOT(quit()));

  _editCopy = new QAction(icon("edit-copy"), i18n("&Copy"), this);
  _editCopy->setShortcut(QKeySequence::Copy);
  connect(_editCopy, SIGNAL(triggered()), this, SLOT(editCopy()));

  _cleanupOpenWith = new QAction(i18n("Open With"), this);
  connect(_cleanupOpenWith, SIGNAL(triggered()), this, SLOT(cleanupOpenWith()));

  _treemapZoomIn = new QAction(icon("zoom-in"), i18n("Zoom in"), this);
  _treemapZoomIn->setShortcut(Qt::Key_Plus);
  connect(_treemapZoomIn, SIGNAL(triggered()), this, SLOT(treemapZoomIn()));

  _treemapZoomOut = new QAction(icon("zoom-out"), i18n("Zoom out"), this);
  _treemapZoomOut->setShortcut(Qt::Key_Minus);
  connect(_treemapZoomOut, SIGNAL(triggered()), this, SLOT(treemapZoomOut()));

  _treemapSelectParent = new QAction(icon("go-up"), i18n("Select Parent"), this);
  _treemapSelectParent->setShortcut(Qt::Key_Asterisk);
  connect(_treemapSelectParent, SIGNAL(triggered()), this, SLOT(treemapSelectParent()));

  _treemapRebuild = new QAction(i18n("Rebuild Treemap"), this);
  connect(_treemapRebuild, SIGNAL(triggered()), this, SLOT(treemapRebuild()));

  _showTreemapView = new QAction(i18n("Show Treemap"), this);
  _showTreemapView->setCheckable(true);
  _showTreemapView->setShortcut(Qt::Key_F9);
  connect(_showTreemapView, SIGNAL(triggered()), this, SLOT(toggleTreemapView()));

  _treemapHelp = new QAction(icon("help-contents"), i18n("Help about Treemaps"), this);
  connect(_treemapHelp, SIGNAL(triggered()), this, SLOT(treemapHelp()));

  _preferences = new QAction(icon("configure"), i18n("&Configure k4dirstat..."), this);
  _preferences->setShortcut(QKeySequence::Preferences);
  connect(_preferences, SIGNAL(triggered()), this, SLOT(preferences()));

  _fileAskOpenDir->setStatusTip(i18n("Opens a directory"));
  _fileCloseDir->setStatusTip(i18n("Closes the current directory"));
  _fileRefreshAll->setStatusTip(i18n("Re-reads the entire directory tree"));
  _fileRefreshSelected->setStatusTip(i18n("Re-reads the selected subtree"));
  _fileReadExcludedDir->setStatusTip(
      i18n("Scan directory tree that was previously excluded"));
  _fileContinueReadingAtMountPoint->setStatusTip(
      i18n("Scan mounted file systems"));
  _fileStopReading->setStatusTip(i18n("Stops directory reading"));
  _fileAskWriteCache->setStatusTip(
      i18n("Writes the current directory tree to a cache file that can be "
           "loaded much faster"));
  _fileAskReadCache->setStatusTip(
      i18n("Reads a directory tree from a cache file"));
  _fileQuit->setStatusTip(i18n("Quits the application"));
  _editCopy->setStatusTip(
      i18n("Copies the URL of the selected item to the clipboard"));
  _cleanupOpenWith->setStatusTip(
      i18n("Open file or directory with arbitrary application"));
  _showTreemapView->setStatusTip(i18n("Enables/disables the treemap view"));
  _treemapZoomIn->setStatusTip(i18n("Zoom treemap in"));
  _treemapZoomOut->setStatusTip(i18n("Zoom treemap out"));
  _treemapSelectParent->setStatusTip(i18n("Select parent"));
  _treemapRebuild->setStatusTip(
      i18n("Rebuild treemap to fit into available space"));
  _preferences->setStatusTip(i18n("Opens the preferences dialog"));
}

void k4dirstat::setupMenus() {
  // File menu
  QMenu *fileMenu = menuBar()->addMenu(i18n("&File"));
  fileMenu->addAction(_fileAskOpenDir);
  fileMenu->addMenu(_fileOpenRecent);
  fileMenu->addSeparator();
  fileMenu->addAction(_fileRefreshAll);
  fileMenu->addAction(_fileRefreshSelected);
  fileMenu->addSeparator();
  fileMenu->addAction(_fileReadExcludedDir);
  fileMenu->addAction(_fileContinueReadingAtMountPoint);
  fileMenu->addAction(_fileStopReading);
  fileMenu->addSeparator();
  fileMenu->addAction(_fileAskWriteCache);
  fileMenu->addAction(_fileAskReadCache);
  fileMenu->addSeparator();
  fileMenu->addAction(_fileCloseDir);
  fileMenu->addAction(_fileQuit);

  // Actions menu (cleanups)
  const QList<CleanupAction *> &cleanups = _cleanupCollection->actions();
  QMenu *actionsMenu = menuBar()->addMenu(i18n("&Actions"));
  actionsMenu->addAction(_cleanupOpenWith);
  actionsMenu->addSeparator();
  for (int i = 0; i < cleanups.size(); i++) {
    if (i == 7)
      actionsMenu->addSeparator(); // separate std and user cleanups
    actionsMenu->addAction(cleanups[i]);
  }

  // Treemap menu
  QMenu *treemapMenu = menuBar()->addMenu(i18n("&Treemap"));
  treemapMenu->addAction(_showTreemapView);
  treemapMenu->addSeparator();
  treemapMenu->addAction(_treemapZoomIn);
  treemapMenu->addAction(_treemapZoomOut);
  treemapMenu->addAction(_treemapSelectParent);
  treemapMenu->addAction(_treemapRebuild);
  treemapMenu->addSeparator();
  treemapMenu->addAction(_treemapHelp);

  // Settings menu
  QMenu *settingsMenu = menuBar()->addMenu(i18n("&Settings"));
  settingsMenu->addAction(_showTreemapView);
  settingsMenu->addAction(_preferences);

  // Help menu
  QMenu *helpMenu = menuBar()->addMenu(i18n("&Help"));
  QAction *aboutAction = helpMenu->addAction(i18n("&About k4dirstat"));
  connect(aboutAction, SIGNAL(triggered()), this, SLOT(about()));
  QAction *aboutQtAction = helpMenu->addAction(i18n("About &Qt"));
  connect(aboutQtAction, SIGNAL(triggered()), qApp, SLOT(aboutQt()));

  // Main toolbar
  QToolBar *toolBar = addToolBar(i18n("Main Toolbar"));
  toolBar->setObjectName("mainToolBar");
  toolBar->addAction(_fileAskOpenDir);
  toolBar->addAction(_fileRefreshAll);
  toolBar->addAction(_fileStopReading);
  toolBar->addSeparator();
  toolBar->addAction(_editCopy);
  toolBar->addSeparator();
  if (QAction *a = cleanupAction("cleanup_open_in_konqueror")) toolBar->addAction(a);
  if (QAction *a = cleanupAction("cleanup_open_in_terminal")) toolBar->addAction(a);
  if (QAction *a = cleanupAction("cleanup_compress_subtree")) toolBar->addAction(a);
  if (QAction *a = cleanupAction("cleanup_move_to_trash_bin")) toolBar->addAction(a);
  if (QAction *a = cleanupAction("cleanup_hard_delete")) toolBar->addAction(a);
  toolBar->addSeparator();
  toolBar->addAction(_treemapZoomIn);
  toolBar->addAction(_treemapZoomOut);

  // Context menu for the tree view
  _treeViewContextMenu = new QMenu(this);
  _treeViewContextMenu->addAction(_editCopy);
  _treeViewContextMenu->addSeparator();
  _treeViewContextMenu->addAction(_fileRefreshAll);
  _treeViewContextMenu->addAction(_fileRefreshSelected);
  _treeViewContextMenu->addAction(_fileReadExcludedDir);
  _treeViewContextMenu->addAction(_fileContinueReadingAtMountPoint);
  _treeViewContextMenu->addSeparator();
  _treeViewContextMenu->addAction(_cleanupOpenWith);
  _treeViewContextMenu->addSeparator();
  for (int i = 0; i < cleanups.size(); i++) {
    if (i == 7)
      _treeViewContextMenu->addSeparator();
    _treeViewContextMenu->addAction(cleanups[i]);
  }

  // Context menu for the treemap
  _treemapContextMenu = new QMenu(this);
  _treemapContextMenu->addAction(_treemapZoomIn);
  _treemapContextMenu->addAction(_treemapZoomOut);
  _treemapContextMenu->addAction(_treemapSelectParent);
  _treemapContextMenu->addAction(_treemapRebuild);
  _treemapContextMenu->addSeparator();
  _treemapContextMenu->addAction(_treemapHelp);
  _treemapContextMenu->addSeparator();
  _treemapContextMenu->addAction(_fileRefreshAll);
  _treemapContextMenu->addSeparator();
  _treemapContextMenu->addAction(_cleanupOpenWith);
  _treemapContextMenu->addSeparator();
  for (int i = 0; i < cleanups.size(); i++) {
    if (i == 7)
      _treemapContextMenu->addSeparator();
    _treemapContextMenu->addAction(cleanups[i]);
  }
}

QAction *k4dirstat::cleanupAction(const QString &id) const {
  const QList<CleanupAction *> &cleanups = _cleanupCollection->actions();
  for (CleanupAction *a : cleanups) {
    if (a->objectName() == id)
      return a;
  }
  return nullptr;
}

void k4dirstat::initCleanups() {
  _cleanupCollection = new KCleanupCollection(this);
  _cleanupCollection->setParent(this);
  Q_CHECK_PTR(_cleanupCollection);
  _cleanupCollection->addStdCleanups();
  _cleanupCollection->addUserCleanups(USER_CLEANUPS);
  _cleanupCollection->readConfig();

  connect(_treeView->tree(), SIGNAL(selectionChanged(KDirTree*)),
          _cleanupCollection, SIGNAL(selectionChanged(KDirTree*)));

  connect(this, SIGNAL(readConfig(void)), _cleanupCollection,
          SLOT(readConfig(void)));

  connect(this, SIGNAL(saveConfig(void)), _cleanupCollection,
          SLOT(saveConfig(void)));
}

void k4dirstat::revertCleanupsToDefaults() {
  _cleanupCollection->revertToDefault(USER_CLEANUPS);
}

void k4dirstat::initStatusBar() { statusBar()->showMessage(i18n("Ready.")); }

void k4dirstat::openURL(const QUrl &url) {
  statusMsg(i18n("Opening directory..."));

  _treeView->openURL(url);
  addRecentUrl(url);
  _fileRefreshAll->setEnabled(true);
  setWindowTitle(url.fileName().isEmpty() ? url.toString() : url.fileName());

  statusMsg(i18n("Ready."));
}

//============================================================================
//			      Recent directories
//============================================================================

void k4dirstat::addRecentUrl(const QUrl &url) {
  QString s = url.toString();
  if (s.isEmpty())
    return;
  _recentUrls.removeAll(s);
  _recentUrls.prepend(s);
  while (_recentUrls.size() > RECENT_MAX)
    _recentUrls.removeLast();
  saveRecentUrls();
  rebuildRecentMenu();
}

void k4dirstat::loadRecentUrls() {
  KConfigGroup config = KSharedConfig::openConfig()->group("Recent Dirs");
  _recentUrls = config.readEntry("Files", QStringList());
  while (_recentUrls.size() > RECENT_MAX)
    _recentUrls.removeLast();
  rebuildRecentMenu();
}

void k4dirstat::saveRecentUrls() {
  KConfigGroup config = KSharedConfig::openConfig()->group("Recent Dirs");
  config.writeEntry("Files", _recentUrls);
}

void k4dirstat::rebuildRecentMenu() {
  _fileOpenRecent->clear();
  for (const QString &s : _recentUrls) {
    QAction *a = _fileOpenRecent->addAction(s);
    a->setData(s);
  }
  _fileOpenRecent->setEnabled(!_recentUrls.isEmpty());
}

void k4dirstat::openRecentTriggered(QAction *action) {
  if (action)
    fileOpenRecent(QUrl(action->data().toString()));
}

void k4dirstat::readMainWinConfig() {
  KConfigGroup config = KSharedConfig::openConfig()->group("General Options");

  _showTreemapView->setChecked(config.readEntry("Show Treemap", true));
  toggleTreemapView();

  _treemapViewHeight = config.readEntry("TreemapViewHeight", 250);

  QSize size = config.readEntry("Geometry", QSize(1024, 768));
  if (!size.isEmpty()) {
    resize(size);

    // Only the window size is persisted, not its position, so center the
    // window on the available area of the screen it will appear on.
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
      const QRect available = screen->availableGeometry();
      move(available.x() + (available.width() - size.width()) / 2,
           available.y() + (available.height() - size.height()) / 2);
    }
  }

  config = KSharedConfig::openConfig()->group("Animation");
  _treeView->enablePacManAnimation(config.readEntry("DirTreePacMan", false));

  config = KSharedConfig::openConfig()->group("Exclude");
  QStringList excludeRules = config.readEntry("ExcludeRules", QStringList());
  KExcludeRules::excludeRules()->clear();

  for (QStringList::Iterator it = excludeRules.begin();
       it != excludeRules.end(); ++it) {
    QString ruleText = *it;
    KExcludeRules::excludeRules()->add(new KExcludeRule(QRegExp(ruleText)));
  }
}

void k4dirstat::saveMainWinConfig() {
  KConfigGroup config = KSharedConfig::openConfig()->group("General Options");
  config.writeEntry("Show Treemap", _showTreemapView->isChecked());
  config.writeEntry("Geometry", size());
  if (_treemapView)
    config.writeEntry("TreemapViewHeight", _treemapView->height());
}

//============================================================================
//				     Slots
//============================================================================

void k4dirstat::fileAskOpenDir() {
  statusMsg(i18n("Opening directory..."));
  QUrl url =
      QFileDialog::getExistingDirectoryUrl(this, i18n("Open Directory..."));

  if (!url.isEmpty())
    openURL(url);

  statusMsg(i18n("Ready."));
}

void k4dirstat::fileOpenRecent(const QUrl &url) {
  statusMsg(i18n("Opening directory..."));

  if (!url.isEmpty())
    openURL(fixedUrl(url.url()));

  statusMsg(i18n("Ready."));
}

void k4dirstat::fileCloseDir() {
  statusMsg(i18n("Closing directory..."));

  _treeView->clear();
  _fileRefreshAll->setEnabled(false);
  close();

  statusMsg(i18n("Ready."));
}

void k4dirstat::refreshAll() {
  statusMsg(i18n("Refreshing directory tree..."));
  _treeView->refreshAll();
  statusMsg(i18n("Ready."));
}

void k4dirstat::refreshSelected() {
  statusMsg(i18n("Refreshing selected subtree..."));
  auto sel = _treeView->tree()->selection();
  for(auto it = sel.begin(); it != sel.end(); ++it)
    if(!(*it)->isDotEntry())
    _treeView->tree()->refresh(*it);
  statusMsg(i18n("Ready."));
}

void k4dirstat::stopReading() { _treeView->abortReading(); }

void k4dirstat::askWriteCache() {
  QString file_name;

  do {
    file_name = QFileDialog::getSaveFileName(this, i18n("Write to Cache File"),
                                             DEFAULT_CACHE_NAME);

    if (file_name.isEmpty()) // user hit "cancel"
      return;

    if (access(file_name.toLatin1(), F_OK) == 0) // file exists
    {
      auto msg = i18n("File %1 exists. Overwrite?", file_name);
      auto title = i18n("Overwrite?");
      int button = QMessageBox::question(this, title, msg,
          QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
          QMessageBox::No);
      if (button == QMessageBox::No)
        file_name = "";
      if (button == QMessageBox::Cancel)
        return;
    }
  } while (file_name.isEmpty());

  statusMsg(i18n("Writing cache file..."));

  if (!_treeView || !_treeView->writeCache(file_name)) {
    QString errMsg = i18n("Error writing cache file %1", file_name);
    statusMsg(errMsg);
    QMessageBox::critical(this, i18n("Write Error"), errMsg);
  }

  statusMsg(i18n("Wrote cache file %1", file_name));
}

void k4dirstat::askReadCache() {
  QString file_name = QFileDialog::getOpenFileName(
      this, i18n("Read Cache File"), DEFAULT_CACHE_NAME);

  if (!file_name.isNull() && _treeView) {
    statusMsg(i18n("Reading cache file..."));
    _fileRefreshAll->setEnabled(true);
    _treeView->readCache(file_name);
  }
}

void k4dirstat::editCopy() {
  if (_treeView->selection()) {
    QGuiApplication *app =
        dynamic_cast<QGuiApplication *>(QCoreApplication::instance());
    if (app)
      app->clipboard()->setText(_treeView->selection()->url());
  }
}

void k4dirstat::cleanupOpenWith() {
  if (!_treeView->selection())
    return;

  KFileInfo *sel = _treeView->selection();

  if (sel->isDotEntry())
    return;

  // Let the user pick an executable, then launch it with the item's path.
  QString exe = QFileDialog::getOpenFileName(
      this, i18n("Open With - Choose an Application"));

  if (exe.isEmpty())
    return;

  QProcess::startDetached(exe, QStringList() << sel->url());
}

bool atLeastOneNotDotEntry(KDirTree * tree) {
  auto sel = tree->selection();
  for(auto it = sel.begin(); it != sel.end(); ++it) {
    if((*it)->isDotEntry())
      return false;
  }
  return true;
}

void k4dirstat::selectionChanged(KDirTree* tree) {
  _fileRefreshSelected->setEnabled(atLeastOneNotDotEntry(tree));
  if (tree->selection().size() == 1) {
     KFileInfo * selection = tree->selection()[0];
    _editCopy->setEnabled(true);
    _cleanupOpenWith->setEnabled(!selection->isDotEntry());
    _fileReadExcludedDir->setEnabled(selection->isExcluded());

    if (selection->isMountPoint() &&
        selection->readState() == KDirOnRequestOnly) {
      _fileContinueReadingAtMountPoint->setEnabled(true);
    } else
      _fileContinueReadingAtMountPoint->setEnabled(false);

    statusMsg(selection->url());
    QStorageInfo i(selection->url());
    if(i.isValid())
      _freeSpaceLabel->setText(formatSize(i.bytesFree()) + " free");
  } else {
    _editCopy->setEnabled(false);
    _fileContinueReadingAtMountPoint->setEnabled(false);
    _cleanupOpenWith->setEnabled(false);
    statusMsg("");
  }

  updateActions();
}

void k4dirstat::updateActions() {
  _treemapZoomIn->setEnabled(_treemapView && _treemapView->canZoomIn());
  _treemapZoomOut->setEnabled(_treemapView && _treemapView->canZoomOut());
  _treemapRebuild->setEnabled(_treemapView && _treemapView->rootTile());
  _treemapSelectParent->setEnabled(_treemapView &&
                                   _treemapView->canSelectParent());

  if (_treeView->tree() && _treeView->tree()->isBusy())
    _fileStopReading->setEnabled(true);
  else
    _fileStopReading->setEnabled(false);
}

void k4dirstat::treemapZoomIn() {
  if (_treemapView) {
    _treemapView->zoomIn();
    updateActions();
  }
}

void k4dirstat::treemapZoomOut() {
  if (_treemapView) {
    _treemapView->zoomOut();
    updateActions();
  }
}

void k4dirstat::treemapSelectParent() {
  if (_treemapView) {
    _treemapView->selectParent();
    updateActions();
  }
}

void k4dirstat::treemapRebuild() {
  if (_treemapView) {
    _treemapView->rebuildTreemap();
    updateActions();
  }
}

void k4dirstat::treemapHelp() {
  QDesktopServices::openUrl(
      QUrl("https://github.com/jeromerobert/k4dirstat/"));
}

void k4dirstat::toggleTreemapView() {
  if (_showTreemapView->isChecked()) {
    if (!_treemapView)
      createTreemapView();
  } else {
    if (_treemapView)
      deleteTreemapView();
  }
}

void k4dirstat::preferences() {
  if (_settingsDialog && _settingsDialog->isVisible())
    return;
  _settingsDialog = new KDirStat::KSettingsDialog(this);
  _settingsDialog->show();
}

void k4dirstat::about() {
  QMessageBox::about(
      this, i18n("About k4dirstat"),
      i18n("<h3>k4dirstat %1</h3>"
           "<p>Directory statistics &mdash; shows where all your disk space "
           "has gone and helps you clean it up.</p>"
           "<p>&copy; 2015-2019 J&eacute;r&ocirc;me Robert, "
           "&copy; 2010 Joshua Hodosh, "
           "&copy; 1999-2008 Stefan Hundhammer</p>"
           "<p><a href=\"https://github.com/jeromerobert/k4dirstat\">"
           "https://github.com/jeromerobert/k4dirstat</a></p>",
           QCoreApplication::applicationVersion()));
}

void k4dirstat::statusMsg(const QString &text) {
  statusBar()->showMessage(text);
}

void k4dirstat::contextMenu(const QPoint &pos) {
  if (_treeViewContextMenu)
    _treeViewContextMenu->popup(pos);
}

void k4dirstat::contextMenu(KTreemapTile *tile, const QPoint &pos) {
  NOT_USED(tile);

  if (_treemapContextMenu)
    _treemapContextMenu->popup(pos);
}

void k4dirstat::createTreemapViewDelayed() {
  QTimer::singleShot(0, this, SLOT(createTreemapView()));
}

void k4dirstat::createTreemapView() {
  if (!_showTreemapView->isChecked() || !_treeView->tree())
    return;

  if (_treemapView)
    delete _treemapView;

  _treemapView =
      new KTreemapView(_treeView->tree(), _splitter,
                       QSize(_splitter->width(), _treemapViewHeight));
  Q_CHECK_PTR(_treemapView);

  connect(_treemapView, SIGNAL(contextMenu(KTreemapTile *, const QPoint &)),
          this, SLOT(contextMenu(KTreemapTile *, const QPoint &)));

  connect(_treemapView, SIGNAL(treemapChanged()), this, SLOT(updateActions()));

  _treemapView->show(); // QSplitter needs explicit show() for new children
  updateActions();
}

void k4dirstat::deleteTreemapView() {
  if (_treemapView) {
    _treemapViewHeight = _treemapView->height();

    delete _treemapView;
    _treemapView = 0;
  }

  updateActions();
}

void k4dirstat::triggerSaveConfig() { emit saveConfig(); }
