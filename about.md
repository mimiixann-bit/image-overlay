# Image Overlay
By **mimiixann**.

Show images on top of Geometry Dash (menus, levels, pause) until you turn them off.
The image is always on the topmost layer and stays when you change scenes.

## Features
- **Layers:** many images at once, each with its own settings. Reorder them in the *Display* tab.
- **Video overlays:** add MP4, MOV, or M4V videos of at least one second; videos loop and have no duration cap. Audio is not played. Video background removal is not supported.
- **Remove background:** detects the subject (person/character) and removes the rest. Choose Fast, Balanced, or Very accurate (slower, with extra detail analysis). Runs in the background with a "Processing..." notice.
- **Brush:** paint to erase or restore parts of the background by hand.
- **Crop** (with a warning), **ratio swap** (16:9 and 9:16), flip, rotate, opacity.
- **Gestures:** in Edit Mode drag with a finger or mouse, pinch or use the mouse wheel to resize, two fingers to rotate.
- **Hide in level / Hide in creator**, each on or off.
- **Image/video size limit:** large images and video frames are resized to 1600px to save memory.
- **Theme palettes:** apply one of seven coordinated color styles, including Sakura with falling petals, then fine-tune colors, shape and effects.
- **Custom backdrops:** select up to 15 PNG or JPEG images at once, with one image placed in each decorative Geometry Dash background tile. The main menu has its own collection; gameplay and the editor share another. The original background remains visible.
- **Languages:** English (default), Indonesia, Español, Português, Русский.

## Opening the menu
- **PC:** press **K** (change it in the mod settings) or click the logo in the main menu.
- **Phone:** tap the **floating ball**; drag it anywhere.

## Keybinds
Every action can be rebound in the mod settings. Defaults:

| Action | Key |
|---|---|
| Open menu | K |
| Pick image | (unbound) |
| Show/hide image | O |
| Remove background | B |
| Hide in level / creator | Y / U |
| Toggle floating ball | (unbound) |
| Switch language | (unbound) |
| Edit mode | F8 |
| Brush mode | N |
| Brush erase / restore / clear | (unbound) |
| Crop menu / reset crop | (unbound) |
| Next / previous layer | X / Z |
| Add / delete layer | Insert / Delete |
| Layer up / down | (unbound) |
| Move | Arrow keys |
| Size up / down | ] / [ |
| Rotate | Q / E |
| Opacity | PageUp / PageDown |
| Flip H / V | H / V |
| Change ratio | T |
| Reset | R |
| Background transparency | , / . |

Hold **Shift** for finer steps. Move and size keys work while the menu or Edit Mode is open; `[` / `]` and the mouse wheel also resize the brush in Brush Mode.

## Menu font
The menu uses its own text rendering. In the mod settings you can choose **Carlito** (similar to Corbel) or **Narrow** (similar to Arial Narrow).
Want a different font? Copy any `.ttf` file into this mod's save folder and name it `font.ttf`.

## Credits
- Fonts: Carlito (tyPoland, SIL OFL 1.1) and Liberation Sans Narrow (Red Hat / Google, SIL OFL 1.1). Licenses are in `resources/fonts`.
- Text rasterizer: stb_truetype by Sean Barrett (public domain).
- Background removal model: U²-Net / U²-Netp by Xuebin Qin et al. (Apache License 2.0), converted from the rembg release.
- Video decoding: FFmpeg 9.1 (LGPL 2.1 or later); license included in `resources/licenses`.
