/*
 *   File name:	main.cpp
 *   Summary:	Main program for KDirStat
 *   License:	GPL - See file COPYING for details.
 *
 *   Author:	Stefan Hundhammer <kdirstat@gmx.de>
 *		Joshua Hodosh <kdirstat@grumpypenguin.org>
 */

#include "k4dirstat.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QIcon>
#include <QUrl>

#define STRINGIFY(x) #x
#define EXPAND(x) STRINGIFY(x)
static const char version[] = EXPAND(K4DIRSTAT_VERSION);

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName("k4dirstat");
  QCoreApplication::setApplicationName("k4dirstat");
  app.setApplicationVersion(version);
  app.setApplicationDisplayName("k4dirstat");
  app.setWindowIcon(QIcon::fromTheme("k4dirstat"));

  QCommandLineParser parser;
  parser.setApplicationDescription(
      QStringLiteral("k4dirstat - Directory statistics.\n\n"
                     "Shows where all your disk space has gone\n"
                     "and helps you clean it up."));
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addPositionalArgument("Dir", "Directory to open");
  parser.process(app);

  k4dirstat *kdirstat = new k4dirstat;
  kdirstat->show();

  QStringList args = parser.positionalArguments();
  if (args.isEmpty()) {
    kdirstat->fileAskOpenDir();
  } else {
    // Process command line argument as a path to scan
    QUrl u = QUrl::fromUserInput(args[0], QDir::currentPath(),
                                 QUrl::AssumeLocalFile);
    kdirstat->openURL(
        u.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments));
  }

  return app.exec();
}
