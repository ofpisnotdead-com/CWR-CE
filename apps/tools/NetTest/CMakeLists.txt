cmake_minimum_required(VERSION 3.25)

project(NetTest
    VERSION 1.0.0
    DESCRIPTION "Loopback UDP network stress test"
    LANGUAGES CXX
)

add_executable(NetTest
    main.cpp
)

target_link_libraries(NetTest
    PRIVATE
        Poseidon
)

if(UNIX)
    target_link_libraries(NetTest PRIVATE pthread dl)
endif()

target_include_directories(NetTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}/engine
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(NetTest PRIVATE cxx_std_20)

include(${CMAKE_SOURCE_DIR}/cmake/DistCopy.cmake)
dist_copy(NetTest EXTRA profile-c.txt profile-s.txt nettest.txt)
