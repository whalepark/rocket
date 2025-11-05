add_library(profile
    profiler.cpp
)

target_link_libraries(profile
    PRIVATE
    nop
)

# target_link_libraries(profile
#     PRIVATE 
#     ${PROTOBUF_LIBRARIES}
#     gRPC::grpc++ 
#     gRPC::grpc
#     protobuf::libprotobuf
#     ${ABSL_LIBRARIES}
# )

# add_dependencies(ipc ProtoFiles)
