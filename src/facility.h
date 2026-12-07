#ifndef CYCLUS_SRC_FACILITY_H_
#define CYCLUS_SRC_FACILITY_H_

#include <string>
#include <vector>

#include "agent.h"

namespace cyclus {

class Institution;
class Region;

// DES-DEMO DISCONNECTED: Facilities no longer inherit TimeListener or Trader.
// Full implementation: route facility work and trades through kernel events.

/// Base class for facilities in the simulation hierarchy.
class Facility : public Agent {
 public:
  Facility(Context* ctx);

  virtual ~Facility();

  // DO NOT call Agent class implementation of this method
  virtual void InfileToDb(InfileTree* qe, DbInit di) {}

  // DO NOT call Agent class implementation of this method
  virtual void InitFrom(QueryableBackend* b) {}

  // DO NOT call Agent class implementation of this method
  virtual void Snapshot(DbInit di) {}

  /// Copy module members from a source agent
  /// Any facility subclassing facility agent should invoke their own InitFrom
  /// method, calling Facility's first!
  /// @param m the agent to copy from
  void InitFrom(Facility* m);

  /// @brief builds the facility in the simulation
  /// @param parent the parent of this facility
  virtual void Build(Agent* parent);

  /// decommissions the facility, default behavior is for the facility
  /// to delete itself
  virtual void Decommission();

  /// facilities over write this method if a condition must be met
  /// before their destructors can be called
  virtual bool CheckDecommissionCondition();

  /// every agent should be able to print a verbose description
  virtual std::string str();

  /// @brief Returns the nth parent region by traversing up the parent hierarchy
  /// @param layer The layer to find (1-indexed). Use -1 for the last/most
  /// distant region
  /// @return Pointer to the nth parent region, or nullptr if no parent region
  /// is found
  Region* GetParentRegion(int layer = 1);

  /// @brief Returns the nth parent institution by traversing up the parent
  /// hierarchy
  /// @param layer The layer to find (1-indexed). Use -1 for the last/most
  /// distant institution
  /// @return Pointer to the nth parent institution, or nullptr if no parent
  /// institution is found
  Institution* GetParentInstitution(int layer = 1);

  /// @brief Returns the nth parent facility by traversing up the parent
  /// hierarchy
  /// @param layer The layer to find (1-indexed). Use -1 for the last/most
  /// distant facility
  /// @return Pointer to the nth parent facility, or nullptr if no parent
  /// facility is found
  Facility* GetParentFacility(int layer = 1);

  /// @brief Returns all parent regions by traversing up the hierarchy
  /// @return Vector of all parent regions, ordered from closest to farthest
  std::vector<Region*> GetAllParentRegions();

  /// @brief Returns all parent institutions by traversing up the hierarchy
  /// @return Vector of all parent institutions, ordered from closest to
  /// farthest
  std::vector<Institution*> GetAllParentInstitutions();

  /// @brief Returns all parent facilities by traversing up the hierarchy
  /// @return Vector of all parent facilities, ordered from closest to farthest
  std::vector<Facility*> GetAllParentFacilities();
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_FACILITY_H_
