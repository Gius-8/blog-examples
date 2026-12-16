"""Train the gesture classifier and convert it to an int8 TensorFlow Lite model.

Network: 7 features -> Dense(8, relu) -> Dense(4, softmax).

1. Leave-one-window-out evaluation: each window is left out in turn, the
   model is trained on the others and then asked to classify it.
2. Final model trained on all windows, converted to full int8 (input and
   output too) and to float for comparison.

Writes model/gestures_int8.tflite, model/gestures_float.tflite and
model/model.json (normalization and quantization parameters).
"""
import json
import os
from pathlib import Path

os.environ.setdefault('TF_CPP_MIN_LOG_LEVEL', '3')
os.environ.setdefault('TF_ENABLE_ONEDNN_OPTS', '0')

import numpy as np
import tensorflow as tf

from features import CLASSES, G, SELECTED, features, load

OUT = Path(__file__).resolve().parent.parent / 'model'
CROP = 180          # samples kept in each augmented copy
COPIES = 30         # augmented copies per window
NOISE_G = 0.02      # standard deviation of the added noise, in g

rng = np.random.default_rng(1)


def augment(windows, labels):
    """Each window plus COPIES copies shifted in time and with added noise."""
    X, y = [], []
    for a, label in zip(windows, labels):
        X.append(features(a))
        y.append(label)
        for _ in range(COPIES):
            start = rng.integers(0, len(a) - CROP + 1)
            b = a[start:start + CROP] + rng.normal(0, NOISE_G * G, (CROP, 3))
            X.append(features(b))
            y.append(label)
    return np.array(X, np.float32), np.array(y)


def build_model():
    return tf.keras.Sequential([
        tf.keras.Input((len(SELECTED),)),
        tf.keras.layers.Dense(8, activation='relu'),
        tf.keras.layers.Dense(len(CLASSES), activation='softmax'),
    ])


def train(X, y, seed):
    tf.keras.utils.set_random_seed(seed)
    mean, std = X.mean(0), X.std(0) + 1e-6
    model = build_model()
    model.compile(optimizer=tf.keras.optimizers.Adam(0.01),
                  loss='sparse_categorical_crossentropy', metrics=['accuracy'])
    model.fit((X - mean) / std, y, epochs=150, batch_size=32, verbose=0)
    return model, mean, std


windows, labels, numbers = load()

# 1. Leave-one-window-out evaluation
results = []
for i in range(len(labels)):
    keep = [j for j in range(len(labels)) if j != i]
    X, y = augment([windows[j] for j in keep], labels[keep])
    model, mean, std = train(X, y, seed=i)
    p = model.predict(((features(windows[i]) - mean) / std)[None].astype(np.float32), verbose=0)[0]
    results.append((int(numbers[i]), CLASSES[labels[i]], CLASSES[int(p.argmax())], float(p.max())))
    print(f'window {numbers[i]:2d} {CLASSES[labels[i]]:8s} -> {CLASSES[int(p.argmax())]:8s} {p.max():.2f}', flush=True)
correct = sum(r[1] == r[2] for r in results)
print(f'leave-one-window-out: {correct}/{len(labels)} correct')

# 2. Final model on all windows
X, y = augment(windows, labels)
model, mean, std = train(X, y, seed=100)
print('training examples', len(y), 'parameters', model.count_params())


def representative_dataset():
    for x in (X - mean) / std:
        yield [x[None].astype(np.float32)]


converter = tf.lite.TFLiteConverter.from_keras_model(model)
converter.optimizations = [tf.lite.Optimize.DEFAULT]
converter.representative_dataset = representative_dataset
converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
converter.inference_input_type = tf.int8
converter.inference_output_type = tf.int8
int8_model = converter.convert()
float_model = tf.lite.TFLiteConverter.from_keras_model(model).convert()

OUT.mkdir(exist_ok=True)
(OUT / 'gestures_int8.tflite').write_bytes(int8_model)
(OUT / 'gestures_float.tflite').write_bytes(float_model)
print(f'tflite size: int8 {len(int8_model)} B, float {len(float_model)} B')

# Float and int8 compared on the original windows
interpreter = tf.lite.Interpreter(model_content=int8_model)
interpreter.allocate_tensors()
inp, out = interpreter.get_input_details()[0], interpreter.get_output_details()[0]
in_scale, in_zero = inp['quantization']
out_scale, out_zero = out['quantization']
agree = 0
for a, label, n in zip(windows, labels, numbers):
    x = (features(a) - mean) / std
    pf = model.predict(x[None].astype(np.float32), verbose=0)[0]
    q = np.clip(np.round(x / in_scale + in_zero), -128, 127).astype(np.int8)
    interpreter.set_tensor(inp['index'], q[None])
    interpreter.invoke()
    pq = (interpreter.get_tensor(out['index'])[0].astype(np.float32) - out_zero) * out_scale
    agree += pf.argmax() == pq.argmax()
    print(f'  {n:2d} {CLASSES[label]:8s} float {CLASSES[pf.argmax()]:8s} {pf.max():.3f}'
          f'  int8 {CLASSES[pq.argmax()]:8s} {pq.max():.3f}')
print(f'int8 and float agree on {agree}/{len(labels)}')

json.dump({'mean': mean.tolist(), 'std': std.tolist(),
           'input_scale': float(in_scale), 'input_zero_point': int(in_zero),
           'output_scale': float(out_scale), 'output_zero_point': int(out_zero),
           'features': SELECTED, 'classes': CLASSES,
           'leave_one_window_out': results},
          open(OUT / 'model.json', 'w'), indent=1)
