import { get, post, put, del } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, num, money, dateOnly, dateTime, debounce, stockBadge } from '../util.js';
import { icon } from '../icons.js';
import { serverList, formModal, confirmDelete, toast, paginate, backButton, zoomable } from '../ui.js';
import { movementTable } from './inventory.js';
import { wirePhoto } from './members.js';

const logo = (s) => (s.photo ? html`<img class="avatar" src="${s.photo}" alt="">` : html`<span class="avatar ph">${raw(icon('truck'))}</span>`);

export async function render(container, query) {
  const manage = app.can('suppliers.manage');
  if (query && query.id) return renderProfile(container, query.id, manage);
  const filters = { search: '', status: '' };
  let list = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('truck'))} Suppliers</h1>
      <span class="sub" id="sup-count"></span>
      <div class="actions">${manage ? html`<button class="btn btn-primary" id="add" type="button">${raw(icon('plus'))} Add supplier</button>` : ''}</div>
    </div>
    <div class="filters">
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="s-search" placeholder="Search by supplier, contact person or email..."></div>
      <select id="s-status"><option value="">All statuses</option><option value="active">Active</option><option value="inactive">Inactive</option></select>
    </div>
    <div class="card flush"><div class="card-body table-wrap" id="sup-table"></div></div>`);

  const drawTable = (list) => list.length ? html`
      <table class="list">
        <thead><tr><th>ID</th><th>Supplier</th><th>Contact person</th><th>Contact number</th><th>Email</th><th class="num">Products</th><th>Registered</th><th>Status</th><th></th></tr></thead>
        <tbody>${list.map((s) => html`
          <tr class="clickable ${s.status === 'inactive' ? 'dim' : ''}" data-id="${s.id}">
            <td>${s.id}</td>
            <td><span class="name-cell">${logo(s)}<span><strong>${s.name}</strong><div class="sub muted">${s.address}</div></span></span></td>
            <td>${s.contact_person}</td><td class="nowrap">${s.phone}</td><td>${s.email}</td>
            <td class="num">${num(s.product_count)}</td>
            <td>${dateOnly(s.registered_at)}</td>
            <td>${s.status === 'active' ? html`<span class="badge ok">Active</span>` : html`<span class="badge muted">Inactive</span>`}</td>
            <td class="actions">
              <button class="btn btn-sm btn-icon" data-act="view" title="View">${raw(icon('eye'))}</button>
              ${manage ? html`<button class="btn btn-sm btn-icon" data-act="edit" title="Edit">${raw(icon('edit'))}</button>
                <button class="btn btn-sm btn-icon btn-danger" data-act="delete" title="Delete">${raw(icon('trash'))}</button>` : ''}
            </td>
          </tr>`)}</tbody>
      </table>` : html`<div class="empty">No suppliers found.</div>`;
  const load = serverList($('#sup-table', container), '/api/suppliers', 'suppliers', filters, drawTable, (rows, total) => {
    list = rows;
    $('#sup-count', container).textContent = `${total} suppliers`;
  });

  $('#sup-table', container).addEventListener('click', async (e) => {
    const row = e.target.closest('tr[data-id]');
    if (!row) return;
    const s = list.find((x) => String(x.id) === row.dataset.id);
    const act = e.target.closest('[data-act]');
    const action = act ? act.dataset.act : 'view';
    if (action === 'view') { location.hash = `#/suppliers?id=${s.id}`; return; }
    if (action === 'edit') return supplierForm(s, load);
    const deleted = await confirmDelete({
      title: 'Delete supplier',
      message: html`<p style="margin:0">Delete <strong>${s.name}</strong>?</p><p class="muted">Suppliers that still have products cannot be deleted. Mark them as inactive instead. A deleted supplier goes to the Recycle Bin.</p>`,
      request: (pin) => del(`/api/suppliers/${s.id}`, { pin }),
    });
    if (deleted) { toast('Supplier deleted. It is in the Recycle Bin.', 'ok'); load(); }
  });

  $('#s-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); load(); }));
  $('#s-status', container).addEventListener('change', (e) => { filters.status = e.target.value; load(); });
  const add = $('#add', container);
  if (add) add.addEventListener('click', () => supplierForm(null, load));
  await load();
}

function supplierForm(s, done) {
  s = s || { name: '', contact_person: '', phone: '', email: '', address: '', status: 'active', photo: '' };
  formModal({
    title: s.id ? 'Edit supplier' : 'Add supplier',
    size: 'wide',
    body: html`
      <div class="form-grid">
        <div class="field full"><label>Supplier name <span class="req">*</span></label><input type="text" name="name" value="${s.name}" maxlength="120" required></div>
        <div class="field"><label>Contact person</label><input type="text" name="contact_person" value="${s.contact_person}" maxlength="100"></div>
        <div class="field"><label>Contact number</label><input type="text" name="phone" value="${s.phone}" maxlength="40"></div>
        <div class="field"><label>Email address</label><input type="email" name="email" value="${s.email}" maxlength="120"></div>
        <div class="field"><label>Status</label><select name="status"><option value="active" ${s.status === 'active' ? 'selected' : ''}>Active</option><option value="inactive" ${s.status === 'inactive' ? 'selected' : ''}>Inactive</option></select></div>
        <div class="field full"><label>Business address</label><input type="text" name="address" value="${s.address}" maxlength="255"></div>
        <div class="field full"><label>Supplier picture</label>
          <div class="img-edit">
            <div id="img-preview"></div>
            <div><input type="file" id="img-file" accept="image/png,image/jpeg,image/gif,image/webp"> <button type="button" class="btn btn-sm hidden" id="img-clear">Remove</button>
              <div class="hint">Logo or photo. PNG, JPG, GIF or WEBP, up to 2 MB. Optional.</div></div>
            <input type="hidden" name="photo" value="${s.photo || ''}">
          </div></div>
      </div>`,
    onOpen: (el) => wirePhoto(el, '/api/suppliers/uploads'),
    onSubmit: async (v) => {
      if (s.id) await put(`/api/suppliers/${s.id}`, v);
      else await post('/api/suppliers', v);
      toast('Supplier saved.', 'ok');
      await done();
    },
  });
}

// ---------------------------------------------------------------- company profile page
async function renderProfile(container, id, manage) {
  let s;
  try { s = await get(`/api/suppliers/${id}`); } catch (e) {
    mount(container, html`<div class="notice bad">${e.message}</div><p>${backButton('#/suppliers', 'Back to suppliers')}</p>`);
    return;
  }
  const delivered = s.deliveries.filter((d) => d.type === 'restock');
  const units = delivered.reduce((a, d) => a + d.change, 0);
  const low = s.products.filter((p) => p.stock_status === 'low_stock').length;
  const out = s.products.filter((p) => p.stock_status === 'out_of_stock').length;
  const filters = { products: '', deliveries: '' };

  mount(container, html`
    <div class="page-head">${backButton('#/suppliers', 'Back to suppliers')}
      <h1>${raw(icon('truck'))} ${s.name}</h1>
      <span class="sub">${s.status === 'active' ? 'Active supplier' : 'Inactive supplier'}</span>
      <div class="actions">${manage ? html`<button class="btn btn-primary" id="s-edit" type="button">${raw(icon('edit'))} Edit supplier</button>` : ''}</div>
    </div>
    <div class="card"><div class="card-body detail-top">
      ${s.photo ? zoomable(s.photo, s.name, 'thumb avatar-big', 'big') : html`<div class="thumb ph avatar-big">${raw(icon('truck'))}</div>`}
      <dl class="kv" style="flex:1">
        <dt>Supplier ID</dt><dd>${s.id}</dd><dt>Contact person</dt><dd>${s.contact_person || '-'}</dd>
        <dt>Contact number</dt><dd>${s.phone || '-'}</dd><dt>Email address</dt><dd>${s.email || '-'}</dd>
        <dt>Business address</dt><dd>${s.address || '-'}</dd><dt>Supplier since</dt><dd>${dateOnly(s.registered_at)}</dd>
      </dl>
    </div></div>
    <div class="stats">
      <div class="stat"><div class="ico">${raw(icon('box'))}</div><div><div class="val">${num(s.products.length)}</div><div class="lbl">Products supplied</div></div></div>
      <div class="stat"><div class="ico">${raw(icon('download'))}</div><div><div class="val">${num(units)}</div><div class="lbl">Units delivered (${num(delivered.length)} deliveries)</div></div></div>
      <div class="stat"><div class="ico">${raw(icon('alert'))}</div><div><div class="val">${num(low)} / ${num(out)}</div><div class="lbl">Low stock / out of stock</div></div></div>
      <div class="stat"><div class="ico">${raw(icon('calendar'))}</div><div><div class="val">${delivered.length ? dateOnly(delivered[0].created_at) : '-'}</div><div class="lbl">Last delivery</div></div></div>
    </div>
    <h3 class="section-title">Products supplied</h3>
    <div class="filters"><div class="searchbox grow">${raw(icon('search'))}<input type="text" data-f="products" placeholder="Search products..."></div></div>
    <div class="card flush"><div class="card-body table-wrap" id="sp-products"></div></div>
    <h3 class="section-title">Recent deliveries and opening stock</h3>
    <div class="filters"><div class="searchbox grow">${raw(icon('search'))}<input type="text" data-f="deliveries" placeholder="Search by product, reason or user..."></div></div>
    <div class="card flush"><div class="card-body table-wrap" id="sp-deliveries"></div></div>`);

  // paginate() listens on the box it is given, so every redraw gets a fresh box
  const box = (id) => { const b = document.createElement('div'); $(id, container).replaceChildren(b); return b; };
  function draw() {
    const pq = filters.products.toLowerCase(), dq = filters.deliveries.toLowerCase();
    const products = s.products.filter((p) => !pq || `${p.name} ${p.sku}`.toLowerCase().includes(pq));
    paginate(box('#sp-products'), products, (rows) => (rows.length ? html`<table class="list">
      <thead><tr><th>Product</th><th>Code</th><th class="num">In stock</th><th class="num">Min.</th><th class="num">Price</th><th>Status</th></tr></thead>
      <tbody>${rows.map((p) => html`<tr class="${p.stock_status === 'out_of_stock' ? 'oos-row' : ''}"><td><strong>${p.name}</strong></td><td class="mono">${p.sku}</td><td class="num">${num(p.quantity)} ${p.unit}</td><td class="num">${num(p.min_stock)}</td><td class="num">${money(p.selling_price)}</td><td>${stockBadge(p.stock_status)}</td></tr>`)}</tbody></table>` : html`<div class="empty">No products.</div>`), 10);
    const deliveries = s.deliveries.filter((d) => !dq || `${d.product_name} ${d.sku} ${d.reason} ${d.user}`.toLowerCase().includes(dq));
    paginate(box('#sp-deliveries'), deliveries, (rows) => movementTable(rows, true), 10);
  }
  container.addEventListener('input', debounce((e) => {
    if (!e.target.dataset.f) return;
    filters[e.target.dataset.f] = e.target.value.trim();
    draw();
  }, 150));
  const edit = $('#s-edit', container);
  if (edit) edit.addEventListener('click', () => supplierForm(s, () => renderProfile(container, id, manage)));
  draw();
}