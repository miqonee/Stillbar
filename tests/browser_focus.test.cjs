const { test } = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { runInNewContext } = require('node:vm');

function signal() {
  return { addListener(callback) { this.receive = callback; } };
}

test('focus follows the sending tab and never a tab ID from a command', async () => {
  const updates = [];
  const native = {onMessage: signal(), onDisconnect: signal(), postMessage() {}};
  const runtime = {onMessage: signal(), onConnect: signal(), connectNative: () => native};
  const chrome = {
    runtime,
    tabs: {update: async (id, state) => {updates.push([id, state.active]);}},
    windows: {update: async (id, state) => {updates.push([id, state.focused]);}},
  };
  const port = {
    name: 'media-document', sender: {frameId: 0, tab: {id: 7, windowId: 14}},
    onMessage: signal(), onDisconnect: signal(), postMessage(message) { this.last = message; },
  };
  const script = readFileSync(require.resolve('../browser-extension/background.js'), 'utf8');
  runInNewContext(script, {chrome, crypto: {randomUUID: () => 'track'}, setTimeout, clearTimeout});
  runtime.onConnect.receive(port);
  native.onMessage.receive({type: 'hello', version: 1});
  const send = (action) => native.onMessage.receive({type: 'command', id: 'track', action, tabId: 42});
  send('pause');
  assert.equal(port.last.action, 'pause');
  send('focus');
  await new Promise(setImmediate);
  assert.deepEqual(updates, [[7, true], [14, true]]);
  port.onDisconnect.receive();
  send('focus');
  await new Promise(setImmediate);
  assert.equal(updates.length, 2);
});

test('native reconnect restores metadata and discards stale ports and closed sources', () => {
  const timers = new Map();
  const runtime = {onMessage: signal(), onConnect: signal(), connectNative() { throw Error('not installed'); }};
  const port = {
    name: 'media-document', sender: {frameId: 0, tab: {id: 7, windowId: 14}},
    onMessage: signal(), onDisconnect: signal(), postMessage(message) { this.last = message; }
  };
  const script = readFileSync(require.resolve('../browser-extension/background.js'), 'utf8');
  runInNewContext(script, {chrome: {runtime}, crypto: {randomUUID: () => 'track'},
    setTimeout(fn, delay) { timers.set(delay, fn); return delay; },
    clearTimeout(delay) { timers.delete(delay); }
  });
  runtime.onConnect.receive(port);
  const tick = delay => {
    assert.equal(timers.size, 1);
    const fn = timers.get(delay);
    timers.delete(delay);
    fn();
  };
  tick(1000);
  const state = {type: 'state', title: 'Song', artist: '', duration: 80, position: 7,
    playing: true, seek: true, previous: false, next: false, rate: 1.5};
  port.onMessage.receive(state);
  let native;
  const sent = [];
  runtime.connectNative = () => native = {onMessage: signal(), onDisconnect: signal(), postMessage(m) { sent.push(m); }};
  tick(2000);
  assert.equal(sent.at(-1).type, 'hello');
  const silent = native;
  tick(5000); // A launched host that never completed the handshake.
  tick(4000);
  silent.onMessage.receive({type: 'hello'});
  assert.equal(sent.at(-1).type, 'hello');
  native.onMessage.receive({type: 'hello'});
  assert.equal(sent.at(-1).title, 'Song');
  assert.equal(sent.at(-1).rate, 1.5);
  assert.equal(port.last.type, 'refresh');
  const old = native;
  old.onDisconnect.receive();
  port.onMessage.receive({...state, title: 'Updated'});
  tick(1000);
  native.onMessage.receive({type: 'hello'});
  assert.equal(sent.at(-1).title, 'Updated');
  old.onMessage.receive({type: 'command', id: 'track', action: 'pause'});
  assert.equal(port.last.type, 'refresh');
  native.postMessage = () => { throw Error('Native pipe closed'); };
  port.onMessage.receive({...state, title: 'After failure'});
  tick(1000);
  native.onMessage.receive({type: 'hello'});
  assert.equal(sent.at(-1).title, 'After failure');
  port.onDisconnect.receive();
  assert.equal(sent.at(-1).type, 'remove');
  native.onDisconnect.receive();
  assert.equal(timers.size, 0);
});
