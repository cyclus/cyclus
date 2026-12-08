#include "institution_tests.h"

#include <gtest/gtest.h>

GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(InstitutionTests);

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// DES-DEMO DISCONNECTED: Removed the Institution Tick/Tock smoke tests.
// Full implementation: test time-dependent behavior through scheduled events.

TEST_P(InstitutionTests, Entity) {
  Json::Value a = institution_->annotations();
  EXPECT_STREQ("institution", a["entity"].asCString());
}
