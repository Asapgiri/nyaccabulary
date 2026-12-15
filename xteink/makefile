.PHONY: build
build:
	idf.py build flash monitor

preserve:
	mkdir -p _backup
	esptool.py --chip esp32c3 -b 460800 read_flash 0x0 0x1000000 _backup/stock_backup.bin

restore:
	esptool.py --chip esp32c3 -b 460800 write_flash 0x0 _backup/stock_backup.bin
