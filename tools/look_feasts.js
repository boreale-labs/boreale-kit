// tools/look_feasts.py runs this in a page of boreale-site, whose assets/feasts-art.js gave its
// drawings out (window.boreale_art): one of them alone in a corner of the page, for a picture.
// Returns its box, to see what the frame cuts.
([kind, name, frame, halo, high]) => {
  const art = window.boreale_art, { GROUND } = art;
  art.lights.length = 0;
  const lift = (html) => `<g transform="translate(0 ${-GROUND})">${html}</g>`;
  const drawn = {
    shore: () => lift(name === 'bamboo' ? art.bamboo(20) + art.bamboo(176) : art.shores[name](0, false)),
    boat: () => (art.whole[name] ? art.whole[name]() : art.lamp() + art.cargo[name]() + art.hull()),
    sky: () => art.flyer[name](),
    moon: () => { art.feast.moon = name === 'rabbit' ? name : true; return `<g class="f-${name}">${art.moon()}</g>`; },
    tree: () => lift(art.great(0, high, null) + (name !== 'gifts' ? '' : art.gift(-24, 14, 12, 'f-red') + art.gift(26, 12, 17, 'f-teal')
      + art.gift(5, 9, 9, 'f-snow', 'f-red') + art.gift(-41, 10, 8, 'f-gold', 'f-red') + art.gift(42, 15, 11, 'f-red'))),
  }[kind]();

  // The lamps' light: feasts-light.js's, at the middle of its beat
  const day = matchMedia('(prefers-color-scheme: light)').matches, down = kind === 'shore' || kind === 'tree' ? GROUND : 0;
  const tints = {
    warm: ['255,214,140', '255,190,92'], gold: ['255,205,110', '240,168,60'], red: ['255,110,110', '226,60,76'], teal: ['110,240,214', '30,176,152'],
    violet: ['190,160,255', '124,88,232'], rose: ['255,160,190', '236,84,128'], blue: ['140,190,255', '64,120,236'],
  };
  const tint = (one) => (tints[one.kind] ? one.kind : 'warm'), lamps = art.lights.filter((one) => one.kind !== 'star');
  const shine = lamps.map((one) => `<circle cx="${one.x}" cy="${one.y - down}" r="${one.r}" fill="url(#l-${tint(one)})" opacity=".68"/>`).join('');
  const defs = [...new Set(lamps.map(tint))].map((one) => `<radialGradient id="l-${one}"><stop stop-color="#fff"/><stop offset=".07" stop-color="#fffaeb" stop-opacity=".95"/>`
    + [[0.15, 0.62], [0.3, 0.26], [0.55, 0.08], [1, 0]].map(([at, a]) => `<stop offset="${at}" stop-color="rgb(${tints[one][day ? 1 : 0]})" stop-opacity="${a}"/>`).join('')
    + '</radialGradient>').join('');

  // What a page of a feast adds to its own colours
  const added = (id, tag, at, stops) => `<${tag} id="${id}" ${at}>${stops}</${tag}>`;
  const paints = added('f-needles', 'linearGradient', 'x2="0" y2="1"', '<stop class="f-needle-1"/><stop class="f-needle-2" offset=".72"/><stop class="f-needle-3" offset="1"/>')
    + added('f-moon', 'radialGradient', 'cx=".4" cy=".36" r=".7"', '<stop stop-color="#fffaf0"/><stop offset=".6" stop-color="#fbeccb"/><stop offset="1" stop-color="#e9cd97"/>');

  let svg = document.getElementById('l-out');
  if (!svg) {
    svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.id = 'l-out';
    document.querySelector('.scene').append(svg);
  }
  svg.setAttribute('viewBox', frame.join(' '));
  svg.setAttribute('style', `position:fixed;left:0;top:0;bottom:auto;width:${frame[2]}px;height:${frame[3]}px;aspect-ratio:auto;transform:none;overflow:hidden;z-index:99`);
  svg.innerHTML = `<defs>${defs}${paints}</defs><g>${drawn}</g>${shine}`;
  // The clock's hands are the console's, and the kit draws the widest halos
  svg.querySelectorAll('.f-hour, .f-minute, .f-halo').forEach((one) => one.remove());
  svg.querySelectorAll('circle[fill="url(#s-glow)"]').forEach((one) => { if (+one.getAttribute('r') >= halo) one.remove(); });
  const box = svg.querySelector('g').getBBox();
  return [box.x, box.y, box.x + box.width, box.y + box.height].map(Math.round);
}
