// Microcontroller program editor: text code with highlighting, part channel picker, variable sync.
import { h, modal, toast } from './dom.js';

const KW = /\b(define|on_tick|if|elseif|else|repeat|foreach|call|var|in|out|param|list|member|type|function|true|false|bool|integer|fractional|string|analogue|contains)\b/;
const FN = /\b(abs|sqrt|sin|cos|tan|len|rand|to_integer|to_fractional|min|max|floor|ceil|round)\b/;
const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;');

export function highlight(src) {
  return src.split('\n').map((line) => {
    const ci = line.indexOf('#');
    let code = ci >= 0 ? line.slice(0, ci) : line, com = ci >= 0 ? line.slice(ci) : '';
    const out = code.replace(/("[^"]*")|(\b\d+(?:\.\d+)?\b)|(\b(?:in|out)\s+[A-Za-z_][\w]*(?:\.[\w]+)?)|([A-Za-z_]\w*)|([^A-Za-z_\d"]+)/g, (m, str, num, io, word, other) => {
      if (str) return `<span class="tok-str">${esc(str)}</span>`;
      if (num) return `<span class="tok-num">${num}</span>`;
      if (io) { const [k, ...rest] = io.split(/\s+/); return `<span class="tok-kw">${k}</span> <span class="tok-io">${esc(rest.join(' '))}</span>`; }
      if (word) return KW.test(word) && word.match(KW)[0] === word ? `<span class="tok-kw">${word}</span>` : FN.test(word) && word.match(FN)[0] === word ? `<span class="tok-fn">${word}</span>` : esc(word);
      return esc(other);
    });
    return out + (com ? `<span class="tok-com">${esc(com)}</span>` : '');
  }).join('\n') + '\n';
}

const TYPE_VALUE = {
  fractional: () => ({ _type: 'f64' }),
  integer: () => ({ _type: 's32', type: 'type_s32' }),
  bool: () => ({ _type: 'bool' }), // unproven
  string: () => ({ _type: 'string' }), // unproven
};

// keep global_private in step with `define var <type> Name` lines, keeping saved values
export function syncVariables(comp, script) {
  const old = new Map((comp.global_private || []).map((g) => [g.name, g]));
  const vars = [];
  const problems = [];
  for (const m of script.matchAll(/^\s*define\s+var\s+(\w+)\s+(\w+)/gm)) {
    const [, type, name] = m;
    if (!TYPE_VALUE[type]) { problems.push(`Unknown type "${type}" for ${name}.`); continue; }
    const prev = old.get(name);
    vars.push(prev || { name, data_value: TYPE_VALUE[type]() });
  }
  comp.global_private = vars;
  if (!comp.global_inputs) comp.global_inputs = [];
  if (!comp.global_outputs) comp.global_outputs = [];
  return problems;
}

// light checks: braces, names of parts used, assignment direction
export function lintScript(script, aliases) {
  const out = [];
  let depth = 0;
  const lines = script.split('\n');
  const defined = new Set([...script.matchAll(/define\s+\w+\s+\w+\s+(\w+)/g)].map((m) => m[1]));
  lines.forEach((raw, i) => {
    const line = raw.replace(/#.*/, '');
    for (const ch of line) { if (ch === '{') depth++; if (ch === '}') depth--; }
    if (depth < 0) { out.push(`Line ${i + 1}: extra }`); depth = 0; }
    for (const m of line.matchAll(/\b(in|out)\s+([A-Za-z_]\w*)\.(\w+)/g)) {
      if (!aliases.has(m[2])) out.push(`Line ${i + 1}: no part named "${m[2]}" on this build.`);
      else if (!aliases.get(m[2]).has(m[3])) out.push(`Line ${i + 1}: ${m[2]} has no channel "${m[3]}".`);
    }
    if (!/^\s*define\b/.test(line)) for (const m of line.matchAll(/\bvar\s+([A-Za-z_]\w*)/g)) if (!defined.has(m[1])) out.push(`Line ${i + 1}: "${m[1]}" is not defined (add: define var fractional ${m[1]}).`);
  });
  if (depth > 0) out.push(`Missing ${depth} closing }`);
  if (!/\bon_tick\b/.test(script)) out.push('No on_tick block: nothing will run.');
  return out;
}

export function openMcEditor({ comp, cr, v, catalog, onSave }) {
  const parts = cr.parts(v);
  const aliases = new Map();
  const refName = (c) => { const d = catalog.get(c._did); return c.user_defined_alias || (d ? d.defaultAlias : c._did); };
  const allParts = [...parts, ...v.grids.filter((g) => g.origin).flatMap((g) => g.components)];
  for (const c of allParts) {
    const d = catalog.get(c._did);
    const n = refName(c);
    const set = aliases.get(n) || new Set();
    for (const x of (d && d.dataDescriptors) || []) set.add(x.name);
    aliases.set(n, set);
  }
  const ta = h('textarea', { spellcheck: 'false', wrap: 'off' });
  const pre = h('pre');
  const gutter = h('div', { class: 'gutter' });
  const errs = h('div', { class: 'code-errors' });
  ta.value = comp.script || 'on_tick\n{\n\t\n}\n';
  const redraw = () => {
    pre.innerHTML = highlight(ta.value);
    const n = ta.value.split('\n').length;
    gutter.innerHTML = Array.from({ length: n }, (_, i) => i + 1).join('<br>');
    const issues = lintScript(ta.value, aliases);
    errs.textContent = issues.slice(0, 4).join('  ·  ') + (issues.length > 4 ? `  (+${issues.length - 4} more)` : '');
  };
  ta.addEventListener('input', redraw);
  ta.addEventListener('scroll', () => { pre.scrollTop = ta.scrollTop; pre.scrollLeft = ta.scrollLeft; gutter.scrollTop = ta.scrollTop; });
  const insert = (text) => {
    const s = ta.selectionStart, e = ta.selectionEnd;
    ta.setRangeText(text, s, e, 'end');
    ta.focus(); redraw();
  };
  ta.addEventListener('keydown', (e) => {
    if (e.key === 'Tab') { e.preventDefault(); insert('\t'); }
    else if (e.key === 'Enter') {
      e.preventDefault();
      const before = ta.value.slice(0, ta.selectionStart);
      const cur = before.split('\n').pop();
      let ind = (cur.match(/^\t*/) || [''])[0];
      if (/\{\s*$/.test(cur)) ind += '\t';
      insert('\n' + ind);
    } else if (e.key === '}' ) {
      const before = ta.value.slice(0, ta.selectionStart);
      const cur = before.split('\n').pop();
      if (/^\t+$/.test(cur)) { e.preventDefault(); ta.setRangeText(cur.slice(1) + '}', ta.selectionStart - cur.length, ta.selectionStart, 'end'); redraw(); }
    }
    e.stopPropagation();
  });

  // side: parts with channels, snippets
  const filter = h('input', { type: 'text', placeholder: 'Find a part or channel', style: { height: '30px', padding: '0 8px', background: 'var(--panel2)', border: '1px solid var(--line)', borderRadius: 'var(--radius)', outline: 'none' } });
  const list = h('div');
  const drawList = () => {
    list.innerHTML = '';
    const q = filter.value.trim().toLowerCase();
    const seen = new Set();
    const withChans = allParts.filter((c) => { const d = catalog.get(c._did); return d && d.dataDescriptors.length && d.cls !== 'microcontroller'; });
    withChans.sort((a, b) => (b.user_defined_alias ? 1 : 0) - (a.user_defined_alias ? 1 : 0) || refName(a).localeCompare(refName(b)));
    for (const c of withChans) {
      const d = catalog.get(c._did);
      const nm = refName(c);
      if (seen.has(nm)) continue;
      seen.add(nm);
      const chans = d.dataDescriptors.filter((x) => !q || (nm + '.' + x.name).toLowerCase().includes(q) || d.name.toLowerCase().includes(q));
      if (!chans.length) continue;
      list.append(h('div', { style: { fontWeight: 600, margin: '8px 0 2px', fontSize: '12px' } }, nm, h('span', { style: { color: 'var(--dim)', fontWeight: 400 } }, ' · ' + d.name)));
      for (const x of chans) {
        const write = /input/.test(x.type || x.direction || '');
        list.append(h('div', { class: 'item', title: (write ? 'Write to it' : 'Read it') + ' (' + String(x.type || '').replace(/^type_/, '').replace(/_(input|output)$/, '') + ')', onclick: () => insert(write ? `in ${nm}.${x.name} = ` : `out ${nm}.${x.name}`) }, (write ? '✎ ' : '👁 ') + x.name));
      }
    }
    if (!withChans.length) list.append(h('div', { class: 'desc' }, 'No parts with channels on this build yet.'));
  };
  filter.addEventListener('input', drawList);
  filter.addEventListener('keydown', (e) => e.stopPropagation());
  const snippets = [
    ['New variable', 'define var fractional Name\n'],
    ['If / else', 'if (var Name >= 1.0)\n{\n\t\n}\nelse\n{\n\t\n}\n'],
    ['Number to text', 'to_fractional (x)'],
  ];
  const side = h('div', { class: 'code-side' }, h('div', { style: { fontWeight: 600 } }, 'Insert'), h('div', { class: 'btnrow' }, snippets.map(([l, t]) => h('button', { class: 'btn', onclick: () => insert(t) }, l))), filter, list);
  drawList();
  const body = h('div', { style: { display: 'flex', flexDirection: 'column', gap: '8px', height: '62vh' } },
    h('div', { class: 'code-wrap', style: { flex: 1, minHeight: 0 } }, h('div', { class: 'code-edit' }, gutter, pre, ta), side), errs,
    h('div', { class: 'desc' }, 'Read a part with "out Name.channel", write with "in Name.channel = value". Variables need a "define var fractional Name" line at the top.'));
  modal({ title: 'Program: ' + (comp.user_defined_alias || 'microcontroller'), wide: true, body, buttons: [{ label: 'Cancel' }, { label: 'Save program', primary: true, onClick: () => {
    const problems = syncVariables(comp, ta.value);
    comp.script = ta.value.endsWith('\n') ? ta.value : ta.value + '\n';
    onSave();
    if (problems.length) toast(problems[0], 'err', 5000);
  } }] });
  redraw();
  setTimeout(() => ta.focus(), 30);
}
