# Narration for the video with Kokoro (hexgrad/Kokoro-82M via kokoro-onnx, Apache 2.0), run
# locally. Needs a Python with kokoro-onnx and numpy, and the model files in $KOKORO_MODELS
# (kokoro-v1.0.onnx, voices-v1.0.bin):
#   KOKORO_MODELS=~/kokoro-models python art/video/narration.py [voice]
# Writes art/video/build/vo-<id>.wav and build/durations.json.
import json, os, sys, wave
import numpy as np
from kokoro_onnx import Kokoro

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.expanduser(os.environ.get('KOKORO_MODELS', '~/kokoro-models'))
VOICE = sys.argv[1] if len(sys.argv) > 1 else 'af_heart'
out = os.path.join(HERE, 'build'); os.makedirs(out, exist_ok=True)
k = Kokoro(os.path.join(MODELS, 'kokoro-v1.0.onnx'), os.path.join(MODELS, 'voices-v1.0.bin'))
durs = {}
for line in json.load(open(os.path.join(HERE, 'script.json'))):
    audio, sr = k.create(line['say'], voice=VOICE, speed=1.0, lang='en-us')
    pcm = (np.clip(audio, -1, 1) * 32767).astype(np.int16)
    with wave.open(os.path.join(out, f"vo-{line['id']}.wav"), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(pcm.tobytes())
    durs[line['id']] = round(len(pcm) / sr, 3)
    print(f"{line['id']:8s} {durs[line['id']]:5.2f}s", flush=True)
json.dump(durs, open(os.path.join(out, 'durations.json'), 'w'), indent=1)
print('total', round(sum(durs.values()), 2))
