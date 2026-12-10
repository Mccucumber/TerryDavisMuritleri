CC = gcc
CFLAGS = -Wall -Wextra -g -pthread -Isrc/common
SRCS = src/main.c src/producer.c src/consumer.c src/common/buffer.c src/common/parser.c src/common/deadlock.c src/common/utils.c
OBJS = $(SRCS:.c=.o)
TARGET = sim_app

all: $(TARGET)

$(TARGET): $(OBJS)
$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

%.o: %.c
$(CC) $(CFLAGS) -c $< -o $@

clean:
rm -f $(OBJS) $(TARGET)

.PHONY: all clean
