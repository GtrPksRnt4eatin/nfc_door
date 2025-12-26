CC = gcc
TARGET = /bin/nfc

SRCS = main.c

LIBS = -lpcsclite -lcurl

INCLUDES = -I/usr/include/PCSC

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(SRCS) $(INCLUDES) $(LIBS) -o $(TARGET)

install:
	cp nfc.service /lib/systemd/system/nfc.service

clean:
	rm -f $(TARGET)
