// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_TEXTUREFILLERROR_H_
#define SCANTAILOR_OUTPUT_TEXTUREFILLERROR_H_

#include <stdexcept>
#include <string>

namespace output {
// A texture fill that cannot be made. The kind, not the wording of the message, tells Output::Task what to
// offer the user (see planTextureFailure), so a message can be reworded or translated without changing it.
class TextureFillError : public std::runtime_error {
 public:
  enum class Kind {
    Problem,            // the zone, its source or the settings cannot give a texture fill
    OverlappingSources  // a source area overlaps a fill zone; finding other sources can repair it
  };

  explicit TextureFillError(const std::string& message, Kind kind = Kind::Problem)
      : std::runtime_error(message), m_kind(kind) {}

  Kind kind() const { return m_kind; }

 private:
  Kind m_kind;
};
}  // namespace output

#endif  // SCANTAILOR_OUTPUT_TEXTUREFILLERROR_H_
