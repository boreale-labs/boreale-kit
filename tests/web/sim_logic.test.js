// web/sim_logic.js on a made-up app: `node --test tests/web/*.test.js`.
'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');

const L = require('../../web/sim_logic.js')(require('./app.js'));

const params = [
  { name: 'lang' }, { name: 'tab', config: 'start_tab' },
  { name: 'look', type: 'select', config: 'look_extra', extra: 'kit/appearance', default: 'horizon' },
  { name: 'fresh', type: 'bool' }, { name: 'rec', page: true }, { name: 'tour', type: 'bool', page: true },
  { name: 'keep', type: 'bool', page: true }, { name: 'start', type: 'datetime', default: '@16:00' },
  { name: 'fw' }, { name: 'docked', type: 'bool' },
];
const known = new Map(params.map((p) => [p.name, p]));
const set = (values) => new Map(Object.entries(values));
const start = (values) => L.startEnvironment(set(values), known, 'fr', 'dark');
const look = (value) => ({ schema: 1, values: { 'kit/appearance': value } });

test('a browser language to one of the console\'s', () => {
  for (const [tag, code] of [['fr-BE', 'fr'], ['fr-CA', 'fr-CA'], ['en-GB', 'en-US'], ['es-MX', 'es-419'],
    ['zh-TW', 'zh-Hant'], ['zh-CN', 'zh-Hans'], ['pl', null]]) assert.equal(L.consoleLanguage(tag), code, tag);
  assert.equal(L.firstConsoleLanguage(['pl', 'de-AT']), 'de');
  assert.equal(L.firstConsoleLanguage(['pl']), 'en-US');
  assert.deepEqual(Object.keys(L.FLAGS).sort(), L.LANGUAGES.map(([code]) => code).sort());
});

test('the URL: only what is set, in the panel\'s order, flags as 1', () => {
  assert.equal(L.toQuery(set({ zzz: 'x', fw: '20.5.0', docked: 'yes', fresh: '0', utm_source: 'a' }), known), '?fw=20.5.0&docked=1&zzz=x');
  assert.deepEqual([...L.readQuery('?DOCKED=1&bad-name=1')], [['docked', '1']]);
  assert.deepEqual(L.changedNames(set({ docked: '1' }), set({ docked: 'true', fw: '2' }), known), ['fw']);
});

test('the variables and config.json the app starts with', () => {
  const { env, config } = start({ tab: 'library', docked: 'yes', fresh: '0', rec: 'down', other: 'v' });
  assert.deepEqual(config, { language: 'fr', theme: 'dark', screens_seen: 9, start_tab: 'library', look_extra: look('horizon') });
  assert.equal(env.LIGHTHOUSE_SIM_DOCKED, '1');
  assert.equal(env.LIGHTHOUSE_SIM_FRESH, undefined);
  assert.equal(env.LIGHTHOUSE_SIM_REC, undefined);
  assert.equal(env.LIGHTHOUSE_SIM_OTHER, 'v');
  assert.equal(new Date(Number(env.LIGHTHOUSE_SIM_START) * 1000).getHours(), 16);
  assert.equal(start({ keep: '1' }).env.LIGHTHOUSE_SIM_START, undefined);
});

test('a console never set up asks for its look, unless one is named', () => {
  const asked = (values) => start(values).config.look_extra.values['kit/look_ask'];
  assert.equal(asked({ fresh: '1' }), 'first');
  for (const values of [{}, { fresh: '1', look: 'boreale' }, { fresh: '1', tour: '1' }, { fresh: '1', rec: 'a' }]) {
    assert.equal(asked(values), undefined);
  }
});

test('the kept config.json: the URL\'s look, else the one kept, a newer one as it is', () => {
  const merged = (kept, values) => L.mergeConfig(kept, start(values).config, set(values), known).look_extra;
  assert.deepEqual(merged({ look_extra: look('mosaique') }, {}), look('mosaique'));
  assert.deepEqual(merged({ look_extra: look('mosaique') }, { look: 'boreale' }), look('boreale'));
  const newer = { schema: 2, values: { a: 1 } };
  assert.deepEqual(merged({ look_extra: newer }, { look: 'boreale' }), newer);
});

test('the kept folder: its marker, and a database per deployment', () => {
  assert.equal(L.keptState(null), 'absent');
  assert.equal(L.keptState(' 1\n'), 'ok');
  assert.equal(L.keptState(String(L.KEPT_SCHEMA + 1)), 'newer');
  assert.equal(L.keptDatabase('/d', '/App/simulator/index.html'), '/d@/App/simulator/');
  assert.equal(L.keptDatabase('/d', ''), '/d@/');
});

test('steps: read before any is played, and written back', () => {
  const steps = L.parseSteps('down*3.w15.t640,360.s:fw=20%2E5.say:end');
  assert.deepEqual(steps.map(({ step, ...rest }) => rest),
    [{ button: 'down', times: 3 }, { wait: 1500 }, { touch: [640, 360] }, { set: ['fw', '20.5'] }, { say: 'end' }]);
  for (const bad of ['jump', 'w', 's:Bad=1', 's:fw=%E0%A4%A']) assert.throws(() => L.parseSteps(bad), /no such step/);
  assert.equal(L.stepsText(['down', 'down', 'a', `s:${L.stepValue('fw', '1.0')}`]), 'down*2.a.s:fw=1%2E0');
});

test('links out: the origin for our own sites alone', () => {
  for (const href of ['https://boreale.dev/', 'https://x.boreale.dev/', 'https://github.com/boreale-labs/x', 'https://github.com/JigSawFr/x']) {
    assert.deepEqual(L.linkOutAttributes(href), { referrerpolicy: 'strict-origin' }, href);
  }
  for (const href of ['https://github.com/JigSawFr', 'https://boreale.dev.example.com/', 'http://boreale.dev/']) {
    assert.deepEqual(L.linkOutAttributes(href), { rel: 'noreferrer' }, href);
  }
  assert.deepEqual(L.linkOutAttributes('../docs/'), {});
});
