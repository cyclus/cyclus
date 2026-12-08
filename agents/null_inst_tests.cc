#include <gtest/gtest.h>

#include <string>

#include "null_inst.h"

#include "institution_tests.h"
#include "agent_tests.h"

using cyclus::NullInst;

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
class NullInstTest : public ::testing::Test {
 protected:
  cyclus::TestContext tc_;
  NullInst* src_inst_;

  virtual void SetUp() {
    src_inst_ = new NullInst(tc_.get());
  }

  virtual void TearDown() {}
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(NullInstTest, clone) {
  NullInst* cloned_fac = dynamic_cast<NullInst*> (src_inst_->Clone());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(NullInstTest, InitialState) {
  // Test things about the initial state of the inst here
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(NullInstTest, Print) {
  EXPECT_NO_THROW(std::string s = src_inst_->str());
  // Test NullInst specific aspects of the print method here
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// DES-DEMO DISCONNECTED: Removed the NullInst Tick/Tock smoke tests.
// Full implementation: test time-dependent behavior through scheduled events.

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
cyclus::Agent* NullInstConstructor(cyclus::Context* ctx) {
  return new NullInst(ctx);
}

// Required to get functionality in cyclus agent unit tests library
#ifndef CYCLUS_AGENT_TESTS_CONNECTED
int ConnectAgentTests();
static int cyclus_agent_tests_connected = ConnectAgentTests();
#define CYCLUS_AGENT_TESTS_CONNECTED cyclus_agent_tests_connected
#endif  // CYCLUS_AGENT_TESTS_CONNECTED

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
INSTANTIATE_TEST_SUITE_P(NullInst, InstitutionTests,
                        ::testing::Values(&NullInstConstructor));
INSTANTIATE_TEST_SUITE_P(NullInst, AgentTests,
                        ::testing::Values(&NullInstConstructor));
