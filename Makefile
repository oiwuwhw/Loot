SDK      := $(shell xcrun --sdk iphoneos --show-sdk-path)
CXX      := $(shell xcrun --sdk iphoneos --find clang++)
STRIP    := $(shell xcrun --sdk iphoneos --find strip)
NAME     := libBedrockTool
OUT      := build/$(NAME).dylib

# STRIP_SYMBOLS=0 disables the post-link strip step below, in case something needs debugging.
STRIP_SYMBOLS := 1

CXXFLAGS := -std=c++20 -arch arm64 -isysroot $(SDK) -miphoneos-version-min=14.0 \
            -O2 -fvisibility=hidden -fvisibility-inlines-hidden -Wall -Wextra -I.
LDFLAGS  := -dynamiclib -arch arm64 -isysroot $(SDK) -miphoneos-version-min=14.0 \
                       -install_name @rpath/$(NAME).dylib -framework Foundation -framework UIKit -framework QuartzCore \
            -framework CoreGraphics

OBJS := build/Entry.o build/MachoImage.o build/MachVM.o build/MemScanner.o build/PatternScan.o build/Security.o build/UI.o

all: $(OUT)

$(OUT): $(OBJS)
	$(CXX) $(LDFLAGS) $(OBJS) -o $@
ifeq ($(STRIP_SYMBOLS),1)
	$(STRIP) -x -S $@
endif

build/%.o: %.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/%.o: %.mm | build
	$(CXX) $(CXXFLAGS) -fobjc-arc -c $< -o $@

build:
	mkdir -p build

clean:
	rm -rf build

.PHONY: all clean
