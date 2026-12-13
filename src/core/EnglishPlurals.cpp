// SPDX-License-Identifier: GPL-3.0-or-later
#include "EnglishPlurals.h"

#include <QTranslator>

bool loadEnglishPlurals(QTranslator& translator) {
  // The resource is in a static library, so it must be registered by hand (and from the global namespace).
  Q_INIT_RESOURCE(english_plurals);
  return translator.load(QStringLiteral(":/i18n/english-plurals_en.qm"));
}
