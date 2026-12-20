(() => {
  const {productId, identity} = window.SC_MANUAL_CONFIG;
  const product = identity.products.find(item => item.id === productId);
  let scene = true;

  function cover(content) {
    const section = document.createElement('section');
    section.className = 'manual-cover';
    section.innerHTML = `
      <div class="product-hero" aria-hidden="true"></div>
      <div class="cover-copy">
        <div class="eyebrow">Signal Cult &nbsp; / &nbsp; Visual manual</div>
        <div class="erode"></div>
        <p></p>
        <div class="entry-actions"><button type="button">Quick start @@ICON:arrow_downward@@</button></div>
      </div>
      <button class="cover-toggle" type="button"></button>
      <button class="sc-motion" type="button" aria-label="Pause animation">@@ICON:pause@@@@ICON:play_arrow@@</button>`;
    content.prepend(section);
    section.querySelector('.erode').textContent = product.name.toUpperCase();
    section.querySelector('p').textContent = identity.intro;
    if (productId === 'audio') {
      section.querySelector('.eyebrow').textContent = 'Signal Cult / ' + window.SC_MANUAL_CONFIG.productLabel;
    }
    if (productId === 'video' && window.SC_MANUAL_CONFIG.pages.some(p => p.id === 'Pattern')) {
      const pattern = document.createElement('a');
      pattern.href = '#Pattern';
      pattern.innerHTML = 'Explore Pattern @@ICON:arrow_forward@@';
      section.querySelector('.entry-actions').append(pattern);
    }
    const hero = section.querySelector('.product-hero');
    window.drawProductSignal(hero, productId);
    window.lightInstrument(hero, productId);
    const toggle = section.querySelector('.cover-toggle');
    function update() {
      section.classList.toggle('use-scene', scene);
      toggle.textContent = scene ? 'Show symbol' : 'Show scene';
    }
    toggle.onclick = () => { scene = !scene; update(); };
    update();
    section.querySelector('.entry-actions button').onclick = () =>
      content.querySelector(':scope > .eyebrow').scrollIntoView({block:'start'});
  }

  function outro(content) {
    const links = document.createElement('div');
    links.className = 'sc-products';
    const end = document.createElement('section');
    end.className = 'sc-outro';
    end.innerHTML = '<h2 class="erode">JOIN THE CULT</h2><div><a>YouTube @@ICON:open_in_new@@</a><a>All plugins @@ICON:arrow_forward@@</a></div>';
    end.querySelector('a').href = identity.channel;
    end.querySelector('a:last-child').href = identity.overview;
    content.append(links, end);
    for (const {id, name, url} of identity.products) {
      const link = document.createElement('a');
      link.style.setProperty('--accent', 'var(--sc-' + id + ')');
      link.href = url;
      link.textContent = name;
      links.append(link);
      window.drawProductSignal(link, id);
    }
  }

  window.SCManual.registerStateHook(({reason, page, $}) => {
    if (reason !== 'page') return;
    const content = $('#content'), heading = $('#content > h1');
    if (page.id === identity.home) {
      cover(content);
    } else {
      const badge = document.createElement('span');
      badge.className = 'product-mark';
      badge.setAttribute('aria-hidden', 'true');
      heading.prepend(badge);
      window.drawProductSignal(badge, productId);
    }
    if (page.id === identity.home || page.id === 'credits') outro(content);
    window.dispatchEvent(new Event('sc-page'));
  });
})();
