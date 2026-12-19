# Unreleased
- Added looping video overlays (MP4/MOV/M4V) with no duration cap and a one-second minimum.
- Added Fast, Balanced, and Very accurate background-removal quality modes.
- Added seven one-click color palettes with discreet names, color previews, and a spectrum accent in the menu header.
- Added palette labels in all supported languages while keeping custom RGB and hex color controls.
- Added a Sakura theme with animated falling petals.
- Added multi-image PNG/JPEG backdrops, one image per Geometry Dash background tile, with separate menu and gameplay/editor collections.
- Kept overlay controls visible and responsive while the popup is open.

# v1.4.1
- New Settings tab: choose the menu colors (RGB sliders or a hex code), roundness 1-100, glow effect and bouncy/smooth animations. Everything is saved
- Fixed the GUI: circles, arrows, the close button and the floating ball were drawn as squares, and pill shapes had cut-off edges
- Floating ball: new look, glows and bounces when pressed
- Remove background: much better at small gaps (between hair strands, around arms and fingers); colors now decide in the areas the AI is unsure about
- New GUI: the whole menu (tabs, sliders, switches, buttons, crop, brush, edit mode, popups, notifications and the floating ball) has its own look instead of the Geometry Dash style
- Text is drawn from TTF fonts bundled with the mod, so Español, Português and Русский show every letter correctly (the old bitmap font was garbled on some devices)
- Menu font setting: Carlito (looks like Corbel) or Narrow (looks like Arial Narrow). Put a file named font.ttf in the mod save folder to use your own font
- The menu is smaller (400x304) so it fits on phone screens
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
