CXX = clang++
CXXFLAGS = -std=c++20 -I ./includes -Wall -Wextra -pedantic \
            -fsanitize=address,undefined -fno-sanitize-recover=all -g -O0

TARGET = ./bin/exec
SRCS = $(wildcard src/*.cc)
OBJS = $(SRCS:.cc=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

src/%.o: src/%.cc
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean