DEBUG_FLAGS	 = -g3 -ggdb

CFLAGS = -O0 \
		$(DEBUG_FLAGS) \
		-std=gnu99 \
		-Wall -pedantic -Wextra -Wshadow

LDLIBS = -lm

all: pframe_intervals test_datapoints test_expocurve test_signextension test_parser_eof test_gyroscale test_imu test_imu_state

# pframe_intervals is a design tool with no assertions, so it is not run here
check: test_datapoints test_expocurve test_signextension test_parser_eof test_gyroscale test_imu test_imu_state
	./test_datapoints
	./test_expocurve
	./test_signextension
	./test_parser_eof
	./test_gyroscale
	./test_imu
	./test_imu_state

clean:
	rm -f pframe_intervals test_datapoints test_expocurve test_signextension test_parser_eof test_gyroscale test_imu test_imu_state

pframe_intervals: pframe_intervals.c

# Each test lists the header it includes, so a header change rebuilds it.
# Only the .c prerequisites are passed to the compiler.
LINK_C = $(LINK.c) $(filter %.c,$^) $(LDLIBS) -o $@

test_datapoints: test_datapoints.c ../src/datapoints.c ../src/datapoints.h
	$(LINK_C)

test_expocurve: test_expocurve.c ../src/expo.c ../src/expo.h
	$(LINK_C)

test_signextension: test_signextension.c ../src/tools.c ../src/tools.h
	$(LINK_C)

# The parser test links the real parsing stack, not copies of it.
PARSER_C = ../src/parser.c ../src/stream.c ../src/decoders.c ../src/blackbox_fielddefs.c \
	../src/tools.c ../src/platform.c ../src/units.c ../src/semver.c ../src/utils.c

test_parser_eof: test_parser_eof.c $(PARSER_C) ../src/parser.h ../src/stream.h ../src/decoders.h
	$(LINK_C)

test_gyroscale: test_gyroscale.c $(PARSER_C) ../src/parser.h
	$(LINK_C)

test_imu: test_imu.c ../src/imu.c ../src/imu.h
	$(LINK_C)

test_imu_state: test_imu_state.c ../src/imu.c ../src/imu.h
	$(LINK_C)
