#ifndef CYCLUS_SRC_COMPOSITION_H_
#define CYCLUS_SRC_COMPOSITION_H_

#include "sim_time.h"

#include <map>
#include <stdint.h>
#include <boost/shared_ptr.hpp>
#include <boost/weak_ptr.hpp>

class SimInitTest;

namespace cyclus {

class Context;

typedef int Nuc;

/// a raw definition of nuclides and corresponding (dimensionless quantities).
typedef std::map<Nuc, double> CompMap;

/// An immutable object responsible for holding a nuclide composition. It tracks
/// decay lineages to prevent duplicate calculations and output recording and is
/// able to record its composition data to output when told.  Each composition
/// shares a cache of decayed compositions with every composition in its decay
/// lineage. The cache uses weak references so it does not extend the lifetime
/// of decayed compositions.
///
/// Compositions are immutable and thus their state must be created/defined
/// entirely at their creation. Compositions are created by passing in a
/// CompMap (a map of nuclides to quantities). In general CompMaps are
/// not assumed to be normalized to any particular value.  A Uranium dioxide
/// composition can be created as follows:
///
/// @code
/// CompMap v;
/// v[922350000] = 2.4;
/// v[80160000] = 4.8;
/// Composition c = Composition::CreateFromAtom(v);
/// @endcode
///
class Composition {
  friend class SimInit;
  friend class ::SimInitTest;

 public:
  typedef boost::shared_ptr<Composition> Ptr;

  /// @brief Tolerance to use when comparing the mass of nuclides between
  /// different compositions. Set conservatively, but above double precision.
  /// Explicitly a relative tolerance on normalized mass fractions.
  static const double kEquivalenceTolerance;

  /// Creates a new composition from v with its components having appropriate
  /// atom-based ratios. v does not need to be normalized to any particular
  /// value.
  static Ptr CreateFromAtom(CompMap v);

  /// Creates a new composition from v with its components having appropriate
  /// mass-based ratios. v does not need to be normalized to any particular
  /// value.
  static Ptr CreateFromMass(CompMap v);

  //creates a composition from one specificed nuclide 
  static Ptr CreateFromNuclide(Nuc nuc);

  /// Returns a unique id associated with this composition.  Note that multiple
  /// material objects can share the same composition. Also Note that the id is
  /// not the same for two compositions that were separately created from the
  /// same CompMap.
  int id();

  /// Returns the unnormalized atom composition.
  const CompMap& atom();

  /// Returns the unnormalized mass composition.
  const CompMap& mass();

  /// Legacy convenience overload. Each unit of delta is one fixed Cyclus
  /// month. Event-driven callers pass a Duration directly.
  Ptr Decay(int delta);

  /// Converts a legacy caller's step count and seconds per step to the
  /// elapsed Duration used by the decay calculation.
  Ptr Decay(int delta, uint64_t secs_per_timestep);

  /// Returns the composition after an elapsed event-time interval.
  Ptr Decay(Duration elapsed);

  /// Records the composition in output database Compositions table (if
  /// not done previously).
  void Record(Context* ctx);

  /// Returns true if a and b represent the same mass composition within
  /// threshold.  The input maps are normalized before comparison, so their
  /// original total quantities need not be equal.
  static bool IsEquivalent(Composition::Ptr a, Composition::Ptr b,
                          double threshold = kEquivalenceTolerance);

  /// @brief Transforms a composition into a printable string, primarily for
  /// debugging and logging.
  /// @return A String represented as a CompMap
  static std::string ToString(CompMap v);

 protected:
  /// a chain containing compositions that are a result of decay from a common
  /// ancestor composition. The key is the total amount of time a composition
  /// has been decayed from its root parent.
  typedef std::map<int64_t, boost::weak_ptr<Composition> > Chain;

  typedef boost::shared_ptr<Chain> ChainPtr;

  Composition();

  ChainPtr decay_line_;

 private:
  /// This constructor allows the creation of decayed versions of
  /// compositions while avoiding extra memory allocations.
  Composition(int64_t prev_decay, ChainPtr decay_line);

  /// Performs a decay calculation and creates a new decayed composition.
  Ptr NewDecay(Duration elapsed);

  static int next_id_;
  int id_;
  bool recorded_;
  CompMap atom_;
  CompMap mass_;

  /// the total time delta this composition has been decayed from its root
  /// ancestor.
  int64_t prev_decay_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_COMPOSITION_H_
