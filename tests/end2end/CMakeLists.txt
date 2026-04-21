add_executable(end2end end2end.cpp)
target_link_libraries(end2end PRIVATE mylib fftw3)
add_test(NAME sdr_lessons_end2end COMMAND end2end)
