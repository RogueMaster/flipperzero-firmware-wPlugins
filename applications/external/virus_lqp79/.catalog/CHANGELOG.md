v2.0:
Native rewrite: the Arduboy compatibility layer is gone, the game now draws straight into the Flipper framebuffer. Full speed (60 FPS instead of 30), consistent picture in menus and in game, working pause, restored intro screen, fixed camera drift, fixed random generator, sound follows a single setting. Bullets are drawn as a laser bolt instead of a single dot. A 2x2 dot moving 2-3 pixels per frame never lights the same pixel twice in a row, and the Flipper LCD is too slow to show it - on faster displays the same build looked fine. The bolt stretches back over one frame of travel, so every pixel of the overlap stays lit for two frames. Length is BULLET_TRAIL in game/bullet.h: 3 dots by default, raise it for an even longer beam, set it to 1 for the bare Arduboy dot.

v1.2:
Key remap

v1.1:
Render fix

v1.0:
app release
