set(SOURCES bit_generation.cpp
            modulation.cpp
            pulse_shaping.cpp
            math_operations.cpp
            time_sync.cpp
            freq_sync.cpp
            ofdm.cpp)


set(HEADERS bit_generation.h
            modulation.h
            pulse_shaping.h
            math_operations.h
            time_sync.h
            freq_sync.h
            ofdm.h)



add_library(mylib ${SOURCES} ${HEADERS})
target_include_directories(mylib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mylib PUBLIC fftw3)
