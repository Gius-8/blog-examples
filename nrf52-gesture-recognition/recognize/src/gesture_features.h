#ifndef GESTURE_FEATURES_H
#define GESTURE_FEATURES_H

#ifdef __cplusplus
extern "C" {
#endif

#define NUM_FEATURES 7

/*
 * a: n samples of x, y, z in m/s². Writes to f[] the standard deviations of
 * x, y, z and of the magnitude, the minimum and maximum of the magnitude and
 * the mean change of the magnitude between consecutive samples, all in g.
 * Same order as SELECTED in training/features.py.
 */
void compute_features(const float (*a)[3], int n, float f[NUM_FEATURES]);

#ifdef __cplusplus
}
#endif

#endif
