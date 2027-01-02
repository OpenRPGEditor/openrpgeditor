set(source "${CMAKE_CURRENT_BINARY_DIR}/Examples.json")
set(header "${CMAKE_CURRENT_BINARY_DIR}/Examples.hpp")

function(run_generator expected)
    execute_process(COMMAND "${generator}" ${ARGN} "${source}" "${header}" RESULT_VARIABLE result)
    if(NOT "${result}" STREQUAL "${expected}")
        message(FATAL_ERROR "Enum generator returned ${result}, expected ${expected}")
    endif()
endfunction()

file(WRITE "${source}" [=[{"Direction":[{"name":"Back","value":-1},{"name":"Next","value":12,"label":"→"}]}]=])
run_generator(0)
run_generator(0 --check)
file(SHA256 "${header}" original)
file(WRITE "${source}" [=[{"Direction":[{"name":"Back","value":1}]}]=])
run_generator(1 --check)

foreach(invalid IN ITEMS
        "{}"
        "{"
        [=[{"A":[],"A":[{"name":"B","value":2}]}]=]
        [=[{"A":[{"name":"B","value":1,"value":2}]}]=]
        [=[{"A":[{"name":"B","value":1},{"name":"C","value":1}]}]=]
        [=[{"A":[{"name":"B","value":1},{"name":"B","value":2}]}]=]
        [=[{"A":[{"name":"B","value":1},{"name":"C","id":"B","value":2}]}]=]
        [=[{"A":[{"name":"1x","value":1}]}]=]
        [=[{"A":[{"name":"B","value":4294967296}]}]=]
        [=[{"A":[{"name":"B","value":true}]}]=]
        [=[{"A":[{"name":"B","value":1,"lable":"Test"}]}]=])
    file(WRITE "${source}" "${invalid}")
    run_generator(1)
endforeach()

file(SHA256 "${header}" current)
if(NOT current STREQUAL original)
    message(FATAL_ERROR "Failed generation or --check modified the previous header")
endif()
