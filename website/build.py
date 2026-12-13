"""Build the editable website and a size-limited profile.html storefront.
Run with Python 3. Standard library only; no network or package installation.
"""
from pathlib import Path
import base64
import html
import json
import re

ROOT = Path(__file__).resolve().parent
GUMROAD_CHARACTER_LIMIT = 500_000


def asset_url(path):
    file = ROOT / path
    mime = {'.svg': 'image/svg+xml', '.png': 'image/png', '.webp': 'image/webp'}[file.suffix]
    return f'data:{mime};base64,{base64.b64encode(file.read_bytes()).decode()}'


def static_catalog(data):
    cards = []
    for idx, (kind, name, sub, description, fmt) in enumerate([
        ('sampler', 'CUE Sampler', 'SAMPLING INSTRUMENT', 'Turn a track into playable chops. Find the grid, separate stems, and follow your ears.', 'AU · VST3'),
        ('rack', 'CUE Rack', 'MULTI-EFFECTS RACK', 'A multi-effects rack for shaping your sound. Explore texture, movement, and space.', 'MULTI FX'),
    ], start=1):
        products = [p for p in data['products'] if kind in p['name'].lower()]
        if not products:
            continue
        thumbnail = html.escape(products[0]['thumbnail_url'], quote=True)
        price = html.escape(products[0].get('price', ''), quote=True)
        links = []
        for p in products:
            is_win = 'windows' in p['name'].lower()
            platform = 'Windows' if is_win else 'macOS'
            sys_note = '10/11 x64 ↗' if (is_win and kind == 'sampler') else ('Win 11 ↗' if is_win else ('11+ · AU/VST3 ↗' if kind == 'sampler' else '10.13+ ↗'))
            url = html.escape(p['url'], quote=True)
            links.append(
                f'<a class="platform-link" href="{url}" aria-label="{name} for {platform} on Gumroad">'
                f'<span class="platform-name">{platform}</span>'
                f'<span class="platform-sub">{sys_note}</span>'
                f'</a>'
            )
        badge = '<span class="product-badge">BETA</span>' if kind == 'sampler' else '<span class="product-badge is-neutral">RELEASE</span>'
        price_html = f'<span class="product-price">{price}</span>' if price else ''
        cards.append(
            f'<article class="product-card">'
            f'<div class="card-top"><span class="card-index">0{idx} // {sub}</span><div class="card-tags">{badge}<span class="card-format">{fmt}</span></div></div>'
            f'<div class="product-art"><img src="{thumbnail}" width="1024" height="1024" alt="{name}" loading="eager" decoding="async"></div>'
            f'<div class="product-body">'
            f'<div class="product-heading"><h3>{name}</h3>{price_html}</div>'
            f'<p class="product-description">{description}</p>'
            f'<div class="platform-links">{"".join(links)}</div>'
            f'</div></article>'
        )
    return ''.join(cards)


def main():
    data = json.loads((ROOT / 'catalog.json').read_text())
    page = (ROOT / 'index.template.html').read_text()
    page = page.replace('<!-- LEGAL_CONTENT -->', (ROOT / 'legal-content.html').read_text())
    page = page.replace('CATALOG_DATA', json.dumps(data, ensure_ascii=False).replace('<', '\\u003c'))
    page = page.replace('<!-- Catalog rendered from the preserved Gumroad data. -->', static_catalog(data))
    (ROOT / 'index.html').write_text(page)
    standalone = page.replace('<link rel="stylesheet" href="styles.css">', '<style>\n' + (ROOT / 'styles.css').read_text() + '\n</style>')
    for name in ['app.js']:
        script = (ROOT / name).read_text()
        if re.search(r'</script', script, re.I):
            raise ValueError(f'Unsafe embedded script ending in {name}')
        standalone = standalone.replace(f'<script src="{name}"></script>', '<script>\n' + script + '\n</script>')
    # Product thumbnails load directly from the Gumroad URLs in the catalog.
    for file in ['cue-logo.png', 'cue-wordmark.svg']:
        standalone = standalone.replace('assets/' + file, asset_url('assets/' + file))
    characters = len(standalone)
    if characters > GUMROAD_CHARACTER_LIMIT:
        raise ValueError(f'Gumroad export is {characters:,} characters; maximum is {GUMROAD_CHARACTER_LIMIT:,}. Existing profile.html was not overwritten.')
    (ROOT.parent / 'profile.html').write_text(standalone)
    print(f'Built website/index.html and profile.html ({characters:,} / {GUMROAD_CHARACTER_LIMIT:,} characters).')


if __name__ == '__main__':
    main()
