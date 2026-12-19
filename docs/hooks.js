/* Patchport interactive manual hooks (drum inspector & CV Influence calculator). */
(function () {
  function renderHits($) {
    const btns = [...document.querySelectorAll('#hits button')];
    const sig = $('#signals');
    if (!sig) return;
    sig.innerHTML = btns
      .map((b, i) => {
        const on = b.getAttribute('aria-pressed') === 'true';
        return (
          '<div style="color:' + (on ? 'var(--a-text)' : 'var(--sc-muted)') + '">' +
          (i + 1) + ' · ' + (on ? '10' : '0') + ' V gate · ' + ['−2', '−1.833', '−1.5'][i] +
          ' V · MIDI ' + [36, 38, 42][i] + '</div>'
        );
      })
      .join('');
  }

  function calculate($) {
    const r = +$('#range').value;
    const v = +$('#volt').value;
    const b = +$('#base').value;
    const d = +$('#depth').value;
    const direct = $('#mode').selectedIndex === 1;
    const low = Math.min(0, r);
    const high = Math.abs(r);
    const x = Math.min(high, Math.max(low, v));
    const y = direct ? (100 * (x - low)) / (high - low) : b + (d * x) / high;
    $('#volts').value = v + ' V';
    $('#baseVal').value = b + '%';
    $('#depthVal').value = d + '%';
    $('#base').disabled = $('#depth').disabled = direct;
    $('#bar').value = Math.min(100, Math.max(0, y));
    $('#answer').value = +$('#bar').value.toFixed(2) + '%';
  }

  window.SCManual.registerPageHook('drums', ({ $ }) => {
    const hits = $('#hits');
    if (hits) {
      hits.onclick = e => {
        const btn = e.target.closest('button');
        if (!btn) return;
        btn.setAttribute('aria-pressed', String(btn.getAttribute('aria-pressed') !== 'true'));
        renderHits($);
      };
    }
    renderHits($);
  });

  window.SCManual.registerPageHook('mapping', ({ $ }) => {
    const calc = $('#calc');
    if (calc) {
      calc.oninput = () => calculate($);
      calculate($);
    }
  });
})();
