CXX = g++
CXXFLAGS = -std=c++14 -Wall

SOURCE_DIR = src
EXEC_DIR = bin
PROTO_DIR = $(SOURCE_DIR)/applications/proto

LIB_PATHS = -L/home/$(USER)/.local/lib -L/usr/local/lib
# LIB_ABSL  = 	-labsl_synchronization \
# 				-labsl_cord \
# 				-labsl_cord_internal \
# 				-labsl_cordz_info \
# 				-labsl_cordz_functions \
# 				-labsl_log_internal_check_op \
# 				-labsl_log_internal_conditions
LIB_FLAGS = -lgrpc++ -lgrpc -lprotobuf -lpthread -ldl -lgpr $(LIB_ABSL)

HEADER_PATHS = -I/home/$(USER)/.local/include -I/usr/local/include

export LD_LIBRARY_PATH := /home/$(USER)/.local/lib:$(LD_LIBRARY_PATH)

.PHONY: all clean echo applications

all: applications

applications: echo
	@echo "Applications have been built successfully."

echo:
	@mkdir -p $(EXEC_DIR) $(PROTO_DIR) || exit 1
	LD_LIBRARY_PATH=$(LD_LIBRARY_PATH):/home/misun/.local/lib
	protoc -I. --grpc_out=$(PROTO_DIR) --plugin=protoc-gen-grpc=`which grpc_cpp_plugin` --proto_path=$(SOURCE_DIR)/comm/grpc moti.proto
	protoc -I. --cpp_out=$(PROTO_DIR) --proto_path=$(SOURCE_DIR)/comm/grpc moti.proto
	$(CXX) $(CXXFLAGS) $(HEADER_PATHS) $(SOURCE_DIR)/applications/server.cpp $(PROTO_DIR)/moti.grpc.pb.cc $(PROTO_DIR)/moti.pb.cc $(LIB_PATHS) $(LIB_FLAGS) -o $(EXEC_DIR)/server
	# $(CXX) $(CXXFLAGS) $(HEADER_PATHS) $(SOURCE_DIR)/applications/client.cpp $(PROTO_DIR)/moti.grpc.pb.cc $(PROTO_DIR)/moti.pb.cc $(LIB_PATHS) $(LIB_FLAGS) -o $(EXEC_DIR)/client

clean:
	rm -f $(EXEC_DIR)/* $(PROTO_DIR)/*.pb.cc $(PROTO_DIR)/*.pb.h