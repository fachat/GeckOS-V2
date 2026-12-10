
FILES=testcon

XA=xa -I../include -I../apps

all: $(FILES)

.PHONY: test
test:
	$(MAKE) -C kernel/buffers test
	$(MAKE) -C kernel/channels test
	$(MAKE) -C kernel/chanstreams test
	$(MAKE) -C kernel/streams test
	$(MAKE) -C kernel/usercopy test
	$(MAKE) -C lib6502/mem test
	
$(FILES): %: %.a65 ../apps/common.a65
	$(XA) -I../include -R -LLIB6502 $@.a65 -o $@

clean:
	rm -f $(FILES)

