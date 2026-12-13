// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_TESTS_ENGLISHTEXTFIXTURE_H_
#define SCANTAILOR_CORE_TESTS_ENGLISHTEXTFIXTURE_H_

#include <EnglishPlurals.h>

#include <QCoreApplication>
#include <QTranslator>
#include <memory>

// The texts as the program shows them in English: the plural forms installed, as Application does at start.
struct EnglishTextFixture {
  EnglishTextFixture() {
    static int argc = 1;
    static char program[] = "core_tests";
    static char* argv[] = {program, nullptr};
    if (!QCoreApplication::instance()) {
      m_app = std::make_unique<QCoreApplication>(argc, argv);
    }
    loaded = loadEnglishPlurals(m_translator);
    QCoreApplication::installTranslator(&m_translator);
  }

  ~EnglishTextFixture() { QCoreApplication::removeTranslator(&m_translator); }

  bool loaded = false;

 private:
  std::unique_ptr<QCoreApplication> m_app;
  QTranslator m_translator;
};

#endif
