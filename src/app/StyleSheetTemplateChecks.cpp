// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <QCoreApplication>
#include <QRegularExpression>
#include <iostream>
#include <stdexcept>

#include "StyleSheetTemplate.h"

using namespace core;

static void require(bool condition, const char* what) {
  if (!condition) {
    throw std::runtime_error(std::string("Style sheet check failed: ") + what);
  }
}

static void checkRenderFunction() {
  QHash<QString, QString> values;
  values.insert("color", "#123456");
  values.insert("empty", "");
  values.insert("two", "  a: 1;\n  b: 2;");

  QStringList problems;
  QString result = renderStyleSheet("x { c: @color@; }\n@empty@\n@two@\ny @color@@color@\n", values, &problems);
  require(problems.isEmpty(), "normal substitution reports no problems");
  require(result == "x { c: #123456; }\n  a: 1;\n  b: 2;\ny #123456#123456\n", "substitution, dropped empty line");

  problems.clear();
  result = renderStyleSheet("a @missing@ b @color@\n", values, &problems);
  require(problems.contains("unknown placeholder @missing@"), "unknown placeholder is reported");
  require(result.contains("@missing@"), "unknown placeholder stays in the text");

  problems.clear();
  renderStyleSheet("@color@\n", values, &problems);
  require(problems.contains("unused value empty") && problems.contains("unused value two"), "unused values reported");
  require(problems.size() == 2, "only the unused values are reported");

  problems.clear();
  const QString valuesText = "# note\n\na=#fff\r\nb=\nc=  x\\ny\na=#000\n";
  const QHash<QString, QString> parsed = parseStyleSheetValues(valuesText, &problems);
  require(parsed.value("a") == "#000" && parsed.value("b").isEmpty() && parsed.contains("b"), "parsed values");
  require(parsed.value("c") == "  x\ny", "leading spaces kept, backslash-n becomes a line break");
  require(problems.size() == 1 && problems.first().startsWith("duplicate value"), "duplicate value reported");
}

static QString renderRealScheme(const char* root) {
  QStringList problems;
  const QString result = loadSchemeStyleSheet(QString::fromLatin1(root), &problems);
  require(problems.isEmpty(), (std::string("no problems in ") + root).c_str());
  require(!result.isEmpty(), "stylesheet is not empty");
  require(!QRegularExpression("@[A-Za-z0-9_]+@").match(result).hasMatch(), "no leftover placeholder");
  return result;
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  try {
    checkRenderFunction();
    const QString dark = renderRealScheme(":/dark_scheme");
    const QString light = renderRealScheme(":/light_scheme");
    require(dark != light, "the two schemes differ");
    require(dark.contains(":/dark_scheme/icons/") && !dark.contains(":/light_scheme/"), "dark uses its own icons");
    require(light.contains(":/light_scheme/icons/") && !light.contains(":/dark_scheme/"), "light uses its own icons");
  } catch (const std::exception& error) {
    std::cerr << error.what() << "\n";
    return 1;
  }
  std::cout << "PASS: renderStyleSheet, both schemes render from the resources without problems\n";
  return 0;
}
