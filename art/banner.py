# README banner art, generated with the Z-Image-Turbo image model (Apache 2.0) through the
# diffusers library: needs a GPU, torch, diffusers, and the model weights (--weights).
#
#   python art/banner.py --name dstar --seeds 1,2,3,4,5,6 --weights /path/to/models
#
# The look: the Flipper's orange-on-black LCD palette, dithered pixel art, the dolphin on the
# left, the title top centre, radio gear and waves on the right, a landscape at the edges.
#
# docs/banner.png = seed 2 of this prompt (--name dstar2 --seeds 2), then art/twotone.sh.
import argparse, os
import torch
from diffusers import ZImagePipeline

SCENE = (
    'A cheerful cartoon dolphin wearing a knitted vest and a bow tie sits on the left behind a wooden desk,'
    ' holding a handheld two-way walkie-talkie radio with a stubby antenna up to its mouth and talking into it.'
    ' On the desk in front of it: a small square radio hotspot gadget with a short antenna, plugged by a USB cable'
    ' into a boxy desktop computer with a monitor. On the right a tall radio antenna mast sends out curved radio'
    ' waves, and a large five-pointed star glows above it.'
    ' Big bold blocky pixel-font title text at the top centre reading "D-STAR Hotspot",'
    ' with a row of small dots and dashes under it.'
    ' A lake house with a utility pole on the far left and pine-covered hills and a lake on the far right.'
)
STYLE = (
    ' Night scene on a solid pure black background with a black sky: everything is drawn as bright orange'
    ' line art and orange dithered halftone dots on black, like a monochrome orange-on-black LCD screen.'
    ' Retro 1-bit pixel art in exactly two colours, orange and black, chunky visible pixels, crisp outlines,'
    ' large areas of black, wide panoramic banner composition, no gradients, no other colours.'
)

ap = argparse.ArgumentParser()
ap.add_argument('--name', default='dstar')
ap.add_argument('--seeds', default='1,2,3,4,5,6')
ap.add_argument('--width', type=int, default=1536)
ap.add_argument('--height', type=int, default=640)
ap.add_argument('--scene', default=SCENE)
ap.add_argument('--style', default=STYLE)
ap.add_argument('--out', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out'))
ap.add_argument('--weights', required=True, help='folder holding the Z-Image-Turbo weights')
a = ap.parse_args()

pipe = ZImagePipeline.from_pretrained(os.path.join(a.weights, 'Z-Image-Turbo'), torch_dtype=torch.bfloat16)
pipe.enable_model_cpu_offload()
os.makedirs(a.out, exist_ok=True)
for s in [int(x) for x in a.seeds.split(',')]:
    img = pipe(prompt=a.scene + a.style, height=a.height, width=a.width, num_inference_steps=9, guidance_scale=0.0,
               generator=torch.Generator('cuda').manual_seed(s)).images[0]
    p = f'{a.out}/{a.name}-s{s}.png'
    img.save(p)
    print('wrote', p, flush=True)
