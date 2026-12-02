cmake_minimum_required(VERSION 3.20)
project(boost_line_server LANGUAGES CXX)

find_package(Boost 1.74 CONFIG REQUIRED)
find_package(Threads REQUIRED)

add_executable(line_server main.cpp)
target_compile_features(line_server PRIVATE cxx_std_20)
target_link_libraries(line_server PRIVATE Boost::headers Threads::Threads)

if(WIN32)
    target_compile_definitions(line_server PRIVATE _WIN32_WINNT=0x0A00)
    target_link_libraries(line_server PRIVATE ws2_32 mswsock)
endif()
