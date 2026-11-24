file(GLOB header_units CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/headers/*.cpp)
engine_add_test(headers_compile skeleton ${header_units} LIBS engine_common)

engine_add_test(common_helpers skeleton common_helpers.cpp LIBS engine_common)

# The one place all three vendored libraries may be included together: it proves the vendoring.
engine_add_test(vendored_libraries skeleton vendored_libraries.cpp LIBS tomlplusplus nlohmann_json lua)
