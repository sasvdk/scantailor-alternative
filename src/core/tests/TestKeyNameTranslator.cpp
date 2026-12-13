// SPDX-License-Identifier: GPL-3.0-or-later

#include <KeyNameTranslator.h>

#include <QCoreApplication>
#include <QMap>
#include <boost/test/unit_test.hpp>

#include "EnglishTextFixture.h"

namespace {
const QString kCommand = QString(QChar(0x2318));
const QString kOption = QString(QChar(0x2325));

QString rewritten(const char* text) {
  return keynames::forMac(QString::fromUtf8(text));
}

// A language file with a few fixed answers.
class FakeTranslator : public QTranslator {
 public:
  QMap<QString, QString> answers;

  QString translate(const char*, const char* sourceText, const char*, int) const override {
    const auto found = answers.constFind(QString::fromUtf8(sourceText));
    return found == answers.constEnd() ? QString() : found.value();
  }

  bool isEmpty() const override { return false; }
};
}  // namespace

BOOST_AUTO_TEST_SUITE(KeyNameRewriteTestSuite)

BOOST_AUTO_TEST_CASE(shortcut_style_names_are_rewritten) {
  BOOST_CHECK(rewritten("Ctrl+Click") == kCommand + "+Click");
  BOOST_CHECK(rewritten("Ctrl+Shift-drag: fill") == kCommand + "+Shift-drag: fill");
  BOOST_CHECK(rewritten("Larger thumbnails (Ctrl++)") == "Larger thumbnails (" + kCommand + "++)");
  BOOST_CHECK(rewritten("Smaller thumbnails (Ctrl+-)") == "Smaller thumbnails (" + kCommand + "+-)");
  BOOST_CHECK(rewritten("Alt+Wheel - scale") == kOption + "+Wheel - scale");
  BOOST_CHECK(rewritten("Ctrl+Alt+Click to copy") == kCommand + "+" + kOption + "+Click to copy");
  BOOST_CHECK(rewritten("Shift+Ctrl-drag copies") == "Shift+" + kCommand + "-drag copies");
}

BOOST_AUTO_TEST_CASE(a_key_name_in_other_forms_is_rewritten) {
  BOOST_CHECK(rewritten("(Alt+%1)") == "(" + kOption + "+%1)");
  BOOST_CHECK(rewritten(" (Alt+%1)") == " (" + kOption + "+%1)");
  BOOST_CHECK(rewritten("Alt-drag moves") == kOption + "-drag moves");
  BOOST_CHECK(rewritten("While Alt alone is held") == "While " + kOption + " alone is held");
  BOOST_CHECK(rewritten("Hold Ctrl or Shift to drag") == "Hold " + kCommand + " or Shift to drag");
  BOOST_CHECK(rewritten("Alt") == kOption);
  BOOST_CHECK(rewritten("Ctrl, Alt.") == kCommand + ", " + kOption + ".");
  BOOST_CHECK(rewritten("Use Alt+1 to Alt+5") == "Use " + kOption + "+1 to " + kOption + "+5");
}

BOOST_AUTO_TEST_CASE(other_words_that_contain_a_key_name_stay) {
  BOOST_CHECK(rewritten("ScanTailor Alternative") == "ScanTailor Alternative");
  BOOST_CHECK(rewritten("Alternatively, Altitude, Salt, Malt") == "Alternatively, Altitude, Salt, Malt");
  BOOST_CHECK(rewritten("AltGr and Ctrlx and xCtrl") == "AltGr and Ctrlx and xCtrl");
  BOOST_CHECK(rewritten("Alt_1 and 3Alt") == "Alt_1 and 3Alt");
  BOOST_CHECK(rewritten("alt ctrl ALT CTRL") == "alt ctrl ALT CTRL");
}

BOOST_AUTO_TEST_CASE(shift_and_its_translations_stay) {
  BOOST_CHECK(rewritten("Shift+Click") == "Shift+Click");
  BOOST_CHECK(rewritten("Umschalt+Klick") == "Umschalt+Klick");
  BOOST_CHECK(rewritten("Maj+Ctrl-glisser") == "Maj+" + kCommand + "-glisser");
}

BOOST_AUTO_TEST_CASE(texts_of_other_languages) {
  BOOST_CHECK(rewritten("Verwenden Sie Strg+LMT / Umschalt+LMT")
              == "Verwenden Sie " + kCommand + "+LMT / Umschalt+LMT");
  BOOST_CHECK(rewritten("Größere Miniaturansichten (Strg++)") == "Größere Miniaturansichten (" + kCommand + "++)");
  BOOST_CHECK(rewritten("Utiliser Ctrl+Clic / Maj+Clic") == "Utiliser " + kCommand + "+Clic / Maj+Clic");
  BOOST_CHECK(rewritten("Используйте Ctrl+Клик / Shift+Клик") == "Используйте " + kCommand + "+Клик / Shift+Клик");
  BOOST_CHECK(rewritten("Ctrl+クリック / Shift+クリック") == kCommand + "+クリック / Shift+クリック");
  BOOST_CHECK(rewritten("Ctrlを押しながら") == kCommand + "を押しながら");
  BOOST_CHECK(rewritten("Ctrl+클릭 / Shift+클릭") == kCommand + "+클릭 / Shift+클릭");
  BOOST_CHECK(rewritten("Użyj Ctrl+Kliknij") == "Użyj " + kCommand + "+Kliknij");
  BOOST_CHECK(rewritten("Alt+колесо: поворот") == kOption + "+колесо: поворот");
  BOOST_CHECK(rewritten("Use Alt+1 a Alt+5 para") == "Use " + kOption + "+1 a " + kOption + "+5 para");
}

BOOST_AUTO_TEST_CASE(texts_without_key_names_are_unchanged) {
  BOOST_CHECK(rewritten("") == "");
  BOOST_CHECK(rewritten("Show in Explorer") == "Show in Explorer");
  BOOST_CHECK(rewritten("Right-click the page") == "Right-click the page");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(KeyNameTranslatorTestSuite, EnglishTextFixture)

BOOST_AUTO_TEST_CASE(an_installed_wrapper_rewrites_texts_of_the_language_file_and_plain_english) {
  FakeTranslator german;
  german.answers["Use Ctrl+Click / Shift+Click to select multiple pages."]
      = "Verwenden Sie Strg+LMT / Umschalt+LMT, um mehrere Seiten auszuwählen.";
  KeyNameTranslator wrapper;
  wrapper.setWrapped({&german});
  QCoreApplication::installTranslator(&wrapper);

  const QString translated
      = QCoreApplication::translate("ApplyDialog", "Use Ctrl+Click / Shift+Click to select multiple pages.");
  BOOST_CHECK(translated == "Verwenden Sie " + kCommand + "+LMT / Umschalt+LMT, um mehrere Seiten auszuwählen.");

  const QString english = QCoreApplication::translate("ImageView", "Use Alt+Wheel to rotate.");
  BOOST_CHECK(english == "Use " + kOption + "+Wheel to rotate.");

  const QString untouched = QCoreApplication::translate("ImageView", "Nothing special here.");
  BOOST_CHECK(untouched == "Nothing special here.");
  QCoreApplication::removeTranslator(&wrapper);

  BOOST_CHECK(QCoreApplication::translate("ImageView", "Use Alt+Wheel to rotate.") == "Use Alt+Wheel to rotate.");
}

BOOST_AUTO_TEST_CASE(counts_still_work_through_the_wrapper) {
  FakeTranslator inner;
  inner.answers["%n page(s) with Ctrl+Click"] = "%n Seite(n) mit Strg+Klick";
  KeyNameTranslator wrapper;
  wrapper.setWrapped({&inner});
  QCoreApplication::installTranslator(&wrapper);
  BOOST_CHECK(QCoreApplication::translate("X", "%n page(s) with Ctrl+Click", nullptr, 3)
              == "3 Seite(n) mit " + kCommand + "+Klick");
  QCoreApplication::removeTranslator(&wrapper);
}

BOOST_AUTO_TEST_CASE(a_text_without_a_key_name_is_left_to_the_other_translators) {
  KeyNameTranslator wrapper;
  wrapper.setWrapped({});
  BOOST_CHECK(wrapper.translate("X", "Plain text").isNull());
  BOOST_CHECK(!wrapper.isEmpty());
}

BOOST_AUTO_TEST_SUITE_END()
