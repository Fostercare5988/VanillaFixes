#pragma once

#include <windows.h>

// Values of the performance counter and the processor's timestamp counter at the same point in time
typedef struct {
	LONGLONG qpc;
	LONGLONG tsc;
} VF_TIME_SAMPLE, *PVF_TIME_SAMPLE;

// Sample both counters
VF_TIME_SAMPLE SampleTime(void);

// Determine the TSC frequency from the time that has passed since a previous sample.
// Returns immediately if this was long enough ago for an accurate result, otherwise waits for the remaining time.
LONGLONG CalibrateTSC(const VF_TIME_SAMPLE* pStart);
