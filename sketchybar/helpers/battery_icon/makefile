# A rebuilt helper may draw differently: drop the images cached by battery.lua
bin/battery_icon: battery_icon.c | bin
	clang -std=c99 -O3 -framework CoreFoundation -framework CoreGraphics -framework CoreText -framework ImageIO $< -o $@
	rm -rf "$(HOME)/.cache/sketchybar/battery"

bin:
	mkdir bin
