/* The trained 1D-CNN, run in plain C with float maths.
 * Weights come from model_weights.h, made by export_model.py.
 *
 * Input:  12 hours x 2 features (temperature, humidity), oldest hour first.
 *         weather_model_input() gives real units; model_scale() normalises.
 * Output: probability of each class, and the index of the most likely one.
 */
#ifndef MODEL_H
#define MODEL_H

#include "model_weights.h"

#define CLASS_STABLE    0
#define CLASS_RAIN      1
#define CLASS_CLEARING  2

/* x = (x - FEATURE_MEAN) / FEATURE_STD, with the training values stored in
 * model_weights.h. Call this on real-unit inputs before model_predict. */
void model_scale(float in[MODEL_T][MODEL_F]);

/* Runs the network once on normalised inputs. Returns the class with the highest probability. */
int model_predict(const float in[MODEL_T][MODEL_F], float probs[D2_N]);

/* Runs the test windows stored in model_weights.h and returns the largest
 * difference between our probabilities and the ones Keras gave.
 * Anything below about 1e-5 means the C code matches the trained model. */
float model_selftest(void);

const char *model_class_name(int c);

#endif
