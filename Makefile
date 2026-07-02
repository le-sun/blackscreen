CC      = x86_64-w64-mingw32-gcc
WINDRES = x86_64-w64-mingw32-windres
CFLAGS  = -O2 -mwindows -Wall -Wextra
LIBS    = -lgdi32 -luser32 -lshell32

blackscreen.exe: app.c resource.o
	$(CC) app.c resource.o -o $@ $(CFLAGS) $(LIBS)

resource.o: resource.rc resource.h icon.ico
	$(WINDRES) resource.rc -o $@

clean:
	rm -f blackscreen.exe resource.o

.PHONY: clean
