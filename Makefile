CC = gcc
WINDRES = windres
CFLAGS = -O3 -march=native -Wall -Wextra -std=c11
LDFLAGS = -mwindows -lopengl32 -lgdi32 -luser32 -lcomdlg32 -lwinmm -lm

OBJS = main.o midi_parser.o audio_engine.o renderer_gl.o hud_settings.o skyfx_res.o
TARGET = SkyFX.exe

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

%.o: %.c skyfx.h audio_engine.h renderer_ui.h
	$(CC) $(CFLAGS) -c $< -o $@

skyfx_res.o: skyfx.rc skyfx.ico
	$(WINDRES) skyfx.rc -O coff -o skyfx_res.o

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(OBJS) $(TARGET)
