bin/bar_events: bar_events.c | bin
	clang -std=c99 -O3 -framework CoreFoundation -framework CoreGraphics -framework IOKit -F/System/Library/PrivateFrameworks -framework SkyLight -framework ColorSync $< -o $@

bin:
	mkdir bin
