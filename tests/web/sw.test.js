// web/sw.js as a service worker, on a made-up app: which files it keeps.
'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const APP = require('./app.js');
const source = fs.readFileSync(path.join(__dirname, '../../web/sw.js'), 'utf8');

test('the worker keeps the app\'s files by commit, in a cache of its own', async () => {
  const handlers = {};
  const opened = [];
  let fetched = 0;
  const kept = new Map();
  const cache = {
    match: async (request) => kept.get(request.url),
    put: async (request, response) => kept.set(request.url, response),
    keys: async () => [],
  };
  const self = {
    registration: { scope: 'https://app.example.org/simulator/' },
    location: { origin: 'https://app.example.org' },
    addEventListener: (name, fn) => { handlers[name] = fn; },
  };
  const context = {
    self, URL, Headers, Response, RegExp,
    importScripts: (name) => { assert.equal(name, 'app.js'); self.SimApp = APP; },
    caches: { open: async (name) => { opened.push(name); return cache; } },
    fetch: async () => { fetched++; return new Response('x'); },
  };
  vm.runInNewContext(source, context);

  const ask = async (file) => {
    const request = { url: `https://app.example.org/simulator/${file}`, method: 'GET' };
    let answer;
    handlers.fetch({ request, respondWith: (p) => { answer = p; } });
    return answer;
  };
  // A file of the build, asked twice: fetched once. A page file: each time.
  for (const file of ['lighthouse.wasm?v=1', 'extra.bin?v=1', 'cjk.otf?v=1']) {
    fetched = 0;
    await ask(file);
    await ask(file);
    assert.equal(fetched, 1, file);
  }
  fetched = 0;
  await ask('params.json');
  await ask('params.json');
  assert.equal(fetched, 2);
  assert.equal((await ask('index.html')).headers.get('Cross-Origin-Opener-Policy'), 'same-origin');
  assert.ok(opened.every((name) => name === 'lighthouse-simulator:/simulator/'));
});
