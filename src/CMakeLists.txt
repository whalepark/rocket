cmake_minimum_required(VERSION 3.10)

project(SomeKindaService LANGUAGES CXX C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
# set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC -O2") # this is for release build
set(CMAKE_BUILD_TYPE Debug) # this is for debug build
list(APPEND CMAKE_PREFIX_PATH "$ENV{HOME}/.local")
set(ENV{LD_LIBRARY_PATH} "$ENV{HOME}/.local/lib:$ENV{LD_LIBRARY_PATH}")

add_definitions(-D_GNU_SOURCE)

include_directories(BEFORE $ENV{HOME}/.local/include)
include_directories(${CMAKE_SOURCE_DIR}/include)
link_directories(${CMAKE_SOURCE_DIR}/../lib)
link_directories($ENV{HOME}/.local/lib)

file(GLOB ABSL_LIBRARIES "$ENV{HOME}/.local/lib/libabsl*.so")
find_package(Protobuf REQUIRED CONFIG)
find_package(gRPC REQUIRED)
set(GRPC_CPP_PLUGIN "$ENV{HOME}/.local/bin/grpc_cpp_plugin")

find_package(OpenCV REQUIRED)
include_directories(${OpenCV_INCLUDE_DIRS})

find_library(PAPI_LIBRARY NAMES papi)

find_package(OpenVINO REQUIRED)


file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/include/proto)
set(PROTOBUF_INPUT_DIR ${CMAKE_SOURCE_DIR}/proto)
set(PROTOBUF_OUTPUT_DIR ${CMAKE_SOURCE_DIR}/include/proto)

file(GLOB PROTO_FILES "${PROTOBUF_INPUT_DIR}/*.proto")
message("Protobuf input files: ${PROTO_FILES}")

foreach(PROTO_FILE ${PROTO_FILES})
    get_filename_component(PROTO_NAME ${PROTO_FILE} NAME_WE)
    set(PROTO_SRC ${PROTOBUF_OUTPUT_DIR}/${PROTO_NAME}.pb.cc)
    set(PROTO_HDR ${PROTOBUF_OUTPUT_DIR}/${PROTO_NAME}.pb.h)
    set(GRPC_SRC ${PROTOBUF_OUTPUT_DIR}/${PROTO_NAME}.grpc.pb.cc)
    set(GRPC_HDR ${PROTOBUF_OUTPUT_DIR}/${PROTO_NAME}.grpc.pb.h)

    message(STATUS "PROTOBUF_PROTOC_EXECUTABLE: ${PROTOBUF_PROTOC_EXECUTABLE}:")
    message(STATUS "GRPC_CPP_PLUGIN: ${GRPC_CPP_PLUGIN}:")
    message(STATUS "LD_LIBRARY_PATH=$ENV{HOME}/.local/lib:$ENV{LD_LIBRARY_PATH} ${PROTOBUF_PROTOC_EXECUTABLE}
    --cpp_out=${PROTOBUF_OUTPUT_DIR}
    --grpc_out=${PROTOBUF_OUTPUT_DIR}
    --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN}
    --proto_path=${PROTOBUF_INPUT_DIR}
    ${PROTO_FILE}")

    add_custom_command(
        OUTPUT ${PROTO_SRC} ${PROTO_HDR} ${GRPC_SRC} ${GRPC_HDR}
        COMMAND LD_LIBRARY_PATH=$ENV{HOME}/.local/lib:$ENV{LD_LIBRARY_PATH} ${PROTOBUF_PROTOC_EXECUTABLE}
                --cpp_out=${PROTOBUF_OUTPUT_DIR}
                --grpc_out=${PROTOBUF_OUTPUT_DIR}
                --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN}
                --proto_path=${PROTOBUF_INPUT_DIR}
                ${PROTO_FILE}
        DEPENDS ${PROTO_FILE}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        VERBATIM
    )
    set(PROTO_SRCS ${PROTO_SRCS} ${PROTO_SRC} ${GRPC_SRC})
    set(PROTO_HDRS ${PROTO_HDRS} ${PROTO_HDR} ${GRPC_HDR})

    message(STATUS "Generated files for ${PROTO_FILE}:")
    message(STATUS "  ${PROTO_SRC}")
    message(STATUS "  ${PROTO_HDR}")
    message(STATUS "  ${GRPC_SRC}")
    message(STATUS "  ${GRPC_HDR}")

endforeach()

find_package(nlohmann_json 3.2.0 REQUIRED)
# find_library(ONNXRUNTIME_LIB NAMES onnxruntime PATHS $ENV{HOME}/.local/lib NO_DEFAULT_PATH)
# if(ONNXRUNTIME_LIB)
#     message(STATUS "Found ONNX Runtime library: ${ONNXRUNTIME_LIB}")
# else()
#     message(FATAL_ERROR "ONNX Runtime library not found in $ENV{HOME}/.local/lib")
# endif()
# find_package(onnxruntime REQUIRED)


add_custom_target(ProtoFiles ALL DEPENDS ${PROTO_SRCS} ${PROTO_HDRS})

set_directory_properties(PROPERTIES ADDITIONAL_MAKE_CLEAN_FILES "${PROTO_SRCS};${PROTO_HDRS}")

add_subdirectory(profile)
add_subdirectory(lib)
add_subdirectory(ipc)
add_subdirectory(applications)