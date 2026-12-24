/* Link manual hooks: legacy #lan-de/#poly-de fragments + Disconnected warning overlays & status bars */
(function () {
  function syncLegacyLangHash() {
    if (['#start-de', '#lan-de', '#internet-de', '#poly-de'].includes(location.hash)) {
      const st = window.SCManual.getState();
      st.lang = 'de';
      history.replaceState(null, '', location.hash.replace(/-de$/, ''));
    }
  }
  syncLegacyLangHash();
  window.addEventListener('hashchange', syncLegacyLangHash, true);

  // Rack coordinates in src/panels.inc, measured from the top left.
  const steps = {
    artist: ['session', 210, 7, 47, 196, 69],
    bank: ['send', 180, 88, 8, 78, 27],
    rows: ['send', 180, 49, 48, 124, 74],
    connect: ['session', 210, 131, 9, 62, 26],
    route: ['receive', 180, 116, 8, 50, 27],
  };
  window.SCManual.registerPageHook('start', ({ state }) => {
    document.querySelectorAll('[data-link-zone]').forEach(box => {
      const [panel, width, x, y, w, h] = steps[box.dataset.linkZone];
      box.style.aspectRatio = width + ' / 128';
      const image = new Image();
      image.alt = panel.toUpperCase();
      image.src = state.assets[panel + '-dark'];
      const outline = document.createElement('span');
      Object.assign(outline.style, {
        left: x / width * 100 + '%', top: y / 128 * 100 + '%',
        width: w / width * 100 + '%', height: h / 128 * 100 + '%',
      });
      box.replaceChildren(image, outline);
    });
  });

  const TOUR_ZONES = [
    [8, 314, 103, 36],
    [397, 48, 165, 111],
    [218, 199, 164, 37],
  ];

  const TOUR_OFFLINE_DETAILS = {
    5: [
      'SESSION · The other artist left',
      'RX dropped from 1 to 0. LINK remains OFF. LOC ON means your local instance is still listening. PLAY and the moving beat strip show that the local clock is still running.',
    ],
    10: [
      'SEND · The voltage fell to zero',
      'Follow the green cable from receive output 3 to send input 5. Velocity supplied 16 separate CV values before Keys left. The input now reads 0 V, even though the cable is still connected.',
    ],
    12: [
      'RECEIVE · Three routes went offline',
      'Filter envelope, Arpeggio and Velocity still point to Keys / Chords. OFFLINE means the source is missing. MUTE on Arpeggio is a separate local setting that was already active before Keys left.',
    ],
  };

  const PANEL_NOTES = {
    session: {
      connected: 'Keys is connected. RX reads 1 and the clock is local (LINK OFF).',
      offline: 'Keys has left. RX reads 0. LOC stays on and local playback continues.',
      zone: { left: '3.3%', right: '46.2%', top: '82.37%', bottom: '7.63%' },
    },
    send: {
      connected: 'Input 5 shows POLY 16 from Keys via receive output 3. Cables are hidden.',
      offline: 'Keys has left. Receive output 3 drops to 0 V, so input 5 reads +0.00 V. Local phase continues.',
      zone: { left: '3.9%', right: '3.9%', top: '52.37%', bottom: '37.63%' },
    },
    receive: {
      connected: 'Rows 1–3 show CV, TRIG and CV x16 from Keys. Row 2 is muted.',
      offline: 'Rows 1–3 show OFFLINE. The saved routes and the mute on row 2 remain in place.',
      zone: { left: '3.9%', right: '3.9%', top: '12.37%', bottom: '57.63%' },
    },
  };

  function ensureTourZones(fig) {
    if (!fig || fig.querySelector('.sc-zone')) return;
    TOUR_ZONES.forEach(([x, y, w, h]) => {
      const z = document.createElement('span');
      z.className = 'sc-zone';
      z.setAttribute('aria-hidden', 'true');
      Object.assign(z.style, {
        left: (x / 570) * 100 + '%',
        top: (y / 380) * 100 + '%',
        width: (w / 570) * 100 + '%',
        height: (h / 380) * 100 + '%',
      });
      (fig.querySelector('.panel-area') || fig).appendChild(z);
    });
  }

  function ensureModuleZone(fig, info) {
    const host = fig && (fig.querySelector('.rail-wrap') || fig);
    if (!host || host.querySelector('.sc-mod-zone')) return;
    const z = document.createElement('span');
    z.className = 'sc-mod-zone';
    z.setAttribute('aria-hidden', 'true');
    Object.assign(z.style, info.zone);
    host.appendChild(z);
  }

  function ensureTourBanner() {
    let banner = document.getElementById('sc-loss');
    if (banner) return banner;
    const tour = document.querySelector('#content .tour');
    if (!tour) return null;
    banner = document.createElement('section');
    banner.id = 'sc-loss';
    banner.className = 'sc-loss';
    banner.setAttribute('aria-live', 'polite');
    banner.hidden = true;
    banner.innerHTML =
      '<p><strong>Keys left the session.</strong> Your local session stays on and playback continues. Choose <strong>Connected</strong> to see the same rack before the disconnect.</p>' +
      '<div class="sc-changes">' +
      '<a href="#tour/6" data-focus="5"><b>6</b> session · LINK OFF / RX 1 → <em>RX 0</em></a>' +
      '<a href="#tour/13" data-focus="12"><b>13</b> receive · Keys/Chords → <em>OFFLINE</em></a>' +
      '<a href="#tour/11" data-focus="10"><b>11</b> send · POLY 16 → <em>0 V</em></a>' +
      '</div>';
    banner.querySelectorAll('a[data-focus]').forEach(a => {
      a.addEventListener('click', e => {
        e.preventDefault();
        window.SCManual.select(Number(a.dataset.focus));
      });
    });
    tour.parentNode.insertBefore(banner, tour);
    return banner;
  }

  function ensureModuleStatus(info) {
    let status = document.getElementById('sc-status');
    if (status) return status;
    const tour = document.querySelector('#content .tour');
    if (!tour) return null;
    status = document.createElement('div');
    status.id = 'sc-status';
    status.className = 'sc-status';
    status.setAttribute('aria-live', 'polite');
    tour.parentNode.insertBefore(status, tour);
    return status;
  }

  let autoSelecting = false;

  window.SCManual.registerStateHook(({ reason, page, state }) => {
    if (!page) return;
    const offline = state.variant === 'offline';

    if (page.id === 'tour') {
      // Match the list and accessible marker names to the selected connection state.
      for (const [index, [title]] of Object.entries(TOUR_OFFLINE_DETAILS)) {
        const item = document.querySelector('.tour .list .item[data-index="' + index + '"]');
        if (!item) continue;
        item.dataset.connectedName ??= item.lastChild.textContent;
        const name = offline ? title : item.dataset.connectedName;
        item.lastChild.textContent = name;
        document.querySelectorAll('.marks .pin[data-index="' + index + '"]').forEach(pin => {
          pin.title = name;
          pin.setAttribute('aria-label', (Number(index) + 1) + ' · ' + name);
        });
      }
      const banner = ensureTourBanner();
      if (banner) banner.hidden = !offline;
      document.querySelectorAll('.figure').forEach(fig => {
        ensureTourZones(fig);
        fig.classList.toggle('sc-lost', offline);
        fig.classList.toggle('sc-pins-hidden', !state.pins);
      });

      if (reason === 'variant' && offline && !TOUR_OFFLINE_DETAILS[state.point] && !autoSelecting) {
        autoSelecting = true;
        window.SCManual.select(5);
        autoSelecting = false;
        return;
      }

      if (offline && TOUR_OFFLINE_DETAILS[state.point]) {
        const [title, desc] = TOUR_OFFLINE_DETAILS[state.point];
        document.querySelectorAll('.detail').forEach(el => {
          el.innerHTML =
            '<h3><span style="color:#ffb437">' + (state.point + 1) + ' · </span>' + title + '</h3><p>' + desc + '</p>';
        });
      } else if (reason === 'variant' && !offline && !autoSelecting) {
        autoSelecting = true;
        window.SCManual.select(state.point);
        autoSelecting = false;
      }
      return;
    }

    const info = PANEL_NOTES[page.id];
    if (info) {
      const status = ensureModuleStatus(info);
      if (status) {
        status.textContent = offline ? info.offline : info.connected;
        status.classList.toggle('sc-lost', offline);
      }
      document.querySelectorAll('.figure').forEach(fig => {
        ensureModuleZone(fig, info);
        fig.classList.toggle('sc-lost', offline);
        fig.classList.toggle('sc-pins-hidden', !state.pins);
      });
    }
  });
})();

;SCManual.registerHelp('counters',{
 icon:'@@ICON:compare_arrows@@', summary:state=>state.lang==='de' && state.active?.body?.de ? 'Unterscheide Teilnehmer am gemeinsamen Tempo von Verbindungen zum Empfang von Signalen.' : 'Distinguish tempo peers from incoming Signal Cult Link connections.',
 title:state=>state.lang==='de' && state.active?.body?.de ? 'LINK und RX' : 'LINK and RX',
 keywords:'Ableton LAN sync clock tempo peers participants Empfang Teilnehmer Takt',
 example:connectionExample, applies:p=>p.id==='session',
 html:state=>state.lang==='de' && state.active?.body?.de
  ? '<p lang="de">Bei LINK OFF läuft die Uhr lokal. Bei aktiver Synchronisation zählt LINK die anderen Ableton-Link-Teilnehmer. RX zählt die Verbindungen zu anderen Signal Cult Link-Instanzen für den Empfang von Kanälen.</p><p lang="de">Mit einem Partner erwartest du RX 1. Aktiviert beide die Synchronisation für LINK 1. LINK 1 bei RX 0 bedeutet, dass ihr das Tempo teilen könnt, ohne Kanäle zu empfangen.</p>'
  : '<p>LINK OFF means the clock is local. With sync on, LINK counts other Ableton Link participants. RX counts remote Signal Cult Link connections for receiving channels. With one partner expect RX 1. Both must opt into sync for LINK 1. LINK 1 and RX 0 means you may share tempo without any incoming channels.</p>'
});

function connectionExample(root, state) {
  const de = state.lang==='de' && state.active?.body?.de;
  const text = (en, german) => de ? german : en;
  const ui = SCManual.examples.signalFlow(root, {
    title:text('Two independent connections','Zwei unabhängige Verbindungen'),
    hint:text('One partner, two paths. Switch shared tempo and incoming channels independently. This example does not connect to a network.',
      'Ein Partner, zwei Wege. Schalte Tempo und Signalempfang getrennt um. Das Beispiel baut keine Netzwerkverbindung auf.'),
    initial:{sync:false,receive:true},
    reset:text('Reset example','Zurücksetzen'),
    ends:[text('Local','Lokal'),text('Peer','Partner')],
    paths:['LINK','RX']
  });
  const switchLabels=[[false,text('Off','Aus')],[true,text('On','An')]];
  ui.choices('sync',text('Shared tempo','Gemeinsames Tempo'),switchLabels);
  ui.choices('receive',text('Incoming channels','Signalempfang'),switchLabels);
  ui.start(({sync,receive})=>{
    ui.paths[0](sync,sync?'↔ LINK 1':'LINK OFF');
    ui.paths[1](receive,receive?'← RX 1':'RX 0');
    if(sync && receive) return text('Both paths are active. The partner shares tempo and sends channels.',
      'Beide Wege sind aktiv. Der Partner teilt das Tempo und sendet Signale.');
    if(sync) return text('Tempo is shared, but there is no incoming Signal Cult connection.',
      'Das Tempo ist synchron, aber es gibt keine eingehende Signal-Cult-Verbindung.');
    return receive ? text('Channels arrive while the local clock runs independently.',
      'Signale kommen an, während die lokale Uhr unabhängig läuft.') :
      text('Timing stays local. No partner is connected for incoming channels.',
      'Die Uhr läuft lokal. Es besteht keine Verbindung zum Empfang von Signalen.');
  });
}
