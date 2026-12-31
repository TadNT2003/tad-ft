# include(FetchContent)
# FetchContent_Declare(
#     googletest
#     URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
# )
# set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)  # Windows: match the CRT your code uses
# FetchContent_MakeAvailable(googletest)
find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

# -- common
add_executable(tad_ft_common_tests
    common/byte_writer_test.cpp
    common/byte_reader_test.cpp)
target_link_libraries(tad_ft_common_tests PRIVATE tad::common tad_ft_warnings GTest::gtest_main)
gtest_discover_tests(tad_ft_common_tests)

# -- protocol
add_executable(tad_ft_protocol_tests
    protocol/frame_decoder_test.cpp
    protocol/frame_encoder_test.cpp
    protocol/message_codec_test.cpp
    protocol/type_range_test.cpp)
target_link_libraries(tad_ft_protocol_tests PRIVATE tad::protocol tad_ft_warnings GTest::gtest_main)
gtest_discover_tests(tad_ft_protocol_tests)

# -- net
find_package(asio CONFIG REQUIRED)
add_executable(tad_ft_net_tests
    net/connection_test.cpp)
target_link_libraries(tad_ft_net_tests PRIVATE tad::net tad_ft_warnings GTest::gtest_main)
gtest_discover_tests(tad_ft_net_tests)
