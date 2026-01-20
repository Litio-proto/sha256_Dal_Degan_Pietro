cmake_minimum_required(VERSION 3.10)

project(SHA256_DAL_DEGAN_PIETRO)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -pthread -g")

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_executable(server ./src/server.c)

target_link_libraries(server OpenSSL::SSL OpenSSL::Crypto Threads::Threads)

add_executable(client ./src/client.c)

target_link_libraries(client Threads::Threads)

add_custom_target(clean-temp COMMAND rm -f /tmp/fiforichiesta /tmp/fiforisposta* 
    COMMENT "Pulizia file FIFO temporanei")

message(STATUS "Configurazione completata")
message(STATUS "usa 'make clean-temp' per pulire i file temporanei oppure usa 'cmake --build .' per compilare")