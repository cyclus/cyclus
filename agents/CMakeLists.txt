INCLUDE_DIRECTORIES(BEFORE ${CYCLUS_CORE_INCLUDE_DIRS})

# use_cyclus appends to cached lists. Start them empty on each configure so
# an existing build directory cannot bring back a disconnected archetype.
foreach(agent_list IN ITEMS agents_CC agents_H agents_TEST_CC agents_TEST_H)
  unset(${agent_list} CACHE)
endforeach()

use_cyclus("agents" "null_inst")
use_cyclus("agents" "null_region")
use_cyclus("agents" "transport")
use_cyclus("agents" "source")

# Copy the shared declarations alongside both generated agent headers and
# rerun cycpp for both agents when those declarations change.
set(CYCLUS_CUSTOM_HEADERS "rfq_buy_policy.cycpp.h")
use_cyclus("agents" "storage")
use_cyclus("agents" "sink")
unset(CYCLUS_CUSTOM_HEADERS)

# DES-DEMO DISCONNECTED: Source and Sink tests use the legacy facility API.
# Full implementation: exercise the event-driven agents through their ports.
list(REMOVE_ITEM agents_TEST_CC
  "${PROJECT_BINARY_DIR}/agents/source_tests.cc"
  "${PROJECT_BINARY_DIR}/agents/sink_tests.cc"
)

# DES-DEMO DISCONNECTED: KFacility, Prey and Predator use the DRE.
# Full implementation: register event-driven versions as they become available.
install_cyclus_module("agents" "" "NONE")

SET(
    CYCLUS_CORE_TEST_SOURCE "${CYCLUS_CORE_TEST_SOURCE}"
    "${agents_TEST_CC}"
    PARENT_SCOPE
    )
