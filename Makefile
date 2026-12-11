CXX = clang++
COMMON_FLAGS = -std=c++20 -I ./includes -Wall -Wextra -pedantic -pthread
CXXFLAGS = $(COMMON_FLAGS) -fsanitize=address,undefined -fno-sanitize-recover=all -g -O0
RELEASE_FLAGS = $(COMMON_FLAGS) -O2 -DNDEBUG

TARGET = ./bin/exec
RELEASE_TARGET = ./bin/exec_release
SRCS = $(wildcard src/*.cc)
OBJS = $(SRCS:.cc=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

release: $(RELEASE_TARGET)

$(RELEASE_TARGET): $(SRCS)
	$(CXX) $(RELEASE_FLAGS) $(SRCS) -o $(RELEASE_TARGET)

src/%.o: src/%.cc
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET) $(RELEASE_TARGET)

.PHONY: all release clean
