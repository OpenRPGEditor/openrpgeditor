add_executable(rpgm_model_test ModelTest.cpp)
target_link_libraries(rpgm_model_test PRIVATE RPGM::Model)
add_test(NAME rpgm_model COMMAND rpgm_model_test)
