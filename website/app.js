(() => {
  'use strict';
  const safeUrl = value => {
    try { const url = new URL(String(value)); return ['https:', 'http:'].includes(url.protocol) ? url.href : null; }
    catch { return null; }
  };
  const element = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text != null) node.textContent = text;
    return node;
  };
  const brandArtwork = document.querySelector('link[rel="icon"]').href;
  let data;
  try { data = JSON.parse(document.getElementById('gumroad-data').textContent); }
  catch { data = null; }
  const products = Array.isArray(data?.products) ? data.products.filter(p => p && typeof p === 'object' && safeUrl(p.url)) : [];
  const groups = [];
  for (const product of products) {
    const name = String(product.name || 'CUE Plugin');
    const id = /sampler/i.test(name) ? 'sampler' : /rack/i.test(name) ? 'rack' : name;
    let group = groups.find(g => g.id === id);
    if (!group) { group = { id, items: [] }; groups.push(group); }
    group.items.push(product);
  }
  groups.sort((a, b) => (a.id === 'sampler' ? 0 : a.id === 'rack' ? 1 : 2) - (b.id === 'sampler' ? 0 : b.id === 'rack' ? 1 : 2));
  if (groups.length) {
    const grid = document.getElementById('product-grid');
    const fragment = document.createDocumentFragment();
    groups.forEach((group, index) => {
      const sampler = group.id === 'sampler', rack = group.id === 'rack';
      const idx = String(index + 1).padStart(2, '0');
      const sub = sampler ? 'SAMPLING INSTRUMENT' : rack ? 'MULTI-EFFECTS RACK' : 'AUDIO PLUGIN';
      const fmt = sampler ? 'AU · VST3' : rack ? 'MULTI FX' : 'PLUGIN';
      const titleText = sampler ? 'CUE Sampler' : rack ? 'CUE Rack' : String(group.items[0].name || 'CUE Plugin');
      const priceText = String(group.items[0].price || '');

      const card = element('article', 'product-card');

      const top = element('div', 'card-top');
      top.append(element('span', 'card-index', `${idx} // ${sub}`));
      const tags = element('div', 'card-tags');
      tags.append(
        element('span', sampler ? 'product-badge' : 'product-badge is-neutral', sampler ? 'BETA' : 'RELEASE'),
        element('span', 'card-format', fmt)
      );
      top.append(tags);
      card.append(top);

      const art = element('div', 'product-art');
      const image = element('img');
      image.src = safeUrl(group.items[0].thumbnail_url) || brandArtwork;
      image.alt = titleText;
      image.loading = 'eager';
      image.decoding = 'async';
      image.width = 1024;
      image.height = 1024;
      image.addEventListener('error', () => { image.remove(); art.append(element('span', 'art-fallback', image.alt)); }, { once: true });
      art.append(image);
      card.append(art);

      const body = element('div', 'product-body');
      const heading = element('div', 'product-heading');
      heading.append(element('h3', '', titleText));
      if (priceText) heading.append(element('span', 'product-price', priceText));

      const descText = sampler
        ? 'Turn a track into playable chops. Find the grid, separate stems, and follow your ears.'
        : rack
          ? 'A multi-effects rack for shaping your sound. Explore texture, movement, and space.'
          : String(group.items[0].description || '').replace(/<[^>]*>/g, ' ').slice(0, 180);
      body.append(heading, element('p', 'product-description', descText));

      const links = element('div', 'platform-links');
      for (const product of group.items) {
        const isWin = /windows/i.test(product.name);
        const isMac = /mac/i.test(product.name);
        const platform = isWin ? 'Windows' : isMac ? 'macOS' : 'Get Plugin';
        const sysNote = isWin
          ? (sampler ? '10/11 x64 ↗' : 'Win 11 ↗')
          : isMac
            ? (sampler ? '11+ · AU/VST3 ↗' : '10.13+ ↗')
            : 'Gumroad ↗';
        const link = element('a', 'platform-link');
        link.href = safeUrl(product.url);
        link.setAttribute('aria-label', `${titleText} for ${platform} on Gumroad`);
        link.append(element('span', 'platform-name', platform), element('span', 'platform-sub', sysNote));
        links.append(link);
      }
      body.append(links);
      card.append(body);
      fragment.append(card);
    });
    grid.replaceChildren(fragment);
  }
  const posts = Array.isArray(data?.posts) ? data.posts.filter(p => p && safeUrl(p.url)) : [];
  if (posts.length) {
    const list = document.getElementById('post-list');
    for (const post of posts) {
      const item = element('a', 'post-item');
      item.href = safeUrl(post.url);
      item.append(element('span', '', post.name || 'CUE update'));
      const date = new Date(post.published_at);
      if (!isNaN(date)) {
        const time = element('time', '', date.toLocaleDateString(undefined, { year: 'numeric', month: 'short', day: 'numeric' }));
        time.dateTime = date.toISOString();
        item.append(time);
      }
      list.append(item);
    }
    document.getElementById('posts').hidden = false;
  }
  const store = document.getElementById('store-view');
  const legal = ['eula', 'privacy'].map(id => document.getElementById(id));
  const route = () => {
    const id = location.hash.slice(1);
    const page = legal.find(node => node && node.id === id);
    const wasLegal = store.hidden;
    store.hidden = !!page;
    legal.forEach(node => { if (node) node.style.display = node === page ? 'block' : 'none'; });
    if (page) {
      window.scrollTo({ top: 0, behavior: 'instant' });
      const title = page.querySelector('h1,h2');
      if (title) { title.tabIndex = -1; title.focus({ preventScroll: true }); }
    } else if (wasLegal) {
      const target = document.getElementById(id || 'top');
      if (target) target.scrollIntoView();
    }
  };
  window.addEventListener('hashchange', route);
  route();
  const yearNode = document.getElementById('year');
  if (yearNode) yearNode.textContent = new Date().getFullYear();
})();
