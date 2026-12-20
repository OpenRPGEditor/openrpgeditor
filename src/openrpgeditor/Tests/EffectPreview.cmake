# Frames 2 and 5 of Hit Physical in the unmodified MZ starter project.
foreach(frame IN ITEMS 2 5)
    set(image "${CMAKE_CURRENT_BINARY_DIR}/effect-${frame}.ppm")
    execute_process(COMMAND "${EDITOR}" --animation=1 --animation-frame=${frame}
        --snapshot "${image}" "${PROJECT}" RESULT_VARIABLE result TIMEOUT 30)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "MZ preview failed for frame ${frame}")
    endif()
    file(SHA256 "${image}" hash_${frame})
    file(REMOVE "${image}")
endforeach()
if(hash_2 STREQUAL hash_5)
    message(FATAL_ERROR "No visible change between MZ effect frames")
endif()
