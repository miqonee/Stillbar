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
  runInNewContext(script, {chrome, crypto: {randomUUID: () => 'track'}});
  runtime.onConnect.receive(port);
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
