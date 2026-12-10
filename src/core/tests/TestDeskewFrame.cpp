// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <DefaultParams.h>
#include <Dpi.h>
#include <ImageTransformation.h>
#include <OrthogonalRotation.h>
#include <filters/deskew/Dependencies.h>
#include <filters/deskew/FrameMath.h>
#include <filters/deskew/Params.h>

#include <QDomDocument>

#include <QLineF>
#include <QPolygonF>
#include <QRectF>
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace Tests {
using namespace deskew;

BOOST_AUTO_TEST_SUITE(DeskewFrameTestSuite)

namespace {
ImageTransformation makeXform(double rotation, double oblique, int quarterTurns, const Dpi& dpi) {
  ImageTransformation xform(QRectF(0, 0, 2480, 3508), dpi);
  OrthogonalRotation pre;
  for (int i = 0; i < quarterTurns; ++i) {
    pre.nextClockwiseDirection();
  }
  xform.setPreRotation(pre);
  xform.setPostRotation(rotation);
  xform.setPostOblique(oblique);
  return xform;
}

QRectF insetRect(const QRectF& r) {
  return r.adjusted(0.1 * r.width(), 0.1 * r.height(), -0.1 * r.width(), -0.1 * r.height());
}
}  // namespace

// angles -> frame -> angles must give back the same angles, whatever angles
// the transformation used for the derivation carries.
BOOST_AUTO_TEST_CASE(frame_roundtrip) {
  const double rotations[] = {0.0, -0.25, 1.7, -12.0, 44.0};
  const double obliques[] = {0.0, -0.91, 0.5, 3.0, -5.0};
  const Dpi dpis[] = {Dpi(300, 300), Dpi(300, 600)};
  for (const Dpi& dpi : dpis) {
    for (int turns = 0; turns < 4; ++turns) {
      for (double rotation : rotations) {
        for (double oblique : obliques) {
          const ImageTransformation xform(makeXform(rotation, oblique, turns, dpi));
          const QPolygonF frame(frameForOutputRect(xform, insetRect(xform.resultingRect())));
          const ImageTransformation other(makeXform(7.0, -2.0, turns, dpi));
          const FrameAngles angles(frameAngles(other, frame[0], frame[1], frame[3]));
          BOOST_CHECK_SMALL(angles.rotationDeg - rotation, 1e-9);
          BOOST_CHECK_SMALL(angles.obliqueDeg - oblique, 1e-9);
        }
      }
    }
  }
}

// A frame drawn on the uncorrected page must come out axis-aligned after the
// derived angles are applied: top edge horizontal, sides vertical.
BOOST_AUTO_TEST_CASE(frame_straightens_text_block) {
  ImageTransformation xform(makeXform(0.0, 0.0, 0, Dpi(300, 300)));
  // A text block whose top line rises 20 px over 1800 px and whose columns lean
  // 45 px to the left over 2800 px.
  const QPointF tl(300, 400), tr(2100, 380), bl(255, 3200);
  const FrameAngles angles(frameAngles(xform, tl, tr, bl));
  xform.setPostRotation(angles.rotationDeg);
  xform.setPostOblique(angles.obliqueDeg);
  const QTransform& t = xform.transform();
  const QPointF br(tr + (bl - tl));
  BOOST_CHECK_SMALL(t.map(tr).y() - t.map(tl).y(), 1e-6);
  BOOST_CHECK_SMALL(t.map(bl).x() - t.map(tl).x(), 1e-6);
  BOOST_CHECK_SMALL(t.map(br).x() - t.map(tr).x(), 1e-6);
  BOOST_CHECK_SMALL(t.map(br).y() - t.map(bl).y(), 1e-6);
  BOOST_CHECK(std::abs(angles.obliqueDeg) < 5.0);
}

// The frame is stored with the page's deskew parameters and read back exactly;
// pages without a frame write no frame element, as before.
BOOST_AUTO_TEST_CASE(params_frame_roundtrip_xml) {
  Params withFrame(-0.25, -0.91, Dependencies(), MODE_MANUAL, MODE_MANUAL);
  QPolygonF frame;
  frame << QPointF(108.5, 95.25) << QPointF(990.125, 91.0) << QPointF(96.0, 1402.75);
  withFrame.setFrame(frame);
  QDomDocument doc;
  const Params restored(withFrame.toXml(doc, "params"));
  BOOST_REQUIRE_EQUAL(restored.frame().size(), 3);
  for (int i = 0; i < 3; ++i) {
    BOOST_CHECK_EQUAL(restored.frame()[i].x(), frame[i].x());
    BOOST_CHECK_EQUAL(restored.frame()[i].y(), frame[i].y());
  }
  BOOST_CHECK_EQUAL(restored.obliqueAngle(), -0.91);

  const Params plain(-0.25, -0.91, Dependencies(), MODE_MANUAL, MODE_MANUAL);
  const QDomElement plainEl(plain.toXml(doc, "params"));
  BOOST_CHECK(plainEl.namedItem("frame").isNull());
  BOOST_CHECK(Params(plainEl).frame().isEmpty());
}

// Default Parameters: "Open in Frame view" survives a save and load; profiles
// without the attribute open in the grid view.
BOOST_AUTO_TEST_CASE(default_params_frame_view_xml) {
  QDomDocument doc;
  const DefaultParams::DeskewParams frame(0.0, MODE_AUTO, false, true);
  BOOST_CHECK(DefaultParams::DeskewParams(frame.toXml(doc, "deskew")).isFrameView());
  const DefaultParams::DeskewParams grid(0.0, MODE_AUTO, false, false);
  const QDomElement gridEl(grid.toXml(doc, "deskew"));
  BOOST_CHECK(!gridEl.hasAttribute("frameView"));
  BOOST_CHECK(!DefaultParams::DeskewParams(gridEl).isFrameView());
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace Tests
