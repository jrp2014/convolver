// SPDX-License-Identifier: GPL-2.0-or-later
// Runs the script of stream_player.py's page without a browser, once for each
// address given, for stream_tests.py. Each line on standard input is one step
// for one page, {"page":0,"set":{"gain":"-6"}}, {"page":0,"click":"playB"},
// {"page":0,"submit":true} or {"page":0,"refresh":true}, answered once the page
// has finished with what its controls and text then say. The page's timer never
// runs by itself, so that a test decides what each page has seen. With
// "late":true the page is already asking for the status when the step comes,
// and hears the answer only after it.
import http from 'node:http';
import readline from 'node:readline';
import vm from 'node:vm';

function request(url, path, options = {}) {
  return new Promise((resolve, reject) => {
    const headers = {...options.headers, Origin: url.origin};
    const r = http.request(new URL(path, url), {method: options.method, headers}, answer => {
      let text = '';
      answer.setEncoding('utf8').on('data', part => text += part);
      answer.on('end', () => resolve({ok: answer.statusCode === 200, text, json: async () => JSON.parse(text)}));
    });
    r.on('error', reject).end(options.body);
  });
}

// Only what the page uses of an element.
class Element {
  value = ''; checked = false; disabled = false; hidden = false; textContent = ''; children = [];
  append(child) { this.children.push(child); }
  add() {}
  setAttribute() {}
  insertRow() { const row = new Element(); this.append(row); return row; }
  insertCell() { return this.insertRow(); }
  replaceChildren() { this.children = []; }
  get rows() { return this.children; }
  // The inputs, as the page asks for nothing else.
  querySelectorAll() { return this.children.flatMap(child => 'type' in child ? [child] : child.querySelectorAll()); }
}

async function open(address) {
  const url = new URL(address), html = (await request(url, '/')).text, elements = {};
  for (const [tag, id] of html.matchAll(/<\w+ [^>]*?\bid="(\w+)"[^>]*>/g)) {
    const e = elements[id] = new Element();
    e.disabled = / disabled\b/.test(tag);
    e.hidden = / hidden\b/.test(tag);
  }
  elements.mode.value = 'manual';
  let refresh, first, late = null;
  vm.runInNewContext(html.match(/<script>([^]*)<\/script>/)[1], {
    document: {getElementById: id => elements[id], createElement: () => new Element()},
    location: {hash: url.hash}, Option: Element,
    fetch: (path, options) => {
      const answer = first = request(url, path, options), held = late;
      late = null;
      return held ? answer.then(async a => { await held; return a; }) : answer;
    },
    setInterval: f => { refresh = f; },
  });
  // The page looks once as it opens.
  await first;
  await new Promise(setImmediate);
  return {elements, refresh, hold: until => { late = until; return first; }};
}

const pages = await Promise.all(process.argv.slice(2).map(open));
for await (const line of readline.createInterface({input: process.stdin})) {
  const step = JSON.parse(line), {elements, refresh, hold} = pages[step.page];
  for (const [id, value] of Object.entries(step.set ?? {}))
    elements[id][typeof value === 'boolean' ? 'checked' : 'value'] = value;
  let release, answered;
  if (step.late) {
    hold(new Promise(resolve => { release = resolve; }));
    answered = refresh();
    await hold(null);
  }
  const button = step.submit ? 'apply' : step.click;
  if (button && elements[button].disabled) throw Error(`${button} is disabled`);
  if (step.click) await elements[step.click].onclick();
  if (step.change) await elements[step.change].onchange();
  if (step.submit) await elements.settings.onsubmit({preventDefault() {}});
  release?.();
  await answered;
  if (step.refresh) await refresh();
  const {gain, mode, never, match, message, apply, load} = elements;
  console.log(JSON.stringify({gain: +gain.value, mode: mode.value, never: never.checked, match: match.checked,
    load: load.value, message: message.textContent, ready: !apply.disabled}));
}
