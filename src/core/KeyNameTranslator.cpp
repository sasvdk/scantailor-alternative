// SPDX-License-Identifier: GPL-3.0-or-later
#include "KeyNameTranslator.h"

namespace {
struct KeyName {
  QLatin1String name;
  QChar symbol;
};

// U+2318 PLACE OF INTEREST SIGN is the Command key, U+2325 OPTION KEY is Option.
const KeyName kKeyNames[] = {
    {QLatin1String("Ctrl"), QChar(0x2318)},
    {QLatin1String("Strg"), QChar(0x2318)},
    {QLatin1String("Alt"), QChar(0x2325)},
};

bool isCjk(QChar character) {
  switch (QChar::script(character.unicode())) {
    case QChar::Script_Han:
    case QChar::Script_Hiragana:
    case QChar::Script_Katakana:
    case QChar::Script_Hangul:
      return true;
    default:
      return false;
  }
}

// Japanese and Korean write Ctrl directly before a particle, with no space, so their characters end the word.
bool isWordCharacter(QChar character) {
  if (isCjk(character)) {
    return false;
  }
  return character.isLetterOrNumber() || character == QLatin1Char('_');
}

// The key name that starts at position, or nullptr.
const KeyName* keyNameAt(const QString& text, int position) {
  if (position > 0 && isWordCharacter(text.at(position - 1))) {
    return nullptr;
  }
  for (const KeyName& key : kKeyNames) {
    const int end = position + key.name.size();
    if (QStringView(text).mid(position, key.name.size()) != key.name) {
      continue;
    }
    if (end < text.size() && isWordCharacter(text.at(end))) {
      continue;
    }
    return &key;
  }
  return nullptr;
}
}  // namespace

namespace keynames {
QString forMac(const QString& text) {
  QString result;
  result.reserve(text.size());
  int position = 0;
  while (position < text.size()) {
    const KeyName* key = keyNameAt(text, position);
    if (key) {
      result += key->symbol;
      position += key->name.size();
    } else {
      result += text.at(position);
      ++position;
    }
  }
  return result;
}
}  // namespace keynames

void KeyNameTranslator::setWrapped(std::vector<const QTranslator*> translators) {
  m_wrapped = std::move(translators);
}

QString KeyNameTranslator::translate(const char* context,
                                     const char* sourceText,
                                     const char* disambiguation,
                                     int n) const {
  QString text;
  for (const QTranslator* translator : m_wrapped) {
    text = translator->translate(context, sourceText, disambiguation, n);
    if (!text.isNull()) {
      return keynames::forMac(text);
    }
  }
  // No language file knows the text (English, or a text of Qt itself). Answer only when a key name changes, so
  // that the translators that are not wrapped still get their chance otherwise.
  const QString source = QString::fromUtf8(sourceText);
  const QString rewritten = keynames::forMac(source);
  return rewritten == source ? QString() : rewritten;
}

bool KeyNameTranslator::isEmpty() const {
  return false;
}
