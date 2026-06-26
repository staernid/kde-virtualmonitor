CC = gcc
CXX = g++
CFLAGS = -O2 -Wall
CXXFLAGS = -O2 -Wall -std=c++17
LIBS = -lwayland-client

TARGET = kde-virtualmonitor
XML = zkde-screencast-unstable-v1.xml
GEN_H = zkde-screencast-unstable-v1-client-protocol.h
GEN_C = zkde-screencast-unstable-v1-protocol.c
GEN_O = zkde-screencast-unstable-v1-protocol.o

all: $(TARGET)

$(GEN_H): $(XML)
	wayland-scanner client-header $(XML) $(GEN_H)

$(GEN_C): $(XML)
	wayland-scanner public-code $(XML) $(GEN_C)

$(GEN_O): $(GEN_C)
	$(CC) $(CFLAGS) -c $(GEN_C) -o $(GEN_O)

$(TARGET): main.cpp $(GEN_H) $(GEN_O)
	$(CXX) $(CXXFLAGS) main.cpp $(GEN_O) -o $(TARGET) $(LIBS)

clean:
	rm -f $(TARGET) $(GEN_H) $(GEN_C) $(GEN_O)

.PHONY: all clean
