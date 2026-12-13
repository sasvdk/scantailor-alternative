// SPDX-License-Identifier: GPL-3.0-or-later

// What a failed texture render offers is decided by the type of the error, never by its wording: every
// message here is one that neither starts with "Texture fill" nor contains "overlap".

#include <filters/output/TextureFailurePlan.h>
#include <filters/output/restoration/TextureFillError.h>

#include <boost/test/unit_test.hpp>
#include <stdexcept>

namespace Tests {
namespace {
using output::TextureFailureContext;
using output::TextureFailurePlan;
using output::TextureFillError;

TextureFailureContext context(bool grayscale, bool batch, bool fillZonesTab) {
  TextureFailureContext result;
  result.paperGrayscale = grayscale;
  result.batchProcessing = batch;
  result.onFillZonesTab = fillZonesTab;
  return result;
}

const TextureFillError problem("The zone could not be filled.");
const TextureFillError overlapping("These sources lie on a zone.", TextureFillError::Kind::OverlappingSources);
}  // namespace

BOOST_AUTO_TEST_SUITE(TextureFailurePlanTestSuite)

BOOST_AUTO_TEST_CASE(a_texture_fill_problem_fails_the_page_with_the_texture_reason_and_offers_solid_fills) {
  const TextureFailurePlan plan = output::planTextureFailure(problem, context(false, false, false));
  BOOST_CHECK(plan.reason == PageFailureReason::TextureFill);
  BOOST_CHECK(plan.offerSolidFill);
  BOOST_CHECK(!plan.offerEdit);
  BOOST_CHECK(!plan.offerRepair);
  BOOST_CHECK(!plan.showFillZones);
}

BOOST_AUTO_TEST_CASE(overlapping_sources_also_offer_the_repair) {
  const TextureFailurePlan plan = output::planTextureFailure(overlapping, context(false, false, false));
  BOOST_CHECK(plan.reason == PageFailureReason::TextureFill);
  BOOST_CHECK(plan.offerSolidFill);
  BOOST_CHECK(plan.offerRepair);
}

BOOST_AUTO_TEST_CASE(editing_the_zones_is_offered_on_the_grayscale_page_outside_a_batch) {
  BOOST_CHECK(output::planTextureFailure(problem, context(true, false, false)).offerEdit);
  BOOST_CHECK(!output::planTextureFailure(problem, context(true, true, false)).offerEdit);
  BOOST_CHECK(!output::planTextureFailure(problem, context(false, false, false)).offerEdit);
}

BOOST_AUTO_TEST_CASE(the_fill_zones_tab_opens_the_page_there_instead_of_offering_buttons) {
  const TextureFailurePlan plan = output::planTextureFailure(overlapping, context(true, false, true));
  BOOST_CHECK(plan.reason == PageFailureReason::TextureFill);
  BOOST_CHECK(plan.showFillZones);
  BOOST_CHECK(!plan.offerSolidFill && !plan.offerEdit && !plan.offerRepair);
  // In a batch, or on a page that is not grayscale, the tab does not open.
  BOOST_CHECK(!output::planTextureFailure(problem, context(true, true, true)).showFillZones);
  BOOST_CHECK(!output::planTextureFailure(problem, context(false, false, true)).showFillZones);
}

BOOST_AUTO_TEST_CASE(any_other_error_is_unexpected_and_offers_nothing_whatever_it_says) {
  // Words that the old text test took for a texture fill error with overlapping sources.
  const std::runtime_error imitation("Texture fill: sources overlap");
  const TextureFailurePlan plan = output::planTextureFailure(imitation, context(true, false, true));
  BOOST_CHECK(plan.reason == PageFailureReason::Unexpected);
  BOOST_CHECK(!plan.showFillZones && !plan.offerSolidFill && !plan.offerEdit && !plan.offerRepair);
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
