# Jacket SDK: build the examples with clang and NVIDIA's headers (CUDA_PATH: tools/get-toolkit.sh), each linked against
# stubs made from its own imports and the SDK's forwarder (forward/). Running them needs Jacket and an NVIDIA eGPU.
#   make                 everything into out/
#   make LLVM=/path/bin  another LLVM (the .cu example needs clang with CUDA support; Apple's clang has none)
LLVM ?= /opt/homebrew/opt/llvm/bin
OUT  ?= out
# .cu: bin/jacket-cc, GPU code for each card generation packed in one; machine code too when JACKET_LXRUN and
# JACKET_ROOT name Jacket's lxrun and its Linux root, else PTX only. Linking: forward/link.sh, stubs for the names each program imports, and the SDK's
# lib/libjacket-forward.dylib (the one forwarder per process).
export LLVM CUDA_PATH
ifneq ($(MAKECMDGOALS),clean)
ifeq ($(wildcard $(CUDA_PATH)/include/cuda.h),)
$(error set CUDA_PATH to NVIDIA's toolkit: tools/get-toolkit.sh FOLDER downloads it from NVIDIA)
endif
endif
FWD = -Llib -ljacket-forward -Wl,-rpath,"/Library/Application Support/Jacket/runtime" -Wl,-rpath,$(CURDIR)/lib

.PHONY: all clean
all: $(OUT)/driver_add $(OUT)/call_cost $(OUT)/memory_reuse $(OUT)/runtime_add $(OUT)/host_callback $(OUT)/graphs $(OUT)/full_card $(OUT)/calls

$(OUT)/%.o: examples/%.c
	@mkdir -p $(OUT)
	clang -O2 -Wall -isystem "$(CUDA_PATH)/include" -c $< -o $@

# the Driver API examples' stubs: the names they import, from NVIDIA's libcuda
$(OUT)/%-fwd.o: $(OUT)/%.o forward/* Makefile
	bash forward/link.sh $@ '^cu' libcuda.so.1 $<

$(OUT)/driver_add $(OUT)/call_cost $(OUT)/memory_reuse: $(OUT)/%: $(OUT)/%.o $(OUT)/%-fwd.o
	clang $^ -o $@ $(FWD)

$(OUT)/runtime_add.o: examples/runtime_add.cu bin/jacket-cc
	@mkdir -p $(OUT)
	bin/jacket-cc -O2 -c $< -o $@

# the Runtime API and the compiler's hooks (__cudaRegisterFatBinary, ...) both come from NVIDIA's libcudart
$(OUT)/runtime_add-fwd.o: $(OUT)/runtime_add.o forward/* Makefile
	bash forward/link.sh $@ '^_*cuda' libcudart.so.13 $<

$(OUT)/runtime_add: $(OUT)/runtime_add.o $(OUT)/runtime_add-fwd.o
	"$(LLVM)/clang++" $^ -o $@ $(FWD)

$(OUT)/host_callback.o: examples/host_callback.cu bin/jacket-cc
	@mkdir -p $(OUT)
	bin/jacket-cc -O2 -c $< -o $@

$(OUT)/host_callback-fwd.o: $(OUT)/host_callback.o forward/* Makefile
	bash forward/link.sh $@ '^_*cuda' libcudart.so.13 $<

$(OUT)/host_callback: $(OUT)/host_callback.o $(OUT)/host_callback-fwd.o
	"$(LLVM)/clang++" $^ -o $@ $(FWD)

# tests Jacket's own release tests run too
$(OUT)/full_card: tests/full_card/full_card.cu bin/jacket-cc
	@mkdir -p $(OUT)
	bin/nvcc -O2 $< -o $@
$(OUT)/graphs: tests/graphs/graphs.cu bin/jacket-cc
	@mkdir -p $(OUT)
	bin/nvcc -O2 $< -o $@
$(OUT)/calls: tests/calls/calls.cu bin/jacket-cc
	@mkdir -p $(OUT)
	bin/nvcc -O2 $< -o $@

clean:
	rm -rf $(OUT) lib
