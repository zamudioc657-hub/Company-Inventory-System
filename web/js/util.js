// Small helpers shared by every page.

const ESC = { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' };
export const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ESC[c]);

// Markup that is already safe (built by html`` or icon()). Everything else gets escaped.
export class Raw {
  constructor(s) { this.s = s; }
  toString() { return this.s; }
}
export const raw = (s) => new Raw(s);

const part = (v) => {
  if (v instanceof Raw) return v.s;
  if (Array.isArray(v)) return v.map(part).join('');
  if (v === false || v === null || v === undefined) return '';
  return esc(v);
};

// html`<td>${name}</td>` escapes values automatically; nested html`` results and raw() pass through.
export function html(strings, ...values) {
  let out = '';
  strings.forEach((s, i) => {
    out += s;
    if (i < values.length) out += part(values[i]);
  });
  return new Raw(out);
}

export function mount(el, content) {
  el.innerHTML = content instanceof Raw ? content.s : esc(content);
  return el;
}

export const $ = (sel, root = document) => root.querySelector(sel);
export const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));

export function debounce(fn, ms = 250) {
  let t;
  return (...a) => { clearTimeout(t); t = setTimeout(() => fn(...a), ms); };
}

// ---- numbers and dates ----
export const state = { currency: '$' };

export function money(n) {
  const v = Number(n || 0);
  const s = Math.abs(v).toLocaleString('en-US', { minimumFractionDigits: 2, maximumFractionDigits: 2 });
  return (v < 0 ? '-' : '') + state.currency + s;
}
export const num = (n) => Number(n || 0).toLocaleString('en-US');

const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

// "2026-11-24 09:05:18" -> "Nov 24, 2026 9:05 AM". Parsed by hand so time zones never shift it.
// "Active now", or how long a user has been away
export function presence(online, lastSeen) {
  if (online) return 'Active now';
  if (!lastSeen) return 'Offline';
  const minutes = Math.max(1, Math.floor((Date.now() - new Date(lastSeen.replace(' ', 'T'))) / 60000));
  if (minutes < 60) return `Offline for ${minutes} min`;
  if (minutes < 60 * 24) return `Offline for ${Math.floor(minutes / 60)} hr`;
  const days = Math.floor(minutes / (60 * 24));
  return `Offline for ${days} day${days > 1 ? 's' : ''}`;
}

export function dateTime(s) {
  if (!s) return '';
  const m = /^(\d{4})-(\d{2})-(\d{2})(?: (\d{2}):(\d{2}))?/.exec(s);
  if (!m) return s;
  let out = `${MONTHS[+m[2] - 1]} ${+m[3]}, ${m[1]}`;
  if (m[4] !== undefined) {
    const h = +m[4];
    out += ` ${((h + 11) % 12) + 1}:${m[5]} ${h < 12 ? 'AM' : 'PM'}`;
  }
  return out;
}
export const dateOnly = (s) => (s ? dateTime(String(s).slice(0, 10)) : '');

export function isoToday() {
  const d = new Date();
  return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`;
}
export function addDays(iso, n) {
  const [y, m, d] = iso.split('-').map(Number);
  const dt = new Date(y, m - 1, d + n);
  return `${dt.getFullYear()}-${String(dt.getMonth() + 1).padStart(2, '0')}-${String(dt.getDate()).padStart(2, '0')}`;
}
export const monthStart = (iso) => iso.slice(0, 8) + '01';

export function periodPreset(name) {
  const today = isoToday();
  switch (name) {
    case 'today': return [today, today];
    case '7d': return [addDays(today, -6), today];
    case '30d': return [addDays(today, -29), today];
    case 'month': return [monthStart(today), today];
    case '90d': return [addDays(today, -89), today];
    case 'year': return [today.slice(0, 4) + '-01-01', today];
    default: return [addDays(today, -29), today];
  }
}

export function formValues(form) {
  const out = {};
  new FormData(form).forEach((v, k) => { out[k] = typeof v === 'string' ? v.trim() : v; });
  return out;
}

export const stockBadge = (status) => {
  if (status === 'out_of_stock') return html`<span class="badge out stock-out">Out of Stock</span>`;
  if (status === 'low_stock') return html`<span class="badge low">Low Stock</span>`;
  return html`<span class="badge ok">In Stock</span>`;
};

export function plural(n, one, many) { return `${num(n)} ${n === 1 ? one : many || one + 's'}`; }
