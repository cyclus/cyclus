#ifndef CYCLUS_SRC_REGION_H_
#define CYCLUS_SRC_REGION_H_

#include <set>

#include "agent.h"
#include "infile_tree.h"

namespace cyclus {

// DES-DEMO DISCONNECTED: Region no longer registers for timestep callbacks.
// Full implementation: schedule events for time-dependent behavior.

/// Base class for region agents in the simulation hierarchy.
class Region : public Agent {
  // --------------------
  // all MODEL classes have these members
  // --------------------
 public:
  /// Default constructor for Region Class
  Region(Context* ctx);

  /// Regions should not be indestructible.
  virtual ~Region() {}

  // DO NOT call Agent class implementation of this method
  virtual void InfileToDb(InfileTree* qe, DbInit di) {}

  // DO NOT call Agent class implementation of this method
  virtual void InitFrom(QueryableBackend* b) {}

  // DO NOT call Agent class implementation of this method
  virtual void Snapshot(DbInit di) {}

  virtual void InitInv(Inventories& inv) {}

  virtual Inventories SnapshotInv() { return Inventories(); }

  /// perform actions required when entering the simulation
  virtual void Build(Agent* parent);

  /// every agent should be able to print a verbose description
  virtual std::string str();

  /// @brief Returns the nth parent region by traversing up the parent hierarchy
  /// @param layer The layer to find (1-indexed). Use -1 for the last/most
  /// distant region
  /// @return Pointer to the nth parent region, or nullptr if no parent region
  /// is found
  Region* GetParentRegion(int layer = 1);

  /// @brief Returns all parent regions by traversing up the hierarchy
  /// @return Vector of all parent regions, ordered from closest to farthest
  std::vector<Region*> GetAllParentRegions();

 protected:
  void InitFrom(Region* m);
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_REGION_H_
