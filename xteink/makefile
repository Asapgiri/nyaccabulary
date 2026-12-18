.PHONY: build
build:
	idf.py build flash monitor

preserve:
	mkdir -p _backup
	esptool.py --chip esp32c3 -b 460800 read_flash 0x0 0x1000000 _backup/stock_backup.bin

restore:
	esptool.py --chip esp32c3 -b 460800 write_flash 0x0 _backup/stock_backup.bin

generate-fonts:
	python3 ttf_to_fontpack.py
		build/font.bin
		main/fonts-nsjpr.h \
    	--font japanese=NotoSansJP-Regular.ttf,halfwidth
		--max-size 128

flash-fonts:
	python -m esptool \
		--chip esp32c3 \
		--port /dev/tty.usbmodem1201 \
    	write_flash \
		0x410000 \
		build/font.bin
