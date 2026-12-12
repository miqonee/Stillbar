(() => {
  if (globalThis.__stillbarPageV1) return;
  globalThis.__stillbarPageV1 = true;
  const channel = 'stillbar-media-v1';
  const session = navigator.mediaSession;
  const handlers = new Map();
  const detached = new WeakSet();
  const backgroundPlayers = new Set();
  let selected = null;
  let queued = false;
  let last = '';
  let suspended = false;

  const text = (value) => typeof value === 'string' ? value.trim().slice(0, 1024) : '';
  const usable = (item) => item && (item.isConnected || detached.has(item)) && item.currentSrc && !item.ended && !item.error;
  const playing = (item) => usable(item) && !item.paused;
  const audible = (item) => playing(item) && !item.muted && item.volume > 0;
  const observer = new MutationObserver(() => {
    if (selected && !selected.isConnected) { observer.disconnect(); update(); }
  });
  function select(item) {
    if (selected === item) return;
    observer.disconnect();
    selected = item;
    if (item?.isConnected) observer.observe(document, {childList: true, subtree: true});
  }
  function choose() {
    if (audible(selected)) return;
    const candidates = [...document.querySelectorAll('audio,video'), ...backgroundPlayers];
    select(candidates.find(audible) || (usable(selected) && selected) ||
      candidates.find((item) => playing(item) && !item.autoplay) || null);
  }
  function artwork(metadata) {
    for (const item of metadata?.artwork || []) {
      try {
        if (!item.src || item.src.length > 4096) continue;
        const url = new URL(item.src, location.href);
        if (['http:', 'https:', 'blob:', 'data:'].includes(url.protocol) && url.href.length <= 4096) return url.href;
      } catch {}
    }
    return '';
  }
  function send(payload) {
    const state = JSON.stringify(payload);
    if (state === last) return;
    last = state;
    window.postMessage({channel, to: 'extension', payload}, '*');
  }
  function emit() {
    queued = false;
    if (suspended) return;
    choose();
    const media = selected;
    if (!media) { send({type: 'remove'}); return; }
    const metadata = session?.metadata;
    const duration = Number.isFinite(media.duration) && media.duration > 0 ? media.duration : 0;
    const rate = Number.isFinite(media.playbackRate) && media.playbackRate > 0 && media.playbackRate <= 16 ? media.playbackRate : 1;
    send({
      type: 'state',
      title: text(metadata?.title) || text(media.title) || text(media.getAttribute('aria-label')) ||
        (media.tagName === 'AUDIO' ? 'Аудио' : 'Видео'),
      artist: text(metadata?.artist), artwork: artwork(metadata),
      playing: !media.paused, rate,
      position: Number.isFinite(media.currentTime) ? Math.max(0, media.currentTime) : 0,
      duration, seek: duration > 0 && (media.seekable.length > 0 || handlers.has('seekto')),
      previous: handlers.has('previoustrack'), next: handlers.has('nexttrack')
    });
  }
  function update() {
    if (!queued) { queued = true; queueMicrotask(emit); }
  }
  function pick(event) {
    const target = event.target;
    if (!(target instanceof HTMLMediaElement)) return;
    if (detached.has(target)) {
      if (playing(target) && !target.isConnected) backgroundPlayers.add(target);
      else backgroundPlayers.delete(target);
    }
    // Preloaded players and muted previews must not take over a music tab.
    if ((audible(target) && (!audible(selected) || event.type === 'play' || event.type === 'playing')) ||
        (!usable(selected) && playing(target) && !target.autoplay)) select(target);
    if (target === selected || !playing(selected)) update();
  }
  const events = ['play', 'playing', 'pause', 'ended', 'emptied', 'error', 'loadedmetadata',
    'durationchange', 'seeked', 'ratechange', 'volumechange'];
  for (const event of events) document.addEventListener(event, pick, true);

  // new Audio() need not be attached to the DOM. Its events never reach the
  // document. Observe only these players and preserve the site's play promise.
  const prototype = HTMLMediaElement.prototype;
  const play = prototype.play;
  try {
    prototype.play = function (...args) {
      if (this instanceof HTMLMediaElement && !this.isConnected && !detached.has(this)) {
        detached.add(this);
        for (const event of events) this.addEventListener(event, pick);
      }
      return Reflect.apply(play, this, args);
    };
  } catch {}

  function observeMetadata(proto, field) {
    const descriptor = Object.getOwnPropertyDescriptor(proto, field);
    if (descriptor?.get && descriptor?.set && descriptor.configurable) {
      Object.defineProperty(proto, field, {...descriptor, set(value) { descriptor.set.call(this, value); update(); }});
    }
  }
  if (session) try {
    const original = session.setActionHandler.bind(session);
    session.setActionHandler = (action, handler) => {
      original(action, handler);
      if (typeof handler === 'function') handlers.set(action, handler); else handlers.delete(action);
      update();
    };
    observeMetadata(Object.getPrototypeOf(session), 'metadata');
    if (globalThis.MediaMetadata) for (const field of ['title', 'artist', 'artwork']) {
      observeMetadata(MediaMetadata.prototype, field);
    }
  } catch {}

  window.addEventListener('pagehide', () => { suspended = true; send({type: 'remove'}); });
  window.addEventListener('pageshow', () => { suspended = false; update(); });
  window.addEventListener('message', (event) => {
    if (event.source !== window || event.data?.channel !== channel || event.data?.to !== 'page' || suspended) return;
    const command = event.data.payload;
    if (command?.type === 'refresh') { last = ''; update(); return; }
    if (command?.type !== 'command' || !usable(selected)) return;
    const action = command.action;
    if (!['play', 'pause', 'seekto', 'previoustrack', 'nexttrack'].includes(action)) return;
    const details = {action};
    if (action === 'seekto') {
      if (!Number.isFinite(command.position) || !Number.isFinite(selected.duration) || selected.duration <= 0) return;
      details.seekTime = Math.max(0, Math.min(command.position, selected.duration));
    }
    try {
      if (handlers.has(action)) Promise.resolve(handlers.get(action)(details)).catch(() => {});
      else if (action === 'play') selected.play().catch(() => {});
      else if (action === 'pause') selected.pause();
      else if (action === 'seekto' && selected.seekable.length) selected.currentTime = details.seekTime;
    } catch {}
    update();
  });
  update();
})();
