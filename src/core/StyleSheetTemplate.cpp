// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "StyleSheetTemplate.h"

#include <QDebug>
#include <QFile>
#include <QRegularExpression>
#include <QSet>

namespace core {

namespace {

const QString kTemplatePath = QStringLiteral(":/stylesheet/stylesheet.qss.in");

QString readResourceText(const QString& path, QStringList* problems) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    problems->append(QStringLiteral("cannot read ") + path);
    return QString();
  }
  return QString::fromUtf8(file.readAll());
}

}  // namespace

QString renderStyleSheet(const QString& templateText, const QHash<QString, QString>& values, QStringList* problems) {
  static const QRegularExpression placeholder(QStringLiteral("@([A-Za-z0-9_]+)@"));
  QSet<QString> usedNames;
  QStringList outputLines;
  const QStringList lines = templateText.split(QLatin1Char('\n'));
  for (const QString& line : lines) {
    QString outputLine;
    qsizetype copiedUpTo = 0;
    bool wholeLineDropped = false;
    QRegularExpressionMatchIterator iter = placeholder.globalMatch(line);
    while (iter.hasNext()) {
      const QRegularExpressionMatch match = iter.next();
      const QString name = match.captured(1);
      outputLine.append(line.mid(copiedUpTo, match.capturedStart() - copiedUpTo));
      copiedUpTo = match.capturedEnd();
      if (!values.contains(name)) {
        if (problems) {
          problems->append(QStringLiteral("unknown placeholder @") + name + QLatin1Char('@'));
        }
        outputLine.append(match.captured(0));
        continue;
      }
      usedNames.insert(name);
      const QString value = values.value(name);
      const bool lineIsOnlyThisPlaceholder = match.capturedStart() == 0 && match.capturedEnd() == line.size();
      if (value.isEmpty() && lineIsOnlyThisPlaceholder) {
        wholeLineDropped = true;
      }
      outputLine.append(value);
    }
    outputLine.append(line.mid(copiedUpTo));
    if (!wholeLineDropped) {
      outputLines.append(outputLine);
    }
  }
  if (problems) {
    QStringList unusedNames;
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
      if (!usedNames.contains(it.key())) {
        unusedNames.append(it.key());
      }
    }
    unusedNames.sort();
    for (const QString& name : unusedNames) {
      problems->append(QStringLiteral("unused value ") + name);
    }
  }
  return outputLines.join(QLatin1Char('\n'));
}

QHash<QString, QString> parseStyleSheetValues(const QString& text, QStringList* problems) {
  QHash<QString, QString> values;
  const QStringList lines = text.split(QLatin1Char('\n'));
  for (QString line : lines) {
    if (line.endsWith(QLatin1Char('\r'))) {
      line.chop(1);
    }
    if (line.trimmed().isEmpty() || line.startsWith(QLatin1Char('#'))) {
      continue;
    }
    const qsizetype separator = line.indexOf(QLatin1Char('='));
    if (separator <= 0) {
      if (problems) {
        problems->append(QStringLiteral("malformed value line: ") + line);
      }
      continue;
    }
    const QString name = line.left(separator).trimmed();
    if (values.contains(name) && problems) {
      problems->append(QStringLiteral("duplicate value ") + name);
    }
    QString value = line.mid(separator + 1);
    value.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    values.insert(name, value);
  }
  return values;
}

QString loadSchemeStyleSheet(const QString& schemeResourceRoot, QStringList* problems) {
  QStringList localProblems;
  const QString templateText = readResourceText(kTemplatePath, &localProblems);
  const QString valuesPath = schemeResourceRoot + QStringLiteral("/stylesheet/values.txt");
  const QString valuesText = readResourceText(valuesPath, &localProblems);
  const QHash<QString, QString> values = parseStyleSheetValues(valuesText, &localProblems);
  const QString result = renderStyleSheet(templateText, values, &localProblems);
  for (const QString& problem : localProblems) {
    qWarning().noquote() << "Style sheet" << schemeResourceRoot << ":" << problem;
  }
  if (problems) {
    problems->append(localProblems);
  }
  return result;
}

}  // namespace core
