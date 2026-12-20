# Compare two ticks of each stock MZ effect to catch empty or frozen previews.
function(check_animation id first last)
    foreach(frame IN ITEMS ${first} ${last})
        set(image "${CMAKE_CURRENT_BINARY_DIR}/effect-${SPRITES}-${id}-${frame}.ppm")
        file(REMOVE "${image}")
        execute_process(COMMAND "${EDITOR}" ${mode} --animation=${id} --animation-frame=${frame}
            --snapshot "${image}" "${PROJECT}" RESULT_VARIABLE result TIMEOUT 30)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "MZ preview failed for animation ${id}, frame ${frame}")
        endif()
        file(SHA256 "${image}" hash_${frame})
        file(REMOVE "${image}")
    endforeach()
    if(hash_${first} STREQUAL hash_${last})
        message(FATAL_ERROR "No visible change between frames of MZ animation ${id}")
    endif()
endfunction()

if(SPRITES)
    set(mode --effect-sprites)
endif()
check_animation(1 2 5) # Hit Physical, sprites
check_animation(3 2 4) # Hit Fire, ring
check_animation(6 2 4) # Slash Physical, tracks
check_animation(60 8 16) # Blind, subtractive particles
check_animation(15 6 8) # Pierce Thunder, mixed geometry crossing the camera

if(SPRITES)
    # Heal One 2 includes models. Reject the complete effect before drawing.
    set(image "${CMAKE_CURRENT_BINARY_DIR}/unsupported-model.ppm")
    file(REMOVE "${image}")
    execute_process(COMMAND "${EDITOR}" --animation=42 --effect-sprites --snapshot "${image}" "${PROJECT}"
        RESULT_VARIABLE result TIMEOUT 30)
    if(NOT result MATCHES "^[1-9][0-9]*$" OR EXISTS "${image}")
        message(FATAL_ERROR "Portable renderer accepted or partially drew a model effect")
    endif()
endif()
