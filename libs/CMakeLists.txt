# Library compile and link
function(tad_add_library name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES;DEPENDS")
    list(TRANSFORM ARG_SOURCES PREPEND "tad/${name}/")

    add_library(tad_ft_${name} ${ARG_SOURCES})
    add_library(tad::${name} ALIAS tad_ft_${name})
    target_include_directories(tad_ft_${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tad_ft_${name}
        PUBLIC ${ARG_DEPENDS}
        PRIVATE tad_ft_warnings
    )
endfunction()

# Each components library
tad_add_library(common
    SOURCES byte_writer.cpp byte_reader.cpp helper.cpp
    DEPENDS
)

tad_add_library(protocol
    SOURCES frame_decoder.cpp frame_encoder.cpp
    DEPENDS tad::common
)

find_package(asio CONFIG REQUIRED)
tad_add_library(net
    SOURCES connection.cpp
    DEPENDS asio::asio tad::common tad::protocol
)

# --- common (Manual added)
# add_library(tad_ft_common common/byte_writer.cpp)
# add_library(tad::common ALIAS tad_ft_common)
# target_include_directories(tad_ft_common PUBLIC common)
# target_link_libraries(tad_ft_common PRIVATE tad_ft_warnings)