add_library(ipc
    ipc_client.cpp
    ipc_server.cpp
    shmem_server.cpp
    ../include/proto/somekindaservice.grpc.pb.cc
    ../include/proto/somekindaservice.pb.cc
)

target_link_libraries(ipc
    PRIVATE 
    ${PROTOBUF_LIBRARIES}
    gRPC::grpc++ 
    gRPC::grpc
    protobuf::libprotobuf
    ${ABSL_LIBRARIES}
    ${OpenCV_LIBS}
    papi
    accel-config
    onnxruntime
    xgboost
    milvus_sdk
)

add_dependencies(ipc ProtoFiles)
