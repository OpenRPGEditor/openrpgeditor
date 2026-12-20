# Frames 2 and 5 of Hit Physical in the unmodified MZ starter project.
if(SPRITES)
    set(mode --effect-sprites)
endif()
foreach(frame IN ITEMS 2 5)
    set(image "${CMAKE_CURRENT_BINARY_DIR}/effect-${SPRITES}-${frame}.ppm")
    execute_process(COMMAND "${EDITOR}" ${mode} --animation=1 --animation-frame=${frame}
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

if(SPRITES)
    # Hit Fire includes a ring. Do not silently render only the sprite subset.
    set(image "${CMAKE_CURRENT_BINARY_DIR}/unsupported-ring.ppm")
    file(REMOVE "${image}")
    execute_process(COMMAND "${EDITOR}" --animation=3 --effect-sprites --snapshot "${image}" "${PROJECT}"
        RESULT_VARIABLE result TIMEOUT 30)
    if(NOT result MATCHES "^[1-9][0-9]*$" OR EXISTS "${image}")
        message(FATAL_ERROR "Sprite renderer accepted or partially drew a ring effect")
    endif()
endif()
