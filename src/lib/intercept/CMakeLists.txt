set(CMAKE_POSITION_INDEPENDENT_CODE ON)

add_library(timeddto SHARED timeddto.c)
add_library(timedlibc SHARED timedlibc.c)
add_library(nop SHARED nop.c)
add_library(chunksize SHARED chunksize.c)

target_link_libraries(timeddto accel-config dl)

set_source_files_properties(timeddto.c PROPERTIES LANGUAGE C)
set_source_files_properties(timedlibc.c PROPERTIES LANGUAGE C)
set_source_files_properties(nop.c PROPERTIES LANGUAGE C)
set_source_files_properties(chunksize.c PROPERTIES LANGUAGE C)

get_filename_component(DIR_NAME ${CMAKE_CURRENT_SOURCE_DIR} NAME)
set_target_properties(timeddto timedlibc nop chunksize PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../lib/${DIR_NAME})
message("LIBRARY_OUTPUT_DIRECTORY: ${CMAKE_SOURCE_DIR}/../lib/${DIR_NAME}")

# Clean target
set_property(DIRECTORY PROPERTY ADDITIONAL_MAKE_CLEAN_FILES 
    "${CMAKE_SOURCE_DIR}/../lib/${DIR_NAME}/*.o"
    "${CMAKE_SOURCE_DIR}/../lib/${DIR_NAME}/*.so"
)