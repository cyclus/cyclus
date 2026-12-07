// Implements the Institution class
#include "institution.h"

#include <iostream>
#include <sstream>
#include <string>

#include "error.h"
#include "facility.h"
#include "infile_tree.h"
#include "logger.h"
#include "timer.h"

namespace cyclus {

Institution::Institution(Context* ctx) : Agent(ctx) {
  kind_ = "Inst";
}

Institution::~Institution() {}

void Institution::InitFrom(Institution* m) {
  Agent::InitFrom(m);
}

std::string Institution::str() {
  if (parent() != NULL) {
    return Agent::str() + " in region" + parent()->prototype();
  } else {
    return Agent::str() + " with no region.";
  }
}

void Institution::Build(Agent* parent) {
  Agent::Build(parent);
}

// DES-DEMO DISCONNECTED: Institution::Tock no longer polls child lifetimes.
// Full implementation: schedule decommissioning when each facility is built.

Region* Institution::GetParentRegion(int layer) {
  return dynamic_cast<Region*>(GetAncestorOfKind("Region", layer));
}

Institution* Institution::GetParentInstitution(int layer) {
  return dynamic_cast<Institution*>(GetAncestorOfKind("Inst", layer));
}

std::vector<Region*> Institution::GetAllParentRegions() {
  return GetAllAncestorsOfType<Region>("Region");
}

std::vector<Institution*> Institution::GetAllParentInstitutions() {
  return GetAllAncestorsOfType<Institution>("Inst");
}

}  // namespace cyclus
