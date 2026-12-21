window.SCManual.registerPageHook('overlay', ({ $, path }) => {
  document.body.dataset.path = path.join('/');
  const btn = $('#fixture-ping');
  if (btn) {
    btn.onclick = () => {
      $('#fixture-out').textContent = 'pong:' + window.rackJSON({ x: 15, zoom: 1 }, 0);
    };
  }
  return () => { delete document.body.dataset.path; };
});
SCManual.registerAction('fixture-action', button => {
  SCManual.download('Fixture.vcv', { x: 7, id: Number(button.dataset.value) });
});
