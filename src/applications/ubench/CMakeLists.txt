# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../bin/echo)
get_filename_component(DIR_NAME ${CMAKE_CURRENT_SOURCE_DIR} NAME)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../bin/${DIR_NAME})

add_executable(prod-store prod-store.cpp)
add_executable(load-cons load-cons.cpp)
add_executable(dsa-memcpy-per-size dsa-memcpy-per-size.cpp)
add_executable(cache-injection cache-injection.cpp)
add_executable(sync-overheads sync-overheads.cpp)

# set_target_properties(${DIR_NAME}_client PROPERTIES OUTPUT_NAME client)
# set_target_properties(${DIR_NAME}_server PROPERTIES OUTPUT_NAME server)

target_link_libraries(prod-store
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    gRPC::grpc++ 
    gRPC::grpc
    protobuf::libprotobuf
    ${OpenCV_LIBS}
    accel-config
    openvino::runtime
    milvus_sdk
)

target_link_libraries (load-cons
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    gRPC::grpc++ 
    gRPC::grpc
    protobuf::libprotobuf
    ${OpenCV_LIBS}
    accel-config
)

target_link_libraries (dsa-memcpy-per-size
    PRIVATE
    accel-config
)

target_link_libraries (cache-injection
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    papi
    accel-config
)

target_link_libraries (sync-overheads
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    papi
    accel-config
)