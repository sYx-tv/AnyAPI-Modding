// Small DOM helpers: element builder, modals, toasts, context menus.
export function h(tag, attrs, ...kids) {
  const el = document.createElement(tag);
  if (attrs) for (const [k, v] of Object.entries(attrs)) {
    if (v === undefined || v === null || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k === 'style' && typeof v === 'object') Object.assign(el.style, v);
    else if (k.startsWith('on')) el.addEventListener(k.slice(2).toLowerCase(), v);
    else if (k === 'html') el.innerHTML = v;
    else el.setAttribute(k, v === true ? '' : v);
  }
  for (const k of kids.flat(Infinity)) if (k !== null && k !== undefined && k !== false) el.append(k.nodeType ? k : document.createTextNode(String(k)));
  return el;
}
export const $ = (s, r = document) => r.querySelector(s);
export const $$ = (s, r = document) => [...r.querySelectorAll(s)];
export const icon = (name) => h('i', { class: 'ic ic-' + name });

let modalStack = [];
export function modal({ title, body, buttons = [], wide = false, onClose }) {
  const root = document.getElementById('modalRoot');
  const close = (val) => { bd.remove(); modalStack = modalStack.filter((m) => m !== entry); if (onClose) onClose(val); };
  const foot = buttons.length ? h('footer', null, buttons.map((b) => h('button', { class: 'btn' + (b.primary ? ' primary' : '') + (b.danger ? ' danger' : ''), onclick: () => { const r = b.onClick ? b.onClick() : undefined; if (r !== false) close(b.value); } }, b.label))) : null;
  const m = h('div', { class: 'modal' + (wide ? ' wide' : '') }, h('header', null, title, h('span', { class: 'x', onclick: () => close(null), title: 'Close (Esc)' }, '×')), h('div', { class: 'content' }, body), foot);
  const bd = h('div', { class: 'backdrop', onmousedown: (e) => { if (e.target === bd) close(null); } }, m);
  root.append(bd);
  const entry = { close, el: m };
  modalStack.push(entry);
  return entry;
}
export function topModal() { return modalStack[modalStack.length - 1]; }
export function confirmBox(title, text, okLabel = 'OK', danger = false) {
  return new Promise((res) => modal({ title, body: h('div', { style: { lineHeight: 1.6 } }, text), buttons: [{ label: 'Cancel', value: false }, { label: okLabel, primary: !danger, danger, value: true }], onClose: (v) => res(!!v) }));
}
export function promptBox(title, label, value, okLabel = 'OK') {
  return new Promise((res) => {
    const inp = h('input', { type: 'text', value: value || '', style: { width: '100%', height: '34px', padding: '0 10px', background: 'var(--panel2)', border: '1px solid var(--line)', borderRadius: 'var(--radius)', outline: 'none' } });
    let result = null;
    const m = modal({ title, body: h('div', null, h('div', { style: { marginBottom: '8px', color: 'var(--dim)' } }, label), inp), buttons: [{ label: 'Cancel' }, { label: okLabel, primary: true, onClick: () => { result = inp.value.trim(); } }], onClose: () => res(result) });
    inp.addEventListener('keydown', (e) => { if (e.key === 'Enter') { result = inp.value.trim(); m.close(); } });
    setTimeout(() => { inp.focus(); inp.select(); }, 10);
  });
}
export function toast(text, kind = '', ms = 3200) {
  const t = h('div', { class: 'toast ' + kind }, text);
  document.getElementById('toasts').append(t);
  setTimeout(() => t.remove(), ms);
}
let openMenu = null;
export function contextMenu(x, y, items) {
  if (openMenu) openMenu.remove();
  const m = h('div', { class: 'menu', style: { left: x + 'px', top: y + 'px' } }, items.map((it) => it === '-' ? h('div', { class: 'sep' }) : h('div', { class: 'mi', onclick: () => { m.remove(); openMenu = null; it.run(); } }, it.icon ? icon(it.icon) : null, it.label, it.key ? h('span', { class: 'k' }, it.key) : null)));
  document.body.append(m);
  const r = m.getBoundingClientRect();
  if (r.right > innerWidth) m.style.left = (innerWidth - r.width - 6) + 'px';
  if (r.bottom > innerHeight) m.style.top = (innerHeight - r.height - 6) + 'px';
  openMenu = m;
  setTimeout(() => document.addEventListener('mousedown', function off(e) { if (!m.contains(e.target)) { m.remove(); if (openMenu === m) openMenu = null; document.removeEventListener('mousedown', off); } }), 0);
}
