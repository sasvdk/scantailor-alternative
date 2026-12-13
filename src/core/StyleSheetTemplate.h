// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_STYLESHEETTEMPLATE_H_
#define SCANTAILOR_CORE_STYLESHEETTEMPLATE_H_

#include <QHash>
#include <QString>
#include <QStringList>

namespace core {

// Both color schemes share one style sheet template. Each scheme supplies the values of its @name@ placeholders.

// Replaces every @name@ in templateText with its value. A line that holds only a placeholder with an empty value is
// dropped, so a scheme can leave out a whole rule line. Unknown placeholders stay in the text and unused values are
// reported; both are added to problems (may be null).
QString renderStyleSheet(const QString& templateText, const QHash<QString, QString>& values, QStringList* problems);

// Parses "name=value" lines. Blank lines and lines starting with '#' are skipped. "\n" in a value is a line break.
QHash<QString, QString> parseStyleSheetValues(const QString& text, QStringList* problems);

// Loads the shared template and the values of one scheme (":/dark_scheme", ":/light_scheme") from the resources and
// renders them. Problems are also written to the log.
QString loadSchemeStyleSheet(const QString& schemeResourceRoot, QStringList* problems = nullptr);

}  // namespace core

#endif
