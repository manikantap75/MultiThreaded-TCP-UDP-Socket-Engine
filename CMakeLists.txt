cmake_minimum_required(VERSION 3.14)
project(MultiThreadedSocketEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(socket_engine STATIC
    src/ThreadPool.cpp
    src/PacketProtocol.cpp
    src/TcpServer.cpp
    src/UdpServer.cpp
)

target_include_directories(socket_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(WIN32)
    target_link_libraries(socket_engine PUBLIC ws2_32)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(socket_engine PUBLIC Threads::Threads)
endif()

add_executable(socket_server src/server_main.cpp)
target_link_libraries(socket_server PRIVATE socket_engine)

add_executable(socket_client src/client_main.cpp)
target_link_libraries(socket_client PRIVATE socket_engine)

enable_testing()
add_executable(test_suite tests/test_protocol_and_pool.cpp)
target_link_libraries(test_suite PRIVATE socket_engine)
add_test(NAME SocketEngineTests COMMAND test_suite)
