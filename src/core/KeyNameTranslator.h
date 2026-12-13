// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_KEYNAMETRANSLATOR_H_
#define SCANTAILOR_CORE_KEYNAMETRANSLATOR_H_

#include <QString>
#include <QTranslator>
#include <vector>

namespace keynames {
// Rewrites the key names in a text that is already translated for the Mac. Qt maps Qt::ControlModifier to the
// Command key and Qt::AltModifier to Option there, but STA's texts say Ctrl and Alt (Strg in German). The whole
// words Ctrl and Strg become the Command sign, Alt becomes the Option sign. Shift (Umschalt, Maj) is the same key
// on every system and stays. A word is whole when no letter, digit or underscore touches it, so Alternative and
// AltGr stay; Chinese, Japanese and Korean characters do not count as touching.
QString forMac(const QString& text);
}  // namespace keynames

// Asks the translators it wraps for the text, then passes the answer through keynames::forMac. A translator is
// the one place that every text of the program goes through, whatever its language: tr() in code and in the
// .ui files, English (no translation file) and translated alike. Installed in front of the others on the Mac only.
class KeyNameTranslator : public QTranslator {
 public:
  // The translators to ask, in the order of the program's own: the first that knows the text wins. They stay
  // owned by the caller and must be the ones that are installed; a removed translator may still hold the text of
  // the language that was used before.
  void setWrapped(std::vector<const QTranslator*> translators);

  QString translate(const char* context,
                    const char* sourceText,
                    const char* disambiguation = nullptr,
                    int n = -1) const override;

  // Always false, so that installing it announces a language change to the open windows.
  bool isEmpty() const override;

 private:
  std::vector<const QTranslator*> m_wrapped;
};

#endif
