// Recycle Bin: everything that was deleted, until someone restores it or deletes it for good.
// It is shown as a tab of System Settings; the #/recycle address still opens it on its own.
import { get, post, del } from '../api.js';
import { html, raw, mount, $, dateTime, debounce } from '../util.js';
import { icon } from '../icons.js';
import { confirmDialog, confirmDelete, toast, paginate, backButton } from '../ui.js';

const KINDS = { category: 'Category', subcategory: 'Subcategory', supplier: 'Supplier', product: 'Product', member: 'Member', user: 'User account', service: 'Service', rental_asset: 'Rental equipment', customer_equipment: "Customer's equipment" };

// "embedded": inside another page, which already has its own heading
export async function render(container, params, { embedded = false } = {}) {
  let items = [];
  const filters = { search: '', kind: '' };

  mount(container, html`
    ${embedded ? html`<p><strong id="bin-count"></strong></p>` : html`<div class="page-head">
      ${backButton()}
      <h1>${raw(icon('restore'))} Recycle Bin</h1>
      <span class="sub" id="bin-count"></span>
    </div>`}
    <p class="muted" style="margin-top:0">Deleted records stay here. Restore one to put it back exactly as it was, or delete it for good (this asks for your PIN and cannot be undone).</p>
    <div class="filters">
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" data-f="search" placeholder="Search deleted records..."></div>
      <select data-f="kind"><option value="">All kinds</option>${Object.entries(KINDS).map(([code, label]) => html`<option value="${code}">${label}</option>`)}</select>
    </div>
    <div class="card flush"><div class="card-body table-wrap" id="bin-table"></div></div>`);

  const fail = (e) => toast(e.message, 'bad');

  async function load() {
    items = (await get('/api/recycle-bin')).items;
    draw();
  }

  function draw() {
    const q = filters.search.toLowerCase();
    const shown = items.filter((i) => (!filters.kind || i.entity === filters.kind)
      && (!q || `${i.label} ${i.detail}`.toLowerCase().includes(q)));
    $('#bin-count', container).textContent = `${items.length} item${items.length === 1 ? '' : 's'}`;
    // paginate() listens on the box it is given, so every redraw gets a fresh box
    const box = document.createElement('div');
    $('#bin-table', container).replaceChildren(box);
    paginate(box, shown, (rows) => (rows.length ? html`<table class="list">
      <thead><tr><th>Kind</th><th>Name</th><th>Details</th><th>Deleted by</th><th>Deleted on</th><th></th></tr></thead>
      <tbody>${rows.map((i) => html`<tr data-id="${i.id}">
        <td>${KINDS[i.entity] || i.entity}</td><td><strong>${i.label}</strong></td><td class="mono">${i.detail}</td>
        <td>${i.deleted_by || '-'}</td><td class="nowrap">${dateTime(i.deleted_at)}</td>
        <td class="actions"><button class="btn btn-sm" type="button" data-act="restore">${raw(icon('restore'))} Restore</button>
          <button class="btn btn-sm btn-icon btn-danger" type="button" data-act="purge" title="Delete for good" aria-label="Delete for good">${raw(icon('trash'))}</button></td>
      </tr>`)}</tbody></table>` : html`<div class="empty">${items.length ? 'Nothing matches.' : 'The Recycle Bin is empty.'}</div>`), 10);
  }

  async function restore(item) {
    const ok = await confirmDialog({
      title: 'Restore',
      message: html`<p style="margin:0">Restore <strong>${item.label}</strong> (${KINDS[item.entity] || item.entity})?</p>`,
      confirmLabel: 'Restore',
    });
    if (!ok) return;
    await post(`/api/recycle-bin/${item.id}/restore`);
    toast('Restored.', 'ok');
    await load();
  }

  async function purge(item) {
    const gone = await confirmDelete({
      title: 'Delete for good',
      message: html`<p style="margin:0">Delete <strong>${item.label}</strong> for good?</p><p class="muted">It will no longer be possible to restore it.</p>`,
      request: (pin) => del(`/api/recycle-bin/${item.id}`, { pin }),
    });
    if (gone) { toast('Deleted for good.', 'ok'); await load(); }
  }

  $('#bin-table', container).addEventListener('click', (e) => {
    const act = e.target.closest('[data-act]');
    if (!act) return;
    const item = items.find((i) => String(i.id) === act.closest('tr').dataset.id);
    (act.dataset.act === 'restore' ? restore(item) : purge(item)).catch(fail);
  });
  container.addEventListener('input', debounce((e) => {
    if (!e.target.dataset.f) return;
    filters[e.target.dataset.f] = e.target.value.trim();
    draw();
  }, 150));
  await load();
}
