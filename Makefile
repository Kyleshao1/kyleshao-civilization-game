CXX := c++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2 $(shell pkg-config --cflags Qt6Widgets)
LDFLAGS := $(shell pkg-config --libs Qt6Widgets) -lsqlite3

TARGET := civilization
SRC := src/main.cpp

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

run: $(TARGET)
	./$(TARGET)

app: $(TARGET)
	./scripts/package_app.sh
