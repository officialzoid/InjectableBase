MC_VERSION := 26.3

CXX := g++
WINDRES := windres
JAVA_HOME ?= $(shell java -XshowSettings:properties -version 2>&1 | sed -n 's/.*java\.home = //p' | tr -d '\r')
JDK := $(subst \,/,$(JAVA_HOME))

CXXFLAGS := -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wno-missing-field-initializers -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DNOMINMAX
LDFLAGS := -mwindows -static -ld3d11 -ld3dcompiler -ldwrite -ldwmapi -luser32

ROOT := injector
SRC := $(ROOT)/src
BUILD := build
GAME := $(BUILD)/game-$(MC_VERSION)
TARGET := $(BUILD)/frog.exe
OBJS := $(BUILD)/main.o $(BUILD)/gfx.o $(BUILD)/inject.o $(BUILD)/resources.o
HDRS := $(wildcard $(SRC)/*.h)
JAVA_SRCS := $(wildcard payload/src/gg/frog/*.java payload/src/gg/frog/*/*.java payload/src/gg/frog/*/*/*.java payload/src/gg/frog/*/*/*/*.java)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD)/%.o: $(SRC)/%.cpp $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/bridge.dll: $(SRC)/bridge.cpp $(SRC)/input.cpp $(SRC)/tick.cpp $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -I"$(JDK)/include" -I"$(JDK)/include/win32" -shared -static -s $(SRC)/bridge.cpp $(SRC)/input.cpp $(SRC)/tick.cpp -o $@ -luser32

$(GAME)/.done: payload/Setup.java | $(BUILD)
	"$(JDK)/bin/java" payload/Setup.java $(MC_VERSION) $(GAME)
	touch $@

$(BUILD)/payload.jar: $(JAVA_SRCS) $(ROOT)/assets/intervar.ttf $(GAME)/.done
	rm -rf $(BUILD)/classes
	"$(JDK)/bin/javac" --release 25 -encoding UTF-8 -proc:none -cp "$(GAME)/*" -d $(BUILD)/classes $(JAVA_SRCS)
	"$(JDK)/bin/jar" --create --file $@ -C $(BUILD)/classes . -C $(ROOT) assets/intervar.ttf

$(BUILD)/resources.o: $(ROOT)/resources.rc $(ROOT)/assets/intervar.ttf $(BUILD)/bridge.dll $(BUILD)/payload.jar
	$(WINDRES) -I $(ROOT) -I $(BUILD) $< -O coff -o $@

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)

.PHONY: all clean
