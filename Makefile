CC=gcc
CFLAGS=-Wall -Wextra -pthread -g
LDFLAGS=-lssl -lcrypto -lpthread

all: server client

server: ./src/server.c
	$(CC) $(CFLAGS) -o server ./src/server.c $(LDFLAGS)

client: ./src/client.c
	$(CC) $(CFLAGS) -o client ./src/client.c

clean:
	rm -f server client /tmp/fiforichiesta /tmp/fiforisposta*
	@echo "Pulizia completata"

test: all
	@echo "Avvio test automatico..."
	@bash test.sh

.PHONY: all clean test
