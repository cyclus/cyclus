#include <map>

#include <gtest/gtest.h>

#include "context.h"
#include "composition.h"
#include "comp_math.h"
#include "env.h"
#include "pyne.h"

using cyclus::Composition;
using cyclus::CompMap;
using pyne::nucname::id;

class TestComp : public Composition {
 public:
  TestComp() {}
  Composition::Chain DecayLine() {
    return *decay_line_.get();
  }
};

TEST(CompositionTests, create_atom) {
  cyclus::Env::SetNucDataPath();

  CompMap v;
  v[922350000] = 2;
  v[922330000] = 1;
  Composition::Ptr c = Composition::CreateFromAtom(v);

  v = c->atom();
  EXPECT_DOUBLE_EQ(v[922350000] / v[922330000], 2 / 1);
  v = c->mass();
  EXPECT_DOUBLE_EQ(v[922350000] / v[922330000],
                   2 * pyne::atomic_mass(922350000) / pyne::atomic_mass(922330000));
}

TEST(CompositionTests, create_mass) {
  cyclus::Env::SetNucDataPath();

  CompMap v;
  v[922350000] = 2;
  v[922330000] = 1;
  Composition::Ptr c = Composition::CreateFromMass(v);

  v = c->mass();
  EXPECT_DOUBLE_EQ(v[922350000] / v[922330000], 2 / 1);
  v = c->atom();
  EXPECT_DOUBLE_EQ(v[922350000] / v[922330000],
                   2 / pyne::atomic_mass(922350000) * pyne::atomic_mass(922330000));
}


TEST(CompositionTests, create_nuclide) {
  cyclus::Env::SetNucDataPath();
  EXPECT_THROW(Composition::CreateFromNuclide(920010000);,cyclus::ValueError);

  Composition::Ptr c2 = Composition::CreateFromNuclide(922350000);
  CompMap v = c2->atom();
  EXPECT_DOUBLE_EQ(v[922350000],1.0);
}

TEST(CompositionTests, lineage) {
  cyclus::Env::SetNucDataPath();

  TestComp c;

  int dt = 5;
  Composition::Ptr dec1 = c.Decay(dt);
  Composition::Ptr dec2 = c.Decay(2 * dt);
  Composition::Ptr dec3 = c.Decay(2 * dt);
  Composition::Ptr dec4 = dec1->Decay(2 * dt);
  Composition::Ptr dec5 = dec2->Decay(dt);

  // Step-based callers share the same seconds-keyed cache as event agents.
  const int64_t elapsed_seconds = dt * kDefaultTimeStepDur;
  auto chain = c.DecayLine();

  EXPECT_EQ(chain.size(), 3);
  EXPECT_EQ(chain.at(elapsed_seconds).lock(), dec1);
  EXPECT_EQ(c.Decay(cyclus::Duration::Seconds(elapsed_seconds)), dec1);
  EXPECT_EQ(chain.at(2 * elapsed_seconds).lock(), dec2);
  EXPECT_EQ(dec2, dec3);
  EXPECT_EQ(chain.at(3 * elapsed_seconds).lock(), dec4);
  EXPECT_EQ(dec4, dec5);
}

TEST(CompositionTests, expired_lineage_entry_is_recomputed) {
  cyclus::Env::SetNucDataPath();

  TestComp c;
  int dt = 5;
  Composition::Ptr decayed = c.Decay(dt);
  boost::weak_ptr<Composition> weak_decayed(decayed);
  int decayed_id = decayed->id();
  const int64_t elapsed_seconds = dt * kDefaultTimeStepDur;

  decayed.reset();

  EXPECT_TRUE(weak_decayed.expired());
  EXPECT_TRUE(c.DecayLine().at(elapsed_seconds).expired());

  Composition::Ptr recomputed = c.Decay(dt);

  ASSERT_TRUE(recomputed != NULL);
  EXPECT_NE(recomputed->id(), decayed_id);
  EXPECT_EQ(c.DecayLine().at(elapsed_seconds).lock(), recomputed);
}

TEST(CompositionTests, decay) {
  cyclus::Env::SetNucDataPath();

  CompMap v;
  v[id("Cs137")] = 1;
  v[id("U238")] = 10;
  cyclus::compmath::Normalize(&v);
  Composition::Ptr c = Composition::CreateFromAtom(v);

  double secs_per_timestep = kDefaultTimeStepDur;
  Composition::Ptr newc = \
    c->Decay(int(pyne::half_life(std::string("Cs137")) / secs_per_timestep));

  CompMap newv = newc->atom();
  cyclus::compmath::Normalize(&newv);

  ASSERT_TRUE(newv.size() > 0) << "decayed composition has zero nuclides - what?";
  ASSERT_TRUE(newv.size() > v.size()) << "decayed composition should have more nuclides than original";
  EXPECT_NEAR(v[id("Cs137")] / 2, newv[id("Cs137")], 1e-4);
  EXPECT_NEAR(v[id("U238")], newv[id("U238")], 1e-4);
}
