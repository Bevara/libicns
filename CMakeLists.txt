cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic -fvisibility=hidden)

SET(LIBICNS_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_icns.c
        ${CMAKE_CURRENT_SOURCE_DIR}/icns.c
)

SET(LIBICNS_INC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(libicns
        "${LIBICNS_SRC}"
        ""
        []
        ""
        "${LIBICNS_INC}"
        ""
        "1")
