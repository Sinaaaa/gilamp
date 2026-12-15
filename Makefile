# Thin wrapper around CMake so everything runs from the source folder:
#   make                 configure + build into ./build  (as your normal user)
#   sudo make install    install the already-built binary, desktop entry and icon
#   sudo make uninstall  remove exactly what was installed
#   make clean           delete ./build
# Optional: make PREFIX=/usr   (default /usr/local)
BUILD  ?= build
PREFIX ?= /usr/local
JOBS   ?= $(shell nproc 2>/dev/null || echo 2)

.PHONY: all install uninstall clean

all:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$(PREFIX)
	cmake --build $(BUILD) -j$(JOBS)

# No build step here on purpose: `sudo make install` must not leave root-owned files in ./build
install:
	@test -f $(BUILD)/gilamp || { echo "Not built yet: run 'make' first (as your normal user), then 'sudo make install'."; exit 1; }
	cmake --install $(BUILD)

uninstall:
	@test -f $(BUILD)/cmake_uninstall.cmake || { echo "Nothing to uninstall: no $(BUILD)/ directory from the original build."; exit 1; }
	cmake -P $(BUILD)/cmake_uninstall.cmake

clean:
	rm -rf $(BUILD)
