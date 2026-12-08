#ifndef CYCLUS_SRC_SIM_INIT_H_
#define CYCLUS_SRC_SIM_INIT_H_

#include <boost/uuid/uuid_io.hpp>

#include "query_backend.h"
#include "context.h"
#include "material.h"
#include "product.h"
#include "recorder.h"

namespace cyclus {

class Context;

/// Records event-time snapshots and reads individual saved resources.
class SimInit {
 public:
  /// Legacy snapshot initialization entry point. Throws in the DES demo.
  void Init(Recorder* r, QueryableBackend* b);

  /// Legacy restart entry point. Restoring the queue is deferred.
  void Restart(QueryableBackend* b, boost::uuids::uuid sim_id, Time t);

  /// Branching is unsupported.
  void Branch(QueryableBackend* b, boost::uuids::uuid prev_sim_id, Time t,
              boost::uuids::uuid new_sim_id);

  /// Records a snapshot of the current state of the simulation being managed by
  /// ctx into the simulation's output database.
  static void Snapshot(Context* ctx);

  /// Records a snapshot of the agent's current internal state into the
  /// simulation's output database.  Note that this should generally not be
  /// called directly.
  static void SnapAgent(Agent* m);

  /// Convenience function for reconstructing an untracked material object with
  /// the given resource state id from a database backend b.  Particularly
  /// useful for running mock simulations/tests.
  static Material::Ptr BuildMaterial(QueryableBackend* b, int resid);

  /// Convenience function for reconstructing an untracked product object with
  /// the given resource state id from a database backend b.  Particularly
  /// useful for running mock simulations/tests.
  static Product::Ptr BuildProduct(QueryableBackend* b, int resid);

 private:
  /// Throws until checkpoint and event restoration are implemented.
  void LoadEventQueue();

  static Resource::Ptr LoadResource(Context* ctx, QueryableBackend* b,
                                    int resid);
  static Material::Ptr LoadMaterial(Context* ctx, QueryableBackend* b,
                                    int resid);
  static Product::Ptr LoadProduct(Context* ctx, QueryableBackend* b, int resid);
  static Composition::Ptr LoadComposition(QueryableBackend* b, int stateid);
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_SIM_INIT_H_
