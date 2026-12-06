/* Forward pass of the 1D-CNN, layer by layer, the same way Keras computes it.
 *
 * Weight layouts (as Keras stores them):
 *   Conv1D kernel: [kernel position][input channel][filter]
 *   Dense kernel:  [input][output]
 *
 * Cost of one prediction is about 4,000 multiply-adds, so it takes well
 * under 1 ms even at 16 MHz. Buffers are static, about 1 KB of RAM.
 */
#include <math.h>
#include "model.h"

static float c1_out[C1_LOUT][C1_N];
static float p1_out[P1_LOUT][C1_N];
static float c2_out[C2_LOUT][C2_N];
static float gap_out[C2_N];
static float d1_out[D1_N];

/* y[t][o] = b[o] + sum over k, i of x[t + k - pad][i] * w[k][i][o]
 * Positions outside the input count as zero ("same" padding). */
static void conv1d(int l_in, int c_in, const float *x,
                   int k_size, int n_out, int pad, int l_out,
                   const float *w, const float *b, int relu, float *y)
{
    for (int t = 0; t < l_out; t++) {
        for (int o = 0; o < n_out; o++) {
            float acc = b[o];
            for (int k = 0; k < k_size; k++) {
                int src = t + k - pad;
                if (src < 0 || src >= l_in) {
                    continue;
                }
                for (int i = 0; i < c_in; i++) {
                    acc += x[src * c_in + i] * w[(k * c_in + i) * n_out + o];
                }
            }
            y[t * n_out + o] = (relu && acc < 0.0f) ? 0.0f : acc;
        }
    }
}

static void dense(int n_in, const float *x, int n_out,
                  const float *w, const float *b, int relu, float *y)
{
    for (int o = 0; o < n_out; o++) {
        float acc = b[o];
        for (int i = 0; i < n_in; i++) {
            acc += x[i] * w[i * n_out + o];
        }
        y[o] = (relu && acc < 0.0f) ? 0.0f : acc;
    }
}

void model_scale(float in[MODEL_T][MODEL_F])
{
    for (int t = 0; t < MODEL_T; t++) {
        for (int f = 0; f < MODEL_F; f++) {
            in[t][f] = (in[t][f] - FEATURE_MEAN[f]) / FEATURE_STD[f];
        }
    }
}

int model_predict(const float in[MODEL_T][MODEL_F], float probs[D2_N])
{
    /* 1. Conv1D: finds short patterns across the hours */
    conv1d(MODEL_T, MODEL_F, &in[0][0], C1_K, C1_N, C1_PAD, C1_LOUT,
           C1_W, C1_B, C1_RELU, &c1_out[0][0]);

    /* 2. MaxPool: keep the strongest response in each group of time steps */
    for (int t = 0; t < P1_LOUT; t++) {
        for (int c = 0; c < C1_N; c++) {
            float m = c1_out[t * P1_STRIDE][c];
            for (int j = 1; j < P1_SIZE; j++) {
                float v = c1_out[t * P1_STRIDE + j][c];
                if (v > m) {
                    m = v;
                }
            }
            p1_out[t][c] = m;
        }
    }

    /* 3. Conv1D: patterns of patterns, over a longer span */
    conv1d(P1_LOUT, C1_N, &p1_out[0][0], C2_K, C2_N, C2_PAD, C2_LOUT,
           C2_W, C2_B, C2_RELU, &c2_out[0][0]);

    /* 4. Global average pooling: one number per filter for the whole window */
    for (int c = 0; c < C2_N; c++) {
        float s = 0.0f;
        for (int t = 0; t < C2_LOUT; t++) {
            s += c2_out[t][c];
        }
        gap_out[c] = s / (float)C2_LOUT;
    }

    /* 5. Dense hidden layer, then the 3-class output layer */
    dense(C2_N, gap_out, D1_N, D1_W, D1_B, D1_RELU, d1_out);
    dense(D1_N, d1_out, D2_N, D2_W, D2_B, 0, probs);

    /* 6. Softmax: scores -> probabilities that add up to 1.
     * Subtracting the max first keeps expf from overflowing. */
    float mx = probs[0];
    for (int c = 1; c < D2_N; c++) {
        if (probs[c] > mx) {
            mx = probs[c];
        }
    }
    float sum = 0.0f;
    for (int c = 0; c < D2_N; c++) {
        probs[c] = expf(probs[c] - mx);
        sum += probs[c];
    }
    int best = 0;
    for (int c = 0; c < D2_N; c++) {
        probs[c] /= sum;
        if (probs[c] > probs[best]) {
            best = c;
        }
    }
    return best;
}

float model_selftest(void)
{
    float worst = 0.0f;
    float p[D2_N];
    for (int n = 0; n < MODEL_N_TESTS; n++) {
        const float (*x)[MODEL_F] =
            (const float (*)[MODEL_F])&MODEL_TEST_IN[n * MODEL_T * MODEL_F];
        model_predict(x, p);
        for (int c = 0; c < D2_N; c++) {
            float d = fabsf(p[c] - MODEL_TEST_OUT[n * D2_N + c]);
            if (d > worst) {
                worst = d;
            }
        }
    }
    return worst;
}

const char *model_class_name(int c)
{
    switch (c) {
    case CLASS_STABLE:   return "Stable";
    case CLASS_RAIN:     return "Rain/Storm";
    case CLASS_CLEARING: return "Clearing";
    default:             return "?";
    }
}
