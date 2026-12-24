// What boreale-site's calendar of the feasts answers, for tests/feasts:
//
//     node tools/feast_days.js <boreale-site> [years] > tests/feasts/days.txt
//
// One line a change: the language, the day, the pieces from that day on. Years "2027,2028,2030"
// at first: a common one, a leap one, and one where a browser's own Chinese calendar is a day off.
'use strict';
const fs = require('fs');
const path = require('path');

const source = fs.readFileSync(path.join(process.argv[2], 'assets/feasts.js'), 'utf8');
const from = source.indexOf('  function feast('), to = source.lastIndexOf('})();');
if (from < 0 || to < 0) throw new Error('feasts.js is laid out in another way now');
const calendar = new Function('code', `${source.slice(from, to)}\nreturn feast;`);

const LANGUAGES = ['en-US', 'en-GB', 'fr', 'fr-CA', 'de', 'es', 'es-419', 'it', 'nl', 'pt', 'pt-BR', 'ru', 'ja', 'ko', 'zh-Hans', 'zh-Hant'];
// `year` says which file of the site draws it, nothing more
const written = (pieces) => Object.entries(pieces || {}).filter(([name, value]) => value && name !== 'year')
  .map(([name, value]) => `${name}=${name === 'moon' && value === true ? 'full' : value}`).sort().join(' ') || 'none';

for (const code of LANGUAGES) for (const year of (process.argv[3] || '2027,2028,2030').split(',').map(Number)) {
  const feast = calendar(code);
  let last = '';
  for (let day = new Date(year, 0, 1); day.getFullYear() === year; day.setDate(day.getDate() + 1)) {
    const now = written(feast(day, code, code.split('-')[0]));
    if (now !== last) console.log(code, year, day.getMonth() + 1, day.getDate(), now);
    last = now;
  }
}
