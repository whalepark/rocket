# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../bin/echo)
get_filename_component(DIR_NAME ${CMAKE_CURRENT_SOURCE_DIR} NAME)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../bin/${DIR_NAME})

add_executable(${DIR_NAME}_client client.cpp)
add_executable(${DIR_NAME}_server server.cpp)

set_target_properties(${DIR_NAME}_client PROPERTIES OUTPUT_NAME client)
set_target_properties(${DIR_NAME}_server PROPERTIES OUTPUT_NAME server)

target_link_libraries(${DIR_NAME}_server
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    gRPC::grpc++ 
    gRPC::grpc
    protobuf::libprotobuf
    ${OpenCV_LIBS}
    papi
    accel-config
    milvus_sdk
    openvino::runtime
)

target_link_libraries(${DIR_NAME}_client
    PRIVATE
    ipc
    nop
    profile
    ${PROTOBUF_LIBRARIES}
    gRPC::grpc++ 
    gRPC::grpc
    protobuf::libprotobuf
    ${OpenCV_LIBS}
    papi
    accel-config
    nlohmann_json::nlohmann_json
    milvus_sdk
    openvino::runtime
)
# target_link_libraries(server PRIVATE $ENV{HOME}/.local/lib/libprotobuf.so $ENV{HOME}/.local/lib/libgrpc++.so $ENV{HOME}/.local/lib/libgrpc.so ipc)
# target_link_libraries(client PRIVATE $ENV{HOME}/.local/lib/libprotobuf.so $ENV{HOME}/.local/lib/libgrpc++.so $ENV{HOME}/.local/lib/libgrpc.so ipc)

add_dependencies(${DIR_NAME}_client ProtoFiles)
add_dependencies(${DIR_NAME}_server ProtoFiles)
