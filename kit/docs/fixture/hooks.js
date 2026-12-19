window.SCManual.registerPageHook('overlay', ({ $ }) => {
  const btn = $('#fixture-ping');
  if (btn) {
    btn.onclick = () => {
      $('#fixture-out').textContent = 'pong:' + window.rackJSON({ x: 15, zoom: 1 }, 0);
    };
  }
});
