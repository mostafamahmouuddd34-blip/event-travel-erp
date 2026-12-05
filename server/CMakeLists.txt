find_package(OpenSSL REQUIRED)
find_library(ARGON2_LIBRARY NAMES argon2 REQUIRED)
find_path(ARGON2_INCLUDE_DIR argon2.h REQUIRED)
find_library(JSONCPP_LIBRARY NAMES jsoncpp REQUIRED)
find_path(JSONCPP_INCLUDE_DIR json/json.h PATH_SUFFIXES jsoncpp REQUIRED)

set(ERP_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)

# Business rules with no web or database dependency, so they are unit-testable in isolation.
add_library(erp_core STATIC
  src/core/bookings.cc
  src/core/config.cc
  src/core/fields.cc
  src/core/password.cc
  src/core/permissions.cc
  src/core/pricing.cc
  src/core/sales.cc
  src/core/tokens.cc
  src/core/validation.cc)
target_include_directories(erp_core PUBLIC src ${ARGON2_INCLUDE_DIR} ${JSONCPP_INCLUDE_DIR})
target_link_libraries(erp_core PUBLIC OpenSSL::Crypto ${ARGON2_LIBRARY} ${JSONCPP_LIBRARY})
target_compile_options(erp_core PRIVATE ${ERP_WARNINGS})

find_package(Drogon CONFIG REQUIRED)

add_executable(erp-server
  src/main.cc
  src/http/activities_controller.cc
  src/http/admin_controller.cc
  src/http/api.cc
  src/http/audit.cc
  src/http/auth.cc
  src/http/auth_controller.cc
  src/http/bookings_controller.cc
  src/http/crm_controller.cc
  src/http/dashboard_controller.cc
  src/http/events_controller.cc
  src/http/grants.cc
  src/http/hotels_controller.cc
  src/http/leads_controller.cc
  src/http/pipeline_controller.cc
  src/http/pricing_controller.cc
  src/http/pricing_queries.cc
  src/http/quotes_controller.cc
  src/http/records.cc
  src/http/roles_controller.cc
  src/http/sales_queries.cc
  src/http/settings.cc
  src/http/users_controller.cc)
find_package(PostgreSQL REQUIRED)
target_link_libraries(erp-server PRIVATE erp_core Drogon::Drogon PostgreSQL::PostgreSQL)
target_compile_options(erp-server PRIVATE -Wall -Wextra)
install(TARGETS erp-server RUNTIME DESTINATION bin)

if(ERP_BUILD_TESTS)
  # Prefer an installed GoogleTest (apt: libgtest-dev); download it only when missing.
  find_package(GTest CONFIG QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  enable_testing()
  add_executable(erp_core_tests
    tests/permissions_test.cc
    tests/password_test.cc
    tests/tokens_test.cc
    tests/validation_test.cc
    tests/config_test.cc
    tests/fields_test.cc
    tests/sales_test.cc
    tests/pricing_test.cc
    tests/bookings_test.cc)
  target_link_libraries(erp_core_tests PRIVATE erp_core GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(erp_core_tests)
endif()
