cmake_minimum_required(VERSION 3.10)
project(btclient C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -Werror -O2 -g")

file(GLOB SRC "src/*.c")
add_executable(btclient ${SRC})

target_include_directories(btclient PRIVATE src include)

