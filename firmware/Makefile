ARDUINO_CLI ?= arduino-cli
DFU_UTIL ?= dfu-util
FQBN ?= STMicroelectronics:stm32:GenF4:pnum=BLACKPILL_F411CE

SKETCH := arduino/SpeedyBeeStopTest
BUILD_DIR := target/arduino/SpeedyBeeStopTest
BUILD_BIN := $(BUILD_DIR)/SpeedyBeeStopTest.ino.bin
BIN ?= $(BUILD_BIN)
DFU_ARGS := -d 0483:df11 -a 0 -s 0x08000000:leave

.PHONY: build flash flash-bin

build:
	$(ARDUINO_CLI) compile --fqbn "$(FQBN)" --output-dir "$(BUILD_DIR)" "$(SKETCH)"

flash: build
	$(DFU_UTIL) $(DFU_ARGS) -D "$(BUILD_BIN)"

flash-bin:
	@test -f "$(BIN)" || { echo "Missing binary: $(BIN). Run make build or pass BIN=path." >&2; exit 1; }
	$(DFU_UTIL) $(DFU_ARGS) -D "$(BIN)"
