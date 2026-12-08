INCLUDE_DIRECTORIES(
  "${CMAKE_CURRENT_SOURCE_DIR}"
  )

SET(
  CYCLUS_CORE_INCLUDE_DIRS ${CYCLUS_CORE_INCLUDE_DIRS}
  "${CMAKE_CURRENT_SOURCE_DIR}"
  PARENT_SCOPE
  )

set(CYCLUS_TOOLKIT_COIN_SRC
    "${CMAKE_CURRENT_SOURCE_DIR}/building_manager.cc"
    )

FILE(GLOB cc_files "${CMAKE_CURRENT_SOURCE_DIR}/*.cc")

# DES-DEMO DISCONNECTED: The old material buy and sell policies require traders.
# Full implementation: build the RFQ policies for event-driven facilities.
list(REMOVE_ITEM cc_files
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_buy_policy.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_sell_policy.cc"
)

# Remove toolkit source files that rely on COIN if we don't have it
if(NOT COIN_FOUND)
  foreach(ccfile ${CYCLUS_TOOLKIT_COIN_SRC})
    list(REMOVE_ITEM cc_files ${ccfile})
  endforeach()
endif()

SET(CYCLUS_CORE_SRC ${CYCLUS_CORE_SRC} ${cc_files} PARENT_SCOPE)

FILE(GLOB h_files "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
# DES-DEMO DISCONNECTED: Omit the two policy APIs and their cycpp snippets.
# Full implementation: install headers for the policies supported by the build.
list(REMOVE_ITEM h_files
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_buy_policy.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_buy_policy.cycpp.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_sell_policy.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/matl_sell_policy.cycpp.h"
)
INSTALL(
  FILES ${h_files}
  DESTINATION include/cyclus/toolkit
  COMPONENT core
  )
