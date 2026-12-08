# ПК-симулятор прошивки (Linux / MSYS2 / WSL): make && ./sim  -> screens/*.ppm
A = ../firmware/Core/App
SRC = $(A)/app.c $(A)/motion.c $(A)/spindle.c $(A)/inputs.c $(A)/ops.c $(A)/gcode.c $(A)/config.c \
      $(A)/w25q.c $(A)/gfx.c $(A)/fonts.c $(A)/lcd.c $(A)/ui.c $(A)/ui_ops.c $(A)/util.c \
      $(A)/catalog_io.c $(A)/usbdisk.c sim_hw.c sim_fatfs.c
CFLAGS = -O1 -g -Wall -Wextra -Wno-unused-parameter -I$(A) -Istubs
all: sim test_motion test_gcode
sim: sim_main.c $(SRC)
	mkdir -p shots usb && cp ../usb_files/demo_part.nc usb/ && $(CC) $(CFLAGS) -o $@ $^ -lm
test_motion: test_motion.c $(A)/motion.c $(A)/spindle.c $(A)/ops.c $(A)/config.c $(A)/w25q.c sim_hw.c
	$(CC) $(CFLAGS) -o $@ $^ -lm
test_gcode: test_gcode.c $(A)/motion.c $(A)/spindle.c $(A)/gcode.c $(A)/config.c $(A)/w25q.c sim_hw.c
	$(CC) $(CFLAGS) -o $@ $^ -lm
