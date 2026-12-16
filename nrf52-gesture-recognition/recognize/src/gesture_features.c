#include "gesture_features.h"
#include <math.h>

#define G 9.80665f

void compute_features(const float (*a)[3], int n, float f[NUM_FEATURES])
{
	float sum[4] = { 0 }, squares[4] = { 0 };
	float min_m = INFINITY, max_m = -INFINITY, change = 0.0f, prev_m = 0.0f;

	for (int i = 0; i < n; i++) {
		float s[4];

		for (int k = 0; k < 3; k++) {
			s[k] = a[i][k] / G;
		}
		s[3] = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);

		for (int k = 0; k < 4; k++) {
			sum[k] += s[k];
			squares[k] += s[k] * s[k];
		}
		min_m = fminf(min_m, s[3]);
		max_m = fmaxf(max_m, s[3]);
		if (i > 0) {
			change += fabsf(s[3] - prev_m);
		}
		prev_m = s[3];
	}

	/* Population standard deviation, like numpy.std */
	for (int k = 0; k < 4; k++) {
		float mean = sum[k] / n;
		float variance = squares[k] / n - mean * mean;

		f[k] = sqrtf(fmaxf(variance, 0.0f));
	}
	f[4] = min_m;
	f[5] = max_m;
	f[6] = change / (n - 1);
}
