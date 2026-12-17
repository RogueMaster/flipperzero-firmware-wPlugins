APP_ID := socket_remote

.PHONY: build clean
build:
	ufbt

clean:
	rm -rf build dist
