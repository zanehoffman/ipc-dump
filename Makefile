PREFIX ?= /usr/local
BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: all clean install

all:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$(PREFIX)
	$(CMAKE) --build $(BUILD_DIR)

install:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$(PREFIX)
	$(CMAKE) --build $(BUILD_DIR)
	$(CMAKE) --install $(BUILD_DIR) --prefix $(DESTDIR)$(PREFIX)

clean:
	rm -rf $(BUILD_DIR) ipc-dump src/*.o
