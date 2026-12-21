# Pruebas de escritorio (sin ESP-IDF). Uso: make test
CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror
ROOT    := ../..
INCLUDES := -I$(ROOT)/components/axt_falldet/include \
            -I$(ROOT)/components/axt_voice/include \
            -I$(ROOT)/components/axt_ble/include

BINS := test_falldet test_voice test_voice_gate test_ble_proto

all: $(BINS)

test_falldet: test_falldet.c $(ROOT)/components/axt_falldet/axt_falldet.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_voice: test_voice.c $(ROOT)/components/axt_voice/axt_mfcc.c $(ROOT)/components/axt_voice/axt_model.c $(ROOT)/components/axt_voice/axt_vote.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_voice_gate: test_voice_gate.c $(ROOT)/components/axt_voice/axt_voice_gate.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_ble_proto: test_ble_proto.c $(ROOT)/components/axt_ble/axt_ble_proto.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test: all
	@for t in $(BINS); do echo "== $$t"; ./$$t || exit 1; done
	@echo "Todas las pruebas host pasaron."

clean:
	rm -f $(BINS)
