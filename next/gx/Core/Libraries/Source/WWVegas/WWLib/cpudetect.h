// Nothing of this is left. The header stays until the last file that includes it lets it go (agents/foundation/for-r2.txt).
#pragma once
// What it answered last: any computer of today.
struct CPUDetectClass
{
	enum { MANUFACTURER_AMD, MANUFACTURER_INTEL, AMD_PROCESSOR_ATHLON_025 = 0, INTEL_PROCESSOR_PENTIUM_III_MODEL_7 = 0, INTEL_PROCESSOR_PENTIUM4 };
	static int Get_Processor_Manufacturer() { return MANUFACTURER_INTEL; }
	static int Get_AMD_Processor() { return 0; }
	static int Get_Intel_Processor() { return INTEL_PROCESSOR_PENTIUM4; }
	static int Get_Processor_Speed() { return 2000; }
	static unsigned Get_Total_Physical_Memory() { return 1024 * 1024 * 1024; }
};
