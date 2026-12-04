cmake_minimum_required(VERSION 3.20)
project(event_travel_erp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(ERP_BUILD_TESTS "Build unit tests" ON)
option(ERP_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(ERP_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(ERP_BUILD_TESTS)
  enable_testing()
endif()

add_subdirectory(server)
