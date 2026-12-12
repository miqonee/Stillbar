const { test } = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { runInNewContext } = require('node:vm');
const script = readFileSync(require.resolve('../browser-extension/page.js'), 'utf8');

function events() {
  const listeners = new Map();
  return {
    addEventListener(name, fn) { listeners.set(name, fn); },
    emit(name, event) { listeners.get(name)?.(event); }
  };
}

function page() {
  const messages = [], elements = [];
  const document = {...events(), querySelectorAll: () => elements.filter(item => item.isConnected)};
  const window = {...events(), postMessage({payload}) { messages.push(payload); }};
  let notify;
  class MutationObserver {
    constructor(callback) { this.callback = callback; }
    observe() { notify = this.callback; }
    disconnect() { notify = null; }
  }
  class HTMLMediaElement {
    constructor(title, isConnected = true) {
      Object.assign(this, events(), {title, isConnected, tagName: 'AUDIO', currentSrc: 'local',
        paused: true, volume: 1, currentTime: 0, duration: 90, playbackRate: 1, seekable: {length: 1}});
      elements.push(this);
    }
    send(type) { (this.isConnected ? document : this).emit(type, {target: this, type}); }
    play() { this.paused = false; this.send('play'); return this.result = Promise.resolve(); }
    pause() { this.paused = true; this.send('pause'); }
    remove() { this.isConnected = false; notify?.(); }
    getAttribute() { return null; }
  }
  class Session {
    set metadata(value) { this.value = value; }
    get metadata() { return this.value; }
    setActionHandler() {}
  }
  const session = new Session();
  const browser = {window, document, navigator: {mediaSession: session}, location: {href: 'https://example.com/'},
    queueMicrotask, HTMLMediaElement, MutationObserver, URL};
  runInNewContext(script, browser);
  const send = payload => window.emit('message', {
    source: window, data: {channel: 'stillbar-media-v1', to: 'page', payload}
  });
  return {Media: HTMLMediaElement, session, messages, window, send, last: () => messages.at(-1)};
}

test('a silent autoplay preview never replaces music, even on pause', async () => {
  const {Media, last, messages} = page();
  const song = new Media('Music');
  const ad = new Media('Autoplay');
  ad.muted = ad.autoplay = true;
  await ad.play();
  assert(!messages.some(item => item.type === 'state'));
  await song.play();
  ad.send('playing');
  await Promise.resolve();
  assert.equal(last().title, 'Music');
  song.pause();
  ad.send('loadedmetadata');
  await Promise.resolve();
  assert.equal(last().title, 'Music');
  assert.equal(last().playing, false);
  song.remove();
  await Promise.resolve();
  assert.equal(last().type, 'remove');
});

test('detached new Audio() keeps the original play promise and survives source switches', async () => {
  const {Media, last, send} = page();
  const song = new Media('Radio', false);
  song.duration = Infinity;
  song.playbackRate = 1.5;
  const start = song.play();
  assert.equal(start, song.result);
  await start;
  assert.equal(last().title, 'Radio');
  assert.equal(last().duration, 0);
  assert.equal(last().seek, false);
  assert.equal(last().rate, 1.5);
  send({type: 'command', action: 'seekto', position: 8});
  assert.equal(song.currentTime, 0);
  const newer = new Media('Now playing');
  await newer.play();
  assert.equal(last().title, 'Now playing');
  newer.ended = true;
  newer.send('ended');
  await Promise.resolve();
  assert.equal(last().title, 'Radio');
  send({type: 'command', action: 'pause'});
  await Promise.resolve();
  assert.equal(last().playing, false);
  send({type: 'command', action: 'play'});
  await Promise.resolve();
  assert.equal(last().playing, true);
});

test('page commands respect seek limits, Media Session actions and suspension', async () => {
  const {Media, session, send, last, window} = page();
  const song = new Media('Original');
  await song.play();
  send({type: 'command', action: 'seekto', position: 900});
  assert.equal(song.currentTime, 90);
  let target;
  session.setActionHandler('seekto', info => { target = info.seekTime; });
  session.setActionHandler('nexttrack', () => {});
  session.metadata = {title: ' Title ', artist: 'Artist', artwork: [{src: 'file:///invalid'}, {src: '/cover.png'}]};
  await Promise.resolve();
  assert.equal(last().title, 'Title');
  assert.equal(last().artwork, 'https://example.com/cover.png');
  assert.equal(last().next, true);
  send({type: 'command', action: 'seekto', position: NaN});
  assert.equal(target, undefined);
  send({type: 'command', action: 'seekto', position: -3});
  assert.equal(target, 0);
  window.emit('pagehide');
  send({type: 'command', action: 'pause'});
  await Promise.resolve();
  assert.equal(last().type, 'remove');
  assert.equal(song.paused, false);
  window.emit('pageshow');
  await Promise.resolve();
  assert.equal(last().title, 'Title');
});

test('content port recovers from a silent worker exit and ignores messages from the old page', () => {
  const timers = new Map(), ports = [], sent = [];
  const window = {...events(), postMessage({payload}) { sent.push(payload); }};
  const signal = () => ({addListener(fn) { this.receive = fn; }});
  const runtime = {
    id: 'stillbar',
    connect() {
      const port = {onMessage: signal(), onDisconnect: signal(), messages: [],
        postMessage(m) { this.messages.push(m); },
        disconnect() { this.onDisconnect.receive(); }};
      ports.push(port);
      return port;
    }
  };
  const script = readFileSync(require.resolve('../browser-extension/content.js'), 'utf8');
  runInNewContext(script, {window, chrome: {runtime},
    setTimeout(fn, delay) { timers.set(delay, fn); return delay; },
    clearTimeout(delay) { timers.delete(delay); }
  });
  const emit = payload => window.emit('message', {
    source: window, data: {channel: 'stillbar-media-v1', to: 'extension', payload}
  });
  const song = {type: 'state', title: 'First', artist: '', position: 12, duration: 72,
    playing: true, seek: true, previous: false, next: true, rate: 1.5};
  emit(song);
  assert.equal(ports[0].messages.at(-1).title, 'First');
  ports[0].postMessage = () => { throw Error('Disconnected'); };
  emit({...song, title: 'Second'});
  assert.equal(timers.size, 1);
  timers.get(1000)(); timers.delete(1000);
  assert.equal(ports[1].messages.at(-1).title, 'Second');
  assert.equal(ports[1].messages.at(-1).rate, 1.5);
  const pause = {type: 'command', action: 'pause'};
  ports[0].onMessage.receive(pause);
  assert.equal(sent.at(-1).type, 'refresh');
  ports[1].onMessage.receive(pause);
  assert.equal(sent.at(-1).action, 'pause');
  window.emit('pagehide');
  emit(song);
  assert.equal(timers.size, 0);
  window.emit('pageshow');
  assert.equal(ports[2].messages.length, 0);
  assert.equal(sent.at(-1).type, 'refresh');
  emit({...song, title: 'New page', rate: NaN});
  assert.equal(ports[2].messages.at(-1).rate, 1);
  emit({type: 'remove'});
  assert.equal(ports[2].messages.at(-1).type, 'remove');
  ports[2].onDisconnect.receive();
  assert.equal(timers.size, 1);
  window.emit('pagehide');
  assert.equal(timers.size, 0);
});
