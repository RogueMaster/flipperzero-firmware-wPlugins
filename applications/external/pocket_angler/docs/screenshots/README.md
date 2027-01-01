# Screenshots

Real 128x64 frames from the host emulator, scaled 4x (nearest neighbour) so the
1-bit pixels stay sharp.

| File | Frame | Made with |
|---|---|---|
| `title.png` | title screen | `make smoke` (`emu/build/smoke.pbm`) |
| `dock.png` | the dock, GEAR tab selected | `tools/loot-ui-render.c` (`dock_gear`) |
| `gameplay.png` | a lure in the water on the snag spot | `tools/loot-ui-render.c` (`wait_snag_spot`) |
| `result.png` | a legendary trinket card | `tools/loot-ui-render.c` (`result_trinket_legendary`) |

To regenerate: build the harness, run it, and convert the PBM with any image
tool (e.g. `python3 -c "from PIL import Image; Image.open('f.pbm').convert('1').resize((512,256), Image.NEAREST).save('f.png')"`).
