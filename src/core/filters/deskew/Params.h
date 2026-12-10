// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.
//
// Split Params (Issue #1): refactor into RotationParams and ObliqueParams as requested by Zvezdochiot;
// in the dev branch this is implemented (single <params> XML preserved for compatibility).

#ifndef SCANTAILOR_DESKEW_PARAMS_H_
#define SCANTAILOR_DESKEW_PARAMS_H_

#include <QPolygonF>
#include <QString>
#include <algorithm>
#include <cmath>

#include "AutoManualMode.h"
#include "Dependencies.h"

class QDomDocument;
class QDomElement;

namespace deskew {

/** Rotation (deskew) angle and auto/manual mode. */
struct RotationParams {
  double angle = 0.0;
  AutoManualMode mode = MODE_AUTO;
};

/** Oblique (shear) angle in degrees and its own auto/manual mode (issue #117). */
struct ObliqueParams {
  double obliqueAngle = 0.0;
  AutoManualMode mode = MODE_AUTO;
};

class Params {
 public:
  // Member-wise copying is OK.

  Params(double deskewAngleDeg, const Dependencies& deps, AutoManualMode deskewMode);

  Params(double deskewAngleDeg,
         double obliqueDeg,
         const Dependencies& deps,
         AutoManualMode deskewMode,
         AutoManualMode obliqueMode);

  /** Legacy: oblique mode matches \p mode (coupled deskew/oblique). */
  Params(double deskewAngleDeg, double obliqueDeg, const Dependencies& deps, AutoManualMode mode);

  explicit Params(const QDomElement& deskewEl);

  ~Params();

  double deskewAngle() const;

  double obliqueAngle() const;

  const Dependencies& dependencies() const;

  AutoManualMode mode() const;

  AutoManualMode obliqueMode() const;

  /** Legacy (#114): true when oblique runs in automatic mode. */
  bool autoOblique() const;

  /**
   * Frame placed in the Deskew frame view (top-left, top-right, bottom-left),
   * in original image coordinates, or empty if none.  Only used to show the
   * frame again; it has no effect on processing.
   */
  const QPolygonF& frame() const;

  void setFrame(const QPolygonF& frame);

  QDomElement toXml(QDomDocument& doc, const QString& name) const;

 private:
  RotationParams m_rotation;
  ObliqueParams m_oblique;
  Dependencies m_deps;
  QPolygonF m_frame;
};


inline double Params::deskewAngle() const {
  return m_rotation.angle;
}

inline double Params::obliqueAngle() const {
  return m_oblique.obliqueAngle;
}

inline const Dependencies& Params::dependencies() const {
  return m_deps;
}

inline AutoManualMode Params::mode() const {
  return m_rotation.mode;
}

inline AutoManualMode Params::obliqueMode() const {
  return m_oblique.mode;
}

inline bool Params::autoOblique() const {
  return m_oblique.mode == MODE_AUTO;
}

inline const QPolygonF& Params::frame() const {
  return m_frame;
}

inline void Params::setFrame(const QPolygonF& frame) {
  m_frame = (frame.size() == 3) ? frame : QPolygonF();
}
}  // namespace deskew

#endif  // ifndef SCANTAILOR_DESKEW_PARAMS_H_
