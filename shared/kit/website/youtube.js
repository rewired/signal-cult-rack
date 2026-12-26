// Shared by the homepage film dialog and the optional player in the Video manual.
// Only the explicit Allow action may create an iframe. Consent ends with this player.
function youtubePermission(container, {privacy, explanation, allow, cancel}) {
  const notice = document.createElement('p');
  notice.textContent = @@YOUTUBE_NOTICE@@ + ' ' + explanation;
  const link = document.createElement('a');
  link.href = privacy;
  link.target = '_blank';
  link.rel = 'noopener';
  link.textContent = 'Privacy / Datenschutz ↗';
  const actions = document.createElement('div');
  actions.className = 'quicklinks';
  function action(id, label, handler) {
    const button = document.createElement('button');
    button.type = 'button';
    button.id = id;
    button.textContent = label;
    button.onclick = handler;
    actions.append(button);
  }
  action('load-video', 'Allow and load YouTube', allow);
  action('decline', 'Cancel', cancel);
  container.replaceChildren(notice, link, actions);
}

function youtubeFrame(title) {
  const frame = document.createElement('iframe');
  frame.title = title;
  frame.allow = "autoplay 'none'; encrypted-media; picture-in-picture; fullscreen";
  frame.referrerPolicy = 'strict-origin-when-cross-origin';
  return frame;
}

function youtubeSource(id, seconds = 0) {
  const url = new URL('https://www.youtube-nocookie.com/embed/' + encodeURIComponent(id));
  url.search = 'autoplay=0&playsinline=1&rel=0';
  if (seconds > 0) url.searchParams.set('start', Math.floor(seconds));
  return url.href;
}
