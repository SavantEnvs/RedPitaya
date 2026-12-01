// Link stub for the one librp (FPGA) entry point api-arb references: rp_ARBLoadToFPGA, which
// pushes a waveform into the generator's FPGA buffer. No harness calls it; aborts if reached.
#include <cstdlib>
#include "rp.h"
int rp_GenArbWaveform(rp_channel_t, float*, int) { abort(); }
