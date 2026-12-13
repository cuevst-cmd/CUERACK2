# CUE storefront

The redesigned storefront uses plain HTML, CSS, and JavaScript. No build-time npm dependencies or third-party animation library is needed.

- `index.template.html`: page structure and copy.
- `styles.css`: charcoal theme, responsive layout, hover and reveal transitions.
- `app.js`: catalog grouping, platform links, updates, legal navigation, scroll reveals.
- `orb.frag` and `orb.js`: WebGL port of CUERACK's `Source/UI/VisualizerOrb.cpp`, with its warm palette, deformation, and marbling. The website uses a decorative idle animation, not audio input. On devices with a mouse or trackpad, the orb gently follows the pointer within the hero and eases back to center on exit. Pointer following uses the same rendering loop and stops with the pause control. Rendering is capped at 24 fps and 720 × 720 pixels, and pauses offscreen or in hidden tabs. Reduced-motion users see a still orb by default and can explicitly enable motion.
- `catalog.json`: catalog snapshot from the existing storefront. Live Gumroad data can replace the `gumroad-data` JSON block. Product links retain the existing macOS/Windows destinations; pricing is shown by Gumroad rather than duplicated locally.
- `legal-content.html`: original EULA and Privacy sections, preserved verbatim.
- `assets/`: original CUE marks and unused artwork backups. Product cards use the current Gumroad thumbnail URLs in `catalog.json`.
- `build.py`: generates `index.html` and the single-file `../profile.html` with embedded styles, scripts, shader, and CUE marks. Product thumbnails load directly from Gumroad. The build prints the character count and refuses to overwrite the export if the limit is exceeded. Run after editing source files.

Build:

```sh
python3 website/build.py
```

Preview from the repository root:

```sh
python3 -m http.server 4173 --bind 127.0.0.1
```

Open `http://127.0.0.1:4173/website/` or `/profile.html` to test the Gumroad export. The export also opens directly as a local HTML file. Product thumbnails require a connection to Gumroad. Fonts are requested from Google Fonts; system fonts remain usable offline. A static visual fallback is shown when WebGL is unavailable.

The catalog contains usable static links before JavaScript loads. Scroll reveals are progressively enabled. EULA and Privacy navigation also works without JavaScript through CSS hash targeting.

This change does not publish the storefront or modify plugin/DSP code. Gumroad's live HTML embedding and content-security policy must be checked in the hosting editor before publishing.
