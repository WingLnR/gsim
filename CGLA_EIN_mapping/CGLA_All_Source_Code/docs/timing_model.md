# Timing Model

The architectural simulator counts one logical cycle per issued 64-bit program word.

- RC phase: the selected eight source values are sampled from the preceding PE row and written into the eight RC output registers on the active edge. They are available to the destination PE row during the following logical cycle.
- PE phase: S1/S2 are sampled from that row's RC output registers. The ALU result is registered into D1 on the active edge.
- LW: Port-A BRAM read is synchronous. The address is presented during the PE phase and the BRAM read register changes after the active edge. D2 directly selects this BRAM read register, so the following RC phase observes the loaded word.
- SW: Port-A BRAM write occurs on the PE phase edge with S1 as write data. D1 performs NOP/pass-through and D2 passes S2.
- Instruction memory is synchronous in RTL. CGLA_Instruction_Dispatch prefetches words and separates memory fetch latency from the architectural phase order. The PEA only reacts to issue_valid/issue_phase.
- External Port-B BRAM access is disabled during EXEC; status reads remain available.

The C simulator models the visible architectural edge semantics: each program word updates only its addressed RC or PE row, and all updates for a logical edge use old source state before committing new state.
