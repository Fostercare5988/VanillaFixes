#include <windows.h>
#include <intrin.h>

#include "tsc.h"

// An interval of 100 ms limits the error to about 1 ppm (4 ms per hour). Longer intervals are even more accurate.
#define MIN_CALIBRATION_MS 100

static LONGLONG ReadTSC(void) {
	// Prevent the processor from reordering RDTSC
	_mm_lfence();
	LONGLONG tsc = (LONGLONG)__rdtsc();
	_mm_lfence();
	return tsc;
}

VF_TIME_SAMPLE SampleTime(void) {
	VF_TIME_SAMPLE best = {0};
	DWORD64 bestLatency = MAXDWORD64;

	// The thread can be interrupted between reading the counters. Use the fastest attempt, where this didn't happen.
	for(int i = 0; i < 16; i++) {
		LARGE_INTEGER qpc;
		LONGLONG start = ReadTSC();
		QueryPerformanceCounter(&qpc);
		DWORD64 latency = (DWORD64)(ReadTSC() - start);

		if(latency < bestLatency) {
			bestLatency = latency;
			best.qpc = qpc.QuadPart;
			best.tsc = start + (LONGLONG)(latency / 2);
		}
	}

	return best;
}

LONGLONG CalibrateTSC(const VF_TIME_SAMPLE* pStart) {
	LARGE_INTEGER qpcFrequency;
	QueryPerformanceFrequency(&qpcFrequency);

	for(;;) {
		VF_TIME_SAMPLE now = SampleTime();
		double elapsedMs = (double)(now.qpc - pStart->qpc) * 1000.0 / (double)qpcFrequency.QuadPart;

		if(elapsedMs >= MIN_CALIBRATION_MS) {
			return (LONGLONG)((double)(now.tsc - pStart->tsc) * 1000.0 / elapsedMs + 0.5);
		}

		Sleep((DWORD)(MIN_CALIBRATION_MS - elapsedMs) + 1);
	}
}
