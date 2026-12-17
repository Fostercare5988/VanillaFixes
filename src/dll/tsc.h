#pragma once

#include <windows.h>

// Values of the performance counter and the processor's timestamp counter at the same point in time
typedef struct {
	LONGLONG qpc;
	LONGLONG tsc;
} VF_TIME_SAMPLE, *PVF_TIME_SAMPLE;

// Sample both counters
VF_TIME_SAMPLE SampleTime(void);

// Determine the TSC frequency from the time that has passed since a previous sample. If this wasn't long enough ago for an
// accurate result, the function waits for the remaining time. Returns 0 if the counter doesn't run at a constant speed.
LONGLONG CalibrateTSC(const VF_TIME_SAMPLE* pStart);
