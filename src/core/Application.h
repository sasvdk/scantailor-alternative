// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_APPLICATION_H_
#define SCANTAILOR_CORE_APPLICATION_H_

#include <QApplication>
#include <QTimer>
#include <QtCore/QTranslator>

#include "KeyNameTranslator.h"

class Application : public QApplication {
  Q_OBJECT
 public:
  Application(int& argc, char** argv);

  bool notify(QObject* receiver, QEvent* e) override;

  // The Mac announces a project that was double-clicked in the Finder (or dropped on the icon) with an event, not
  // with a command line argument. Other systems never send it.
  bool event(QEvent* event) override;

 signals:
  void fileOpenRequested(const QString& path);

 public:
  const QString& getCurrentLocale() const;

  void installLanguage(const QString& locale);

 private:
  void installQtLanguage(const QString& locale);

 public:
  std::list<QString> getLanguagesList() const;

  bool isPortableVersion() const;

  const QString& getPortableConfigPath() const;

 private:
  void initTranslations();

  void initPortableVersion();

  void loadFonts();

  // The plural forms of the English texts are installed whenever no other language is.
  void useEnglishPlurals(bool use);

  // Puts the Mac key names (Command, Option) in front of every text; does nothing on other systems.
  void installKeyNameTranslator();

  QTranslator m_translator;
  QTranslator m_qtTranslator;  // Qt's own texts (OK, Cancel, Copy…) in the same language (1.0.94)
  bool m_qtTranslatorInstalled = false;
#ifdef Q_OS_MACOS
  KeyNameTranslator m_keyNameTranslator;
#endif
  QTranslator m_englishPlurals;  // 1 minute / 14 minutes in English, which has no language file
  QString m_currentLocale;
  std::map<QString, QString> m_translationsMap;
  QString m_portableConfigPath;
};


#endif
