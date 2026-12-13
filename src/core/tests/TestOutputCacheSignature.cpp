// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// OutputImageParams::matches() is the cache signature of an output image: a stored image is kept
// only when it matches. A parameter that changes pixels must break the match; one that cannot
// change pixels must not, or every page would be processed again for nothing.

#include <DistortionModel.h>
#include <ImageTransformation.h>
#include <filters/output/ColorParams.h>
#include <filters/output/DepthPerception.h>
#include <filters/output/DewarpingOptions.h>
#include <filters/output/OutputImageParams.h>
#include <filters/output/OutputProcessingParams.h>

#include <QDomDocument>
#include <QRect>
#include <QRectF>
#include <boost/test/unit_test.hpp>

namespace Tests {
namespace {
using namespace output;

// The values behind one OutputImageParams, so a case changes exactly one of them.
struct SignatureInput {
  QSize size = QSize(300, 400);
  ColorMode colorMode = COLOR_GRAYSCALE;
  double despeckleLevel = 0.0;
  DewarpingMode dewarpingMode = OFF;
  double depthPerception = 2.0;
  bool blackOnWhite = true;

  OutputImageParams build() const {
    const QRect rect(QPoint(0, 0), size);
    ColorParams color;
    color.setColorMode(colorMode);
    return OutputImageParams(size, rect, ImageTransformation(QRectF(rect), Dpi(300, 300)), Dpi(300, 300), color,
                             SplittingOptions(), DewarpingOptions(dewarpingMode), dewarping::DistortionModel(),
                             DepthPerception(depthPerception), despeckleLevel, PictureShapeOptions(),
                             OutputProcessingParams(), blackOnWhite);
  }
};
}  // namespace

BOOST_AUTO_TEST_SUITE(OutputCacheSignatureTestSuite)

BOOST_AUTO_TEST_CASE(identical_parameters_match) {
  BOOST_CHECK(SignatureInput().build().matches(SignatureInput().build()));
}

BOOST_AUTO_TEST_CASE(a_different_output_size_does_not_match) {
  SignatureInput changed;
  changed.size = QSize(301, 400);
  BOOST_CHECK(!SignatureInput().build().matches(changed.build()));
}

BOOST_AUTO_TEST_CASE(a_different_color_mode_does_not_match) {
  SignatureInput changed;
  changed.colorMode = BLACK_AND_WHITE;
  BOOST_CHECK(!SignatureInput().build().matches(changed.build()));
}

BOOST_AUTO_TEST_CASE(flipping_black_on_white_does_not_match) {
  SignatureInput changed;
  changed.blackOnWhite = false;
  BOOST_CHECK(!SignatureInput().build().matches(changed.build()));
}

BOOST_AUTO_TEST_CASE(despeckle_level_counts_only_for_black_and_white_output) {
  SignatureInput grayBase;
  SignatureInput grayChanged;
  grayChanged.despeckleLevel = 1.0;
  // Gray output is never despeckled, so the level cannot change its pixels.
  BOOST_CHECK(grayBase.build().matches(grayChanged.build()));

  SignatureInput bwBase;
  bwBase.colorMode = BLACK_AND_WHITE;
  SignatureInput bwChanged = bwBase;
  bwChanged.despeckleLevel = 1.0;
  BOOST_CHECK(!bwBase.build().matches(bwChanged.build()));
}

BOOST_AUTO_TEST_CASE(depth_perception_counts_only_when_dewarping_is_on) {
  SignatureInput flatBase;
  SignatureInput flatChanged;
  flatChanged.depthPerception = 3.5;
  // With dewarping off there is no dewarping surface for the depth to shape.
  BOOST_CHECK(flatBase.build().matches(flatChanged.build()));

  SignatureInput dewarpedBase;
  dewarpedBase.dewarpingMode = AUTO;
  SignatureInput dewarpedChanged = dewarpedBase;
  dewarpedChanged.depthPerception = 3.5;
  BOOST_CHECK(!dewarpedBase.build().matches(dewarpedChanged.build()));
}

BOOST_AUTO_TEST_CASE(turning_dewarping_on_does_not_match) {
  SignatureInput changed;
  changed.dewarpingMode = AUTO;
  BOOST_CHECK(!SignatureInput().build().matches(changed.build()));
}

BOOST_AUTO_TEST_CASE(a_signature_survives_xml) {
  SignatureInput input;
  input.colorMode = BLACK_AND_WHITE;
  input.despeckleLevel = 1.0;
  const OutputImageParams original = input.build();

  QDomDocument doc;
  const QDomElement element = original.toXml(doc, "params");
  const OutputImageParams restored(element);
  BOOST_CHECK(original.matches(restored));
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
