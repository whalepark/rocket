SRC_DIR := ./src
BIN_DIR := ./bin
CXXFLAGS := -std=c++17 -O0
# LDFLAGS := -lpapi -lpthread
LDFLAGS := -lpthread

all: $(BIN_DIR)/run

$(BIN_DIR)/run: $(SRC_DIR)/run.cpp
	mkdir -p $(BIN_DIR)
	g++ $(CXXFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -rf $(BIN_DIR)