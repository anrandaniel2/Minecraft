CXX ?= g++
CPPFLAGS ?= -I.
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -Wpedantic -pthread -MMD -MP
LDFLAGS ?= -pthread -ldl
BUILD_DIR ?= build
SOURCES := $(shell find engine renderer world chunks generation meshing gameplay physics entities inventory network protocol resources audio ui platform -name '*.cpp' -not -path 'platform/android/*' -not -path 'platform/main.cpp' | sort)
TEST_SOURCES := $(shell find tests -name '*_test.cpp' | sort)
APP_SOURCES := platform/main.cpp
APP := $(BUILD_DIR)/obsidian
TESTS := $(BUILD_DIR)/obsidian_tests
OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
APP_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(APP_SOURCES))
TEST_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(TEST_SOURCES))
DEPS := $(OBJECTS:.o=.d) $(APP_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)
-include $(DEPS)

.PHONY: all app test clean benchmark screenshot android
all: app test
app: $(APP)
test: $(TESTS)
	$(TESTS)

$(APP): $(OBJECTS) $(APP_OBJECTS)
	$(CXX) $(LDFLAGS) $^ -o $@

$(TESTS): $(OBJECTS) $(TEST_OBJECTS)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

benchmark: $(APP)
	$(APP) --benchmark

screenshot: $(APP)
	$(APP) --screenshot build/menu.png

android:
	@echo 'Use android/build-apk.sh with ANDROID_HOME and ANDROID_NDK_HOME configured.'

clean:
	rm -rf $(BUILD_DIR)
