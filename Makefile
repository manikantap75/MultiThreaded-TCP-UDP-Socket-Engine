CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude

ifeq ($(OS),Windows_NT)
    LDFLAGS := -lws2_32
    EXE     := .exe
else
    LDFLAGS := -pthread
    EXE     :=
endif

CORE_SRCS := src/ThreadPool.cpp src/PacketProtocol.cpp src/TcpServer.cpp src/UdpServer.cpp

.PHONY: all clean test

all: build/server$(EXE) build/client$(EXE) build/test_suite$(EXE)

build:
	mkdir -p build

build/server$(EXE): $(CORE_SRCS) src/server_main.cpp | build
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

build/client$(EXE): src/PacketProtocol.cpp src/client_main.cpp | build
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

build/test_suite$(EXE): $(CORE_SRCS) tests/test_protocol_and_pool.cpp | build
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

test: build/test_suite$(EXE)
	./build/test_suite$(EXE)

clean:
	rm -rf build
