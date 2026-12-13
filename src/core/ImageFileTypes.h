#ifndef SCANTAILOR_CORE_IMAGEFILETYPES_H_
#define SCANTAILOR_CORE_IMAGEFILETYPES_H_

#include <QString>
#include <QStringList>

// The file types STA reads as scans, defined once. The project dialogs, the "insert files" dialog and
// the drag-and-drop code all test against this list. Lower case, without the dot.
namespace imagefiles {

// Order matches the name filter shown in the "Files to insert" dialog.
const QStringList& scanExtensions();

// True when the suffix (any case, no dot) is a scan file type.
bool isScanExtension(const QString& suffix);

// Qt name filter for the scan types, e.g. "*.png *.tiff ...".
QString scanNameFilter();

}  // namespace imagefiles

#endif  // SCANTAILOR_CORE_IMAGEFILETYPES_H_
