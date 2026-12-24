# Host-side unit tests for the translation core (src/bridge.c).
#   make -C test          build and run
#   make -C test clean

CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O1 -g
CFLAGS  += -I../src -DBRIDGE_DEBUG=0

test: test_bridge test_bridge_ent test_lcd
	./test_bridge
	./test_bridge_ent
	./test_lcd

test_bridge: test_bridge.c ../src/bridge.c ../src/bridge.h ../src/config.h ../src/buttons.h ../src/button_maps.h
	$(CC) $(CFLAGS) -o $@ test_bridge.c ../src/bridge.c

# the SpaceMouse Enterprise build
test_bridge_ent: test_bridge.c ../src/bridge.c ../src/bridge.h ../src/config.h ../src/buttons.h ../src/button_maps.h
	$(CC) $(CFLAGS) -DBRIDGE_ENTERPRISE=1 -o $@ test_bridge.c ../src/bridge.c

test_lcd: test_lcd.c ../src/lcd.c ../src/lcd.h ../src/inflate.c ../src/inflate.h
	$(CC) $(CFLAGS) -o $@ test_lcd.c ../src/lcd.c ../src/inflate.c

clean:
	rm -f test_bridge test_bridge_ent test_lcd

.PHONY: test clean
