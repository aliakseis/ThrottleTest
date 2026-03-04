cmake_minimum_required(VERSION 3.16)
project(ThrottleTest)

set(CMAKE_AUTOMOC ON)

#find_package(Qt6 REQUIRED COMPONENTS Core Network)
# For Qt5:
find_package(Qt5 REQUIRED COMPONENTS Core Network)

add_executable(ThrottleTest main.cpp)

target_link_libraries(ThrottleTest
    #Qt6::Core Qt6::Network
    # For Qt5:
    Qt5::Core Qt5::Network
)
