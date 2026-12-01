# Scene timing for the promo, from the narration lengths (build/durations.json, written by
# narration.py). One source of truth for the page (build/timeline.js) and the audio mix
# (build/timeline.json). Change the wording, rerun narration.py, and everything re-times.
import json, os

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, 'build')

# id, narration starts this long into the scene, minimum scene length (the visuals need it)
SCENES = [
    ('hook',    0.6, 4.2),
    ('inside',  0.3, 8.2),
    ('minute',  0.3, 2.8),
    ('freq',    0.3, 3.8),
    ('keyup',   0.3, 10.8),
    ('test',    0.3, 7.0),
    ('connect', 0.3, 11.4),
    ('talk',    0.3, 12.5),
    ('end',     0.5, 6.5),
]
TAIL = 0.7  # quiet after each line before the next scene

def build():
    durs = json.load(open(os.path.join(BUILD, 'durations.json')))
    script = {s['id']: s for s in json.load(open(os.path.join(HERE, 'script.json')))}
    t, scenes = 0.0, []
    for sid, lead, min_len in SCENES:
        vo = durs[sid]
        length = round(max(min_len, lead + vo + TAIL), 3)
        scenes.append({'id': sid, 'start': round(t, 3), 'end': round(t + length, 3),
                       'vo_start': round(t + lead, 3), 'vo_end': round(t + lead + vo, 3),
                       'caption': script[sid]['caption']})
        t += length
    tl = {'fps': 30, 'width': 1920, 'height': 1080, 'duration': round(t, 3), 'scenes': scenes}
    json.dump(tl, open(os.path.join(BUILD, 'timeline.json'), 'w'), indent=1, ensure_ascii=False)
    with open(os.path.join(BUILD, 'timeline.js'), 'w') as f:
        f.write('window.TL = ' + json.dumps(tl, ensure_ascii=False) + ';\n')
    return tl

if __name__ == '__main__':
    tl = build()
    for s in tl['scenes']:
        print(f"{s['id']:8s} {s['start']:6.2f} - {s['end']:6.2f}  vo {s['vo_start']:6.2f} - {s['vo_end']:6.2f}")
    print('total', tl['duration'])
