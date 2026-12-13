// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <boost/test/unit_test.hpp>

#include "EnglishTextFixture.h"

namespace {
// The source texts of translations/english-plurals_en.ts.
QSet<QString> pluralSourceTexts() {
  QSet<QString> texts;
  QFile file(QStringLiteral(STA_SOURCE_DIR "/translations/english-plurals_en.ts"));
  BOOST_REQUIRE_MESSAGE(file.open(QIODevice::ReadOnly), "the English plural forms file is missing");
  QXmlStreamReader xml(&file);
  while (!xml.atEnd()) {
    if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("source")) {
      texts.insert(xml.readElementText());
    }
  }
  return texts;
}

QString unescaped(QString literal) {
  literal.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
  literal.replace(QStringLiteral("\\\""), QStringLiteral("\""));
  literal.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
  return literal;
}
}  // namespace

BOOST_FIXTURE_TEST_SUITE(EnglishPluralsTestSuite, EnglishTextFixture)

BOOST_AUTO_TEST_CASE(the_built_in_plural_forms_load) {
  BOOST_REQUIRE(loaded);
}

BOOST_AUTO_TEST_CASE(a_text_with_a_count_reads_in_singular_and_plural) {
  const char* const context = "ProjectInfoDialog";
  const char* const text = "Folder sizes measured %n minute(s) ago";
  BOOST_CHECK(QCoreApplication::translate(context, text, nullptr, 1) == "Folder sizes measured 1 minute ago");
  BOOST_CHECK(QCoreApplication::translate(context, text, nullptr, 14) == "Folder sizes measured 14 minutes ago");
  BOOST_CHECK(QCoreApplication::translate(context, text, nullptr, 0) == "Folder sizes measured 0 minutes ago");
}

BOOST_AUTO_TEST_CASE(a_text_with_a_count_and_other_words_changes_them_too) {
  const char* const text = "%n file(s) in the output folder were kept because STA did not write them.";
  BOOST_CHECK(QCoreApplication::translate("ProjectInfoLogic", text, nullptr, 1)
              == "1 file in the output folder was kept because STA did not write it.");
  BOOST_CHECK(QCoreApplication::translate("ProjectInfoLogic", text, nullptr, 3)
              == "3 files in the output folder were kept because STA did not write them.");
}

BOOST_AUTO_TEST_CASE(every_text_with_a_count_in_the_sources_has_plural_forms) {
  const QSet<QString> known = pluralSourceTexts();
  // A string literal that holds "%n": a text that is shown with a count.
  // Any character except a quote or a backslash, or a backslash and the character it escapes.
  const QRegularExpression literal(QStringLiteral(R"re("((?:[^"\\]|\\.)*%n(?:[^"\\]|\\.)*)")re"));
  QStringList missing;
  QDirIterator files(QStringLiteral(STA_SOURCE_DIR),
                     {QStringLiteral("*.cpp"), QStringLiteral("*.h"), QStringLiteral("*.ui")}, QDir::Files,
                     QDirIterator::Subdirectories);
  while (files.hasNext()) {
    const QString path = files.next();
    // Check programs and tests may name "%n" in their own words.
    if (path.contains(QStringLiteral("/tests/")) || path.contains(QStringLiteral("/checks/"))
        || path.contains(QStringLiteral("Checks.cpp")) || path.contains(QStringLiteral("/translations/"))) {
      continue;
    }
    QFile file(path);
    BOOST_REQUIRE(file.open(QIODevice::ReadOnly));
    const QString content = QString::fromUtf8(file.readAll());
    auto matches = literal.globalMatch(content);
    while (matches.hasNext()) {
      const QString text = unescaped(matches.next().captured(1));
      if (!known.contains(text)) {
        missing << text + QStringLiteral("  (in ") + path + QLatin1Char(')');
      }
    }
  }
  BOOST_CHECK_MESSAGE(missing.isEmpty(), "add English plural forms to translations/english-plurals_en.ts for:\n"
                                             + missing.join(QLatin1Char('\n')).toStdString());
}

BOOST_AUTO_TEST_SUITE_END()
