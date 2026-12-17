#include <windows.h>
#include <intrin.h>

#include "tsc.h"

// An interval of 100 ms limits the error to about 1 ppm (4 ms per hour). Longer intervals are even more accurate.
#define MIN_CALIBRATION_MS 100

// Length of the second part of the interval, which is compared with the first part
#define MIN_CHECK_MS 5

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

static double GetElapsedMs(const VF_TIME_SAMPLE* pStart, const VF_TIME_SAMPLE* pEnd) {
	LARGE_INTEGER qpcFrequency;
	QueryPerformanceFrequency(&qpcFrequency);
	return (double)(pEnd->qpc - pStart->qpc) * 1000.0 / (double)qpcFrequency.QuadPart;
}

static double GetTicksPerSecond(const VF_TIME_SAMPLE* pStart, const VF_TIME_SAMPLE* pEnd) {
	return (double)(pEnd->tsc - pStart->tsc) * 1000.0 / GetElapsedMs(pStart, pEnd);
}

// Wait until enough time has passed since a sample was taken, and take another one
static VF_TIME_SAMPLE SampleAfter(const VF_TIME_SAMPLE* pStart, double milliseconds) {
	VF_TIME_SAMPLE now = SampleTime();
	while(GetElapsedMs(pStart, &now) < milliseconds) {
		Sleep(1);
		now = SampleTime();
	}
	return now;
}

LONGLONG CalibrateTSC(const VF_TIME_SAMPLE* pStart) {
	VF_TIME_SAMPLE start = *pStart;

	for(int attempt = 0; attempt < 3; attempt++) {
		VF_TIME_SAMPLE middle = SampleAfter(&start, MIN_CALIBRATION_MS / 2);
		VF_TIME_SAMPLE end = SampleAfter(&middle, max(MIN_CALIBRATION_MS - GetElapsedMs(&start, &middle), MIN_CHECK_MS));

		// Both parts have the same frequency, unless the counter has jumped or doesn't run at a constant speed
		double first = GetTicksPerSecond(&start, &middle);
		double second = GetTicksPerSecond(&middle, &end);
		if(second > first * 0.99 && second < first * 1.01) {
			return (LONGLONG)(GetTicksPerSecond(&start, &end) + 0.5);
		}

		start = end;
	}

	return 0;
}
