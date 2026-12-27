# Now simply link against gtest or gtest_main as needed. Eg
include_directories("${PROJECT_SOURCE_DIR}/src")
include_directories("${PROJECT_SOURCE_DIR}/.pio/libdeps/esp32-prototype-v1/RR32CanLibrary/lib/")
#include_directories("${PROJECT_SOURCE_DIR}/lib/RotaryEncoder")
include_directories("${PROJECT_SOURCE_DIR}/test/sil/application")
include_directories("${PROJECT_SOURCE_DIR}/test/sil/mocks")
include_directories("${PROJECT_SOURCE_DIR}/test/sil/argtable3/src")

add_definitions(-DARGTABLE_HEADER_PATH="argtable3.h")

list(APPEND MOCK_SOURCES
  "mocks/Arduino.cpp"
)

file(GLOB ARGTABLE3_SOURCES "${PROJECT_SOURCE_DIR}/test/sil/argtable3/src/*.c")

add_executable(ApplicationSilTest
    application/MenuTest.cpp
    application/LocoVariantTest.cpp
    application/CanManagerTest.cpp
    application/StatusLedTest.cpp
    ${PROJECT_SOURCE_DIR}/src/hal/canManager.cpp
    ${PROJECT_SOURCE_DIR}/src/hal/StatusLed.cpp

    ${MOCK_SOURCES}
    ${ARGTABLE3_SOURCES}
    ${RR32CAN_SOURCES}
    ${applicationSources}
     )
target_link_libraries(ApplicationSilTest gtest_main gmock)
add_test(NAME gtest_ApplicationSil_test COMMAND ApplicationSilTest)

add_executable(EncoderHardwareTest
    application/EncoderInputTest.cpp
    application/DefaultLocomotiveTest.cpp
    mocks/Arduino.cpp
    ${PROJECT_SOURCE_DIR}/src/hal/Input.cpp
    ${PROJECT_SOURCE_DIR}/src/application/model/InputState.cpp
)
target_compile_definitions(EncoderHardwareTest PRIVATE HARDWARE_VERSION=4)
target_link_libraries(EncoderHardwareTest gtest_main gmock)
add_test(NAME gtest_EncoderHardware_test COMMAND EncoderHardwareTest)
