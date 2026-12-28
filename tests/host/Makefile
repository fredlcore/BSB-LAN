# Host-side tests: each *_test.cpp becomes one binary, linked with the
# unmodified bus driver and the Arduino stubs. Usage: make -C tests/host test
CXXFLAGS = -std=gnu++17 -DARDUINO=100 -Wall -Werror -Istubs -I../../BSB_LAN/src
# Plain char is unsigned on every target (ARM, Xtensa, RISC-V) but signed on
# x86 hosts. BSB::_send() compares the echoed bytes, read into a char, with the
# sent bytes: with a signed char, every byte >= 0x80 would look like a collision.
CXXFLAGS += -funsigned-char

BUILD = build
DRIVER = ../../BSB_LAN/src/BSB/bsb.cpp
STUBS = stubs/fake_arduino.cpp
TESTS = $(wildcard *_test.cpp)
BINS = $(TESTS:%.cpp=$(BUILD)/%)
LIBOBJS = $(BUILD)/bsb.o $(BUILD)/fake_arduino.o

.PHONY: test clean
.SECONDARY:

test: $(BINS)
	@failed=0; for bin in $(BINS); do echo "== $$bin"; ./$$bin || failed=1; done; exit $$failed

$(BUILD)/%_test: $(BUILD)/%_test.o $(LIBOBJS)
	$(CXX) -o $@ $^

$(BUILD)/%_test.o: %_test.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/bsb.o: $(DRIVER) | $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/fake_arduino.o: $(STUBS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
