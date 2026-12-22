CC ?= gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
BUILD = build
H1DIR = Embedded_Software/H1

RTL = rtl/CGLA_ALU.v rtl/CGLA_Local_Data_Memory.v rtl/CGLA_LSU.v rtl/CGLA_PE.v \
      rtl/CGLA_Row_Connection.v rtl/CGLA_PE_Row.v rtl/CGLA_PEA.v \
      rtl/CGLA_Instruction_Memory.v rtl/CGLA_Instruction_Dispatch.v \
      rtl/CGLA_Arbiter.v rtl/CGLA_FSM_CTRL.v rtl/CGLA_Core.v \
      rtl/CGLA_AXI4_Lite_Wrapper.v

.PHONY: all armsil vivadosil checkrule armzynq-build armzynq rtl_sim ein test clean

all: test

$(BUILD):
	mkdir -p $(BUILD)

# Demo_CGRA-style C architecture simulator.
armsil:
	cd $(H1DIR) && ./ARMSIL.sh

# Demo_CGRA-style compiler/image generator for RTL simulation.
vivadosil:
	cd $(H1DIR) && ./VIVADOSIL.sh

checkrule:
	cd $(H1DIR) && ./CHECKRULE.sh

# Build ARMZYNQ executable without touching hardware.
armzynq-build:
	cd $(H1DIR) && CGLA_RUN_HW=0 ./ARMZYNQ.sh

# Execute on hardware. Configure CGLA_UIO_DEV as needed, e.g. /dev/uio1.
armzynq:
	cd $(H1DIR) && CGLA_RUN_HW=1 ./ARMZYNQ.sh

# VIVADOSIL first creates the exact hex images consumed by the testbench.
rtl_sim: vivadosil $(BUILD)
	@if command -v iverilog >/dev/null 2>&1; then \
		iverilog -g2001 -I. -o $(BUILD)/tb_core $(RTL) tb/TB_CGLA_Core.v && \
		vvp $(BUILD)/tb_core; \
	else \
		echo "iverilog not installed; VIVADOSIL images were generated, RTL simulation skipped."; \
	fi

# EIN của g-sim: ARMSIL + RTL, D lấy từ Embedded_Software/EIN/dla
ein:
	cd Embedded_Software/EIN && for n in 5 10 18; do sh ARMSIL.sh dla/TFIM_N$$n.txt && sh RTL_SIM.sh dla/TFIM_N$$n.txt || exit 1; done

test: checkrule armsil vivadosil armzynq-build rtl_sim
	@echo "CGLA Demo-style software flow checks complete"

clean:
	rm -rf $(BUILD)/*
	rm -f $(H1DIR)/main
	rm -f $(H1DIR)/Instruction_File.hex
	rm -f $(H1DIR)/Instruction_Raw.hex
	rm -f $(H1DIR)/Data_File.hex
	rm -f $(H1DIR)/Mapping_File.txt
	rm -f $(H1DIR)/ARMSIL_Trace.txt
	rm -f $(H1DIR)/common2.vh
