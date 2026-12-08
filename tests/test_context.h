#ifndef CYCLUS_TESTS_TEST_CONTEXT_H_
#define CYCLUS_TESTS_TEST_CONTEXT_H_

#include "context.h"
#include "recorder.h"
#include "timer.h"
#include "bid.h"
#include "request.h"

#include "resource_helpers.h"
#include "test_agents/test_facility.h"

using cyclus::Bid;
using cyclus::Request;
using test_helpers::get_mat;

namespace cyclus {

class FakeContext: public Context {
 public:
  FakeContext(cyclus::Timer* ti, cyclus::Recorder* rec)
      : cyclus::Context(ti, rec) {}

  Time time() override { return now_; }
  void time(Time t) { now_ = t; }

 private:
  Time now_ = Time::FromEpochSeconds(0);
};

class TestContext {
 public:
  TestContext() {
    ctx_ = new FakeContext(&ti_, &rec_);
    // DES-DEMO DISCONNECTED: The shared fixture no longer creates a DRE trader.
    // Full implementation: give market tests their own trading counterparties.
  }

  ~TestContext() {
    delete ctx_;
  }

  FakeContext* get() {return ctx_;}
  Timer* timer() {return &ti_;}
  Recorder* recorder() {return &rec_;}

 private:
  Timer ti_;
  Recorder rec_;
  FakeContext* ctx_;
};

}  // namespace cyclus

#endif  // CYCLUS_TESTS_TEST_CONTEXT_H_
