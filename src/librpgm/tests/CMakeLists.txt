add_executable(rpgm_model_test ModelTest.cpp)
target_link_libraries(rpgm_model_test PRIVATE RPGM::Model)
add_test(NAME rpgm_model COMMAND rpgm_model_test)

add_executable(rpgm_round_trip_test CommandRoundTripTest.cpp)
target_link_libraries(rpgm_round_trip_test PRIVATE RPGM::Model)
add_test(NAME rpgm_round_trip COMMAND rpgm_round_trip_test)
