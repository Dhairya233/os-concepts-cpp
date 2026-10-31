CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion -O2 -Iinclude
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1

.PHONY: all test run smoke sanitize analyze check clean

all: build/os_demo build/test_all

build/os_demo: src/main.cpp include/*.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@

build/test_all: tests/test_all.cpp include/*.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_all.cpp -o $@

# Run the tests
test: build/test_all
	./build/test_all

# Run the demo program
run: build/os_demo
	./build/os_demo

# Check that every mode of the demo program runs and prints what the README claims
smoke: build/os_demo
	./build/os_demo gantt | grep -q "SRTF (preemptive SJF)"
	./build/os_demo schedule | grep -q "average waiting 6.50"
	./build/os_demo paging | grep -q "Belady's anomaly: FIFO has 9 faults with 3 frames but 10 with 4"
	./build/os_demo banker | grep -q "Safe sequence: P1 P3 P4 P0 P2"
	./build/os_demo | grep -q "DENIED, it would leave the system unsafe"
	./build/os_demo bogus 2>/dev/null; test $$? -eq 2

# Run the tests again with AddressSanitizer and UndefinedBehaviorSanitizer (catches memory and UB bugs)
sanitize: tests/test_all.cpp include/*.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SANITIZE) tests/test_all.cpp -o build/test_all_sanitized
	./build/test_all_sanitized

# Static analysis
analyze:
	cppcheck --enable=warning,style,performance,portability --std=c++17 --error-exitcode=1 \
	  --inline-suppr --suppress=missingIncludeSystem --suppress=useStlAlgorithm -Iinclude src tests

# Everything CI runs
check: test smoke sanitize analyze

clean:
	rm -rf build
