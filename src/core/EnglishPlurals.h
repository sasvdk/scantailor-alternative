// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_ENGLISHPLURALS_H_
#define SCANTAILOR_CORE_ENGLISHPLURALS_H_

class QTranslator;

// English is the language the texts are written in, so it has no translation file. Without one, Qt shows a text
// with a count as written: 14 minute(s) ago. This loads the plural forms only (translations/english-plurals_en.ts,
// compiled into the program) so English reads 1 minute ago and 14 minutes ago. It is not a language of its own and
// not in the language list. Returns false when the built-in file cannot be loaded.
bool loadEnglishPlurals(QTranslator& translator);

#endif
