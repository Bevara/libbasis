cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LIBBASIS_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_basis.c
        ${CMAKE_CURRENT_SOURCE_DIR}/basis_decode.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/basis_stubs.cpp
)

# Binomial's transcoder (basisu_transcoder.cpp) and the Zstandard decoder it
# vendors, built without exceptions or RTTI.
SET(LIBBASIS_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libbasisu_transcoder.a
)

SET(LIBBASIS_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# The wrapper sees the transcoder's headers, so it is built the same way.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/basis_decode.cpp ${CMAKE_CURRENT_SOURCE_DIR}/basis_stubs.cpp
        PROPERTIES COMPILE_FLAGS "-std=c++17 -fno-exceptions -fno-rtti -DNDEBUG -DBASISD_SUPPORT_KTX2=1 -DBASISD_SUPPORT_KTX2_ZSTD=1")

add_filter(libbasis
        "${LIBBASIS_SRC}"
        "${LIBBASIS_LIBS}"
        []
        ""
        "${LIBBASIS_INC}"
        ""
        "1")
