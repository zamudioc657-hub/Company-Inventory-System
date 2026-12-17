// Search from the top bar: pages, products, members and transactions in one box.
// Each kind is only asked for when the signed-in user may see it; the server checks it again.
import { get } from './api.js';
import { app } from './state.js';
import { html, raw, mount, $, money } from './util.js';
import { icon } from './icons.js';
import { openModal } from './ui.js';

const ask = async (path, params, key) => {
  try { return (await get(path, params))[key] || []; } catch (e) { return []; }
};

export function openSearch(pages) {
  const modal = openModal({
    title: 'Search',
    size: 'search',
    body: html`<div class="gs-box">${raw(icon('search', 18))}<input type="search" id="gs-q" placeholder="Search pages, products, members, transactions..." autocomplete="off" maxlength="60" aria-label="Search"></div><div class="gs-out" id="gs-out"></div>`,
    buttons: [],
  });
  const input = $('#gs-q', modal.el);
  const out = $('#gs-out', modal.el);
  let turn = 0;

  const row = (href, iconName, title, sub) => html`<a class="gs-row" href="${href}" data-go><span class="gs-ico">${raw(icon(iconName, 16))}</span><span class="gs-text"><strong>${title}</strong><small>${sub}</small></span></a>`;
  const group = (name, rows) => (rows.length ? html`<div class="gs-group">${name}</div>${rows}` : '');

  async function run() {
    const q = input.value.trim();
    const mine = ++turn;
    const pageRows = pages.filter((p) => !q || p.label.toLowerCase().includes(q.toLowerCase())).slice(0, 6)
      .map((p) => row(`#/${p.id}`, p.icon, p.label, 'Go to page'));
    if (q.length < 2) { mount(out, html`${group('Pages', pageRows)}<div class="gs-hint">Type at least 2 letters to search products, members and transactions.</div>`); return; }
    const [products, members, sales] = await Promise.all([
      app.can('inventory.view') ? ask('/api/products', { search: q, status: 'active' }, 'products') : [],
      app.can('members.view') ? ask('/api/members', { search: q }, 'members') : [],
      app.canAny('sales.view_all', 'sales.view_own') ? ask('/api/sales', { search: q, status: 'completed' }, 'sales') : [],
    ]);
    if (mine !== turn) return;  // a newer search is already on its way
    const found = [
      group('Pages', pageRows),
      group('Products', products.slice(0, 6).map((p) => row(`#/inventory?product=${p.id}`, 'box', p.name, `${p.sku} · ${p.quantity} ${p.unit} in stock`))),
      group('Members', members.slice(0, 6).map((m) => row(`#/members?id=${m.id}`, 'idcard', m.full_name, m.member_no))),
      group('Transactions', sales.slice(0, 5).map((s) => row(`#/history?open=${s.id}`, 'receipt', s.transaction_no, `${s.member_name || 'Walk-in'} · ${money(s.total)}`))),
    ];
    mount(out, found.some((f) => f !== '') ? html`${found}` : html`<div class="gs-hint">Nothing found for "${q}".</div>`);
  }

  let timer;
  input.addEventListener('input', () => { clearTimeout(timer); timer = setTimeout(run, 220); });
  input.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') { const first = $('[data-go]', out); if (first) first.click(); }
  });
  out.addEventListener('click', (e) => { if (e.target.closest('[data-go]')) modal.close(); });
  input.focus();
  run();
}
