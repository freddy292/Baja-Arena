TARGET = baja
OBJS = main.o

CFLAGS = -O2 -G0 -Wall -DBAJA_AUDIO

LIBS = -lpspaudio -lpspgum -lpspgu -lpspctrl -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Baja Arena

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
