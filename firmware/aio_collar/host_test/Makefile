# PC tests for the AIO collar firmware: the one-or-two-battery logic (sim), the status LED scheme (led_test) and
# the buzzer, motor and shock stage (collar_test).
# Run with: make -C firmware/aio_collar/host_test
CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall
MOD := ../src/modules
VAR := ../variants/esp32s3/aio_collar

all: sim led_test collar_test
	./sim
	./led_test
	./collar_test

sim: sim.cpp $(MOD)/CollarBattery.cpp $(MOD)/CollarBattery.h $(VAR)/variant.h
	$(CXX) $(CXXFLAGS) -I mock -I $(VAR) -I $(MOD) sim.cpp $(MOD)/CollarBattery.cpp -o $@

led_test: led_test.cpp $(MOD)/CollarLedPattern.cpp $(MOD)/CollarLedPattern.h
	$(CXX) $(CXXFLAGS) -I $(MOD) led_test.cpp $(MOD)/CollarLedPattern.cpp -o $@

collar_test: collar_test.cpp $(MOD)/CollarModule.cpp $(MOD)/CollarModule.h $(MOD)/CollarBattery.cpp $(VAR)/variant.h
	$(CXX) $(CXXFLAGS) -I mock -I $(VAR) -I $(MOD) collar_test.cpp $(MOD)/CollarModule.cpp $(MOD)/CollarBattery.cpp -o $@

clean:
	rm -f sim led_test collar_test

.PHONY: all clean
