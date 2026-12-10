#ifndef SCANTAILOR_APP_SHOWINEXPLORER_H_
#define SCANTAILOR_APP_SHOWINEXPLORER_H_

#include <QString>
#include <functional>

namespace explorer {
// Explorer's arguments for selecting a file: /select,"D:\a b\c.txt". Explorer needs the quotes
// around the path only; QProcess quotes a whole argument that holds spaces ("/select,D:\a b\...")
// and Explorer then ignores it and opens Documents.
QString selectArguments(const QString& path);

// A file: opens its folder in Explorer with the file selected. A folder: opens it. Anything else:
// the nearest existing parent folder.
void show(const QString& path);

// Checks: receives (program, native arguments) or a folder URL instead of launching anything.
void setLaunchHookForChecks(std::function<void(const QString& program, const QString& arguments)> hook);
}  // namespace explorer

#endif  // SCANTAILOR_APP_SHOWINEXPLORER_H_
