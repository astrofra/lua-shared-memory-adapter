string(RANDOM LENGTH 16 id)
set(name "shm-${id}")
set(sender "${PEER}")
set(receiver "${PEER}")
if(FROM STREQUAL "lua")
  set(sender "${LUA}" -E "${SCRIPT}")
endif()
if(TO STREQUAL "lua")
  set(receiver "${LUA}" -E "${SCRIPT}")
endif()
# The pipe only carries the startup notification. All records go through shm.
execute_process(COMMAND ${sender} send "${name}"
                COMMAND ${receiver} receive "${name}" --pipe
                RESULTS_VARIABLE status TIMEOUT 25)
if(NOT "${status}" STREQUAL "0;0")
  message(FATAL_ERROR "${FROM} to ${TO} failed (${status})")
endif()
