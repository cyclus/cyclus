INCLUDE_DIRECTORIES(BEFORE ${CYCLUS_CORE_INCLUDE_DIRS})

# use_cyclus appends to cached lists. Start them empty on each configure so
# an existing build directory cannot bring back a disconnected archetype.
foreach(agent_list IN ITEMS agents_CC agents_H agents_TEST_CC agents_TEST_H)
  unset(${agent_list} CACHE)
endforeach()

use_cyclus("agents" "null_inst")
use_cyclus("agents" "null_region")
use_cyclus("agents" "transport")
# DES-DEMO DISCONNECTED: Source, Sink, KFacility, Prey and Predator use the DRE.
# Full implementation: register event-driven versions as they become available.
install_cyclus_module("agents" "" "NONE")

SET(
    CYCLUS_CORE_TEST_SOURCE "${CYCLUS_CORE_TEST_SOURCE}"
    "${agents_TEST_CC}"
    PARENT_SCOPE
    )
