# v1.4.1
- Fixed missing letters (accents and Cyrillic) in Español, Português and Русский: the mod now ships its own font
- Popups and notifications also use the new font in those languages
- Remove background rewritten: a built-in AI model (U²-Net) finds the real subject, so hair, fingers, clothes and thin parts stay and only the background is removed. Works on photos, anime, drawings, logos and pixel art (plain backgrounds get a precise cut)
- Android: picked images are detected by content, cancelled picker no longer shows an error
# v1.4.0
- Multi-layer, brush (with scroll/`[`/`]` resize and stretch-accurate coordinates), background removal on a separate thread with a topmost progress notice
- Finger/mouse drag, pinch and mouse-wheel zoom (Edit Mode)
- Configurable image size limit (default 1600px)
- Every action is a rebindable keybind (including Pick Image, Crop, Brush tools, Layer Up/Down, Floating Ball, Language); size keys are now `[` and `]`
- 5 languages (English default, Indonesia, Español, Português, Русский) selectable directly in the Info tab or mod settings
- Image is kept on the topmost layer automatically; Hide in level / Hide in creator toggles
# v1.3.2
- Fixed background removal never running (pixel format bug)
# v1.3.1
- Subject detection for background removal
# v1.3.0
- Tabbed menu, floating ball, K keybind
