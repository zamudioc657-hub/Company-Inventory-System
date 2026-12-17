import { get, post, put, del, qs } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, money, num, dateTime, stockBadge, debounce, esc } from '../util.js';
import { icon } from '../icons.js';
import { openModal, formModal, confirmDialog, confirmDelete, toast, downloadUrl, zoomable, paginate, leaveTo } from '../ui.js';
import { productTile, hoverButton } from '../tiles.js';

const UNITS = ['pc', 'box', 'pack', 'set', 'bottle', 'case', 'roll', 'pair', 'kg', 'lb'];
const MOVE_LABEL = { initial: 'Opening stock', restock: 'Stock in', adjustment: 'Adjustment', sale: 'Sale', void_return: 'Void return' };

export async function render(container, query) {
  const manage = app.can('inventory.manage');
  const filters = {
    search: '',
    category_id: query.category || '',
    subcategory_id: query.subcategory || '',
    inventory_type: '',
    stock: query.stock || '',
    status: 'active',
    sort: 'name',
    dir: 'asc',
  };
  let tab = 'products';
  let categories = [];
  let types = [];
  let suppliers = [];
  let products = [];

  if (app.can('categories.view')) {
    const catData = await get('/api/categories');
    categories = catData.categories;
    types = catData.inventory_types || [];  // an older program version does not send these yet
  }
  const subsOf = (categoryId) => (categories.find((c) => String(c.id) === String(categoryId)) || {}).subcategories || [];
  if (app.can('suppliers.view')) suppliers = (await get('/api/suppliers')).suppliers;

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('box'))} Inventory</h1>
      <span class="sub" id="inv-count"></span>
      <div class="actions">
        ${app.can('reports.export') ? html`<button class="btn" id="export-btn" type="button">${raw(icon('download'))} Export CSV</button>` : ''}
        ${manage ? html`<button class="btn btn-primary" id="add-btn" type="button">${raw(icon('plus'))} Add product</button>` : ''}
      </div>
    </div>
    <div class="seg"><button type="button" data-tab="products" class="active">Products</button><button type="button" data-tab="movements">Stock movements</button></div>
    <div id="tab-products">
      <div class="filters">
        <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="f-search" placeholder="Search by product name or code..."></div>
        ${types.length ? html`<select id="f-type"><option value="">All inventory types</option>${types.map((t) => html`<option value="${t.code}">${t.label}</option>`)}</select>` : ''}
        <select id="f-category"><option value="">All categories</option>${categories.map((c) => html`<option value="${c.id}" ${String(c.id) === String(filters.category_id) ? 'selected' : ''}>${c.name}</option>`)}</select>
        <select id="f-subcategory"></select>
        <select id="f-stock">
          <option value="">Any stock level</option>
          <option value="in_stock">In stock</option>
          <option value="low_stock">Low stock</option>
          <option value="out_of_stock">Out of stock</option>
        </select>
        ${manage ? html`<select id="f-status"><option value="active">Active products</option><option value="archived">Archived products</option><option value="all">Active + archived</option></select>` : ''}
        <select id="f-sort" title="Sort by">
          <option value="name">Sort: Name</option><option value="sku">Sort: Product code</option><option value="quantity">Sort: Quantity</option>
          <option value="price">Sort: Price</option><option value="date">Sort: Date added</option>
        </select>
        <button class="btn" id="f-dir" type="button" title="Change sort direction">A &rarr; Z</button>
      </div>
      <div id="inv-table"></div>
    </div>
    <div id="tab-movements" class="hidden"><div class="card flush"><div class="card-body table-wrap" id="mov-table"></div></div></div>`);

  $('#f-stock', container).value = filters.stock;

  // the subcategory list follows the chosen category and is hidden when it has none
  function drawSubcategoryFilter() {
    const sel = $('#f-subcategory', container);
    const subs = subsOf(filters.category_id);
    if (!subs.some((s) => String(s.id) === String(filters.subcategory_id))) filters.subcategory_id = '';
    mount(sel, html`<option value="">All subcategories</option>${subs.map((s) => html`<option value="${s.id}" ${String(s.id) === String(filters.subcategory_id) ? 'selected' : ''}>${s.name}</option>`)}`);
    sel.classList.toggle('hidden', subs.length === 0);
  }
  drawSubcategoryFilter();

  // ---------------------------------------------------------------- list
  async function load() {
    const data = await get('/api/products', filters);
    products = data.products;
    $('#inv-count', container).textContent = `${num(data.count)} product${data.count === 1 ? '' : 's'}`;
    drawTable();
  }

  // one picture card per product; the buttons show when the mouse is over the picture
  function actionsFor(p) {
    return html`${hoverButton('view', 'View details', 'eye')}
      ${manage ? hoverButton('edit', 'Edit', 'edit') : ''}
      ${app.can('stock.adjust') && p.status === 'active' ? hoverButton('adjust', 'Adjust stock', 'adjust') : ''}
      ${manage && p.status === 'active' ? hoverButton('archive', 'Archive', 'archive') : ''}
      ${manage && p.status === 'archived' ? hoverButton('restore', 'Restore', 'restore') : ''}
      ${manage ? hoverButton('delete', 'Delete', 'trash', 'btn-danger') : ''}`;
  }

  function drawTable() {
    const el = $('#inv-table', container);
    if (!products.length) {
      mount(el, html`<div class="empty">No products match your search.</div>`);
      return;
    }
    // paginate() listens on the box it is given, so every redraw gets a fresh box
    const box = document.createElement('div');
    el.replaceChildren(box);
    paginate(box, products, (rows) => html`<div class="tiles">${rows.map((p) => productTile(p, actionsFor(p)))}</div>`, 12);
  }

  $('#inv-table', container).addEventListener('click', (e) => {
    const row = e.target.closest('.tile[data-id]');
    if (!row) return;
    const p = products.find((x) => String(x.id) === row.dataset.id);
    const act = e.target.closest('[data-act]');
    const action = act ? act.dataset.act : 'view';
    if (action === 'view') showProductDetails(p.id);
    else if (action === 'edit') editProduct(p);
    else if (action === 'adjust') adjustStock(p);
    else if (action === 'archive') archive(p);
    else if (action === 'restore') restore(p);
    else if (action === 'delete') remove(p);
  });

  // ---------------------------------------------------------------- filters
  const reload = () => load().catch((e) => toast(e.message, 'bad'));
  $('#f-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); reload(); }));
  $('#f-category', container).addEventListener('change', (e) => { filters.category_id = e.target.value; filters.subcategory_id = ''; drawSubcategoryFilter(); reload(); });
  $('#f-subcategory', container).addEventListener('change', (e) => { filters.subcategory_id = e.target.value; reload(); });
  const typeSel = $('#f-type', container);
  if (typeSel) typeSel.addEventListener('change', (e) => { filters.inventory_type = e.target.value; reload(); });
  $('#f-stock', container).addEventListener('change', (e) => { filters.stock = e.target.value; reload(); });
  const statusSel = $('#f-status', container);
  if (statusSel) statusSel.addEventListener('change', (e) => { filters.status = e.target.value; reload(); });
  $('#f-sort', container).addEventListener('change', (e) => { filters.sort = e.target.value; reload(); });
  $('#f-dir', container).addEventListener('click', (e) => {
    filters.dir = filters.dir === 'asc' ? 'desc' : 'asc';
    e.currentTarget.innerHTML = filters.dir === 'asc' ? 'A &rarr; Z' : 'Z &rarr; A';
    reload();
  });

  const exportBtn = $('#export-btn', container);
  if (exportBtn) exportBtn.addEventListener('click', () => downloadUrl('/api/export/inventory'));
  const addBtn = $('#add-btn', container);
  if (addBtn) addBtn.addEventListener('click', () => editProduct(null));

  $$('.seg button', container).forEach((b) =>
    b.addEventListener('click', async () => {
      tab = b.dataset.tab;
      $$('.seg button', container).forEach((x) => x.classList.toggle('active', x === b));
      $('#tab-products', container).classList.toggle('hidden', tab !== 'products');
      $('#tab-movements', container).classList.toggle('hidden', tab !== 'movements');
      if (tab === 'movements') await loadMovements();
    }));

  async function loadMovements() {
    const el = $('#mov-table', container);
    mount(el, html`<div class="empty">Loading...</div>`);
    const data = await get('/api/movements');
    mount(el, movementTable(data.movements, true));
  }

  // ---------------------------------------------------------------- dialogs
  function productForm(p) {
    const isNew = !p;
    p = p || { name: '', sku: '', category_id: filters.category_id || '', subcategory_id: filters.subcategory_id || '', supplier_id: '', description: '', purchase_price: '', selling_price: '', min_stock: 5, unit: 'pc', quantity: 0, image: '' };
    return html`
      <div class="form-grid">
        <div class="field full"><label>Product name <span class="req">*</span></label><input type="text" name="name" value="${p.name}" maxlength="150" required></div>
        <div class="field"><label>Product code / SKU <span class="req">*</span></label><input type="text" name="sku" value="${p.sku}" maxlength="40" required style="text-transform:uppercase"></div>
        <div class="field"><label>Category <span class="req">*</span></label>
          <select name="category_id" required><option value="">Choose...</option>${categories.map((c) => html`<option value="${c.id}" ${String(c.id) === String(p.category_id) ? 'selected' : ''}>${c.name}</option>`)}</select></div>
        <div class="field" id="sub-field"><label>Subcategory</label>
          <select name="subcategory_id"></select></div>
        <div class="field"><label>Supplier</label>
          <select name="supplier_id"><option value="">None</option>${suppliers.filter((s) => s.status === 'active' || String(s.id) === String(p.supplier_id)).map((s) => html`<option value="${s.id}" ${String(s.id) === String(p.supplier_id) ? 'selected' : ''}>${s.name}</option>`)}</select></div>
        <div class="field"><label>Unit of measurement <span class="req">*</span></label><input type="text" name="unit" value="${p.unit}" list="units" maxlength="20" required><datalist id="units">${UNITS.map((u) => html`<option value="${u}">`)}</datalist></div>
        <div class="field"><label>Purchase price <span class="req">*</span></label><input type="number" name="purchase_price" value="${p.purchase_price}" min="0" step="0.01" required></div>
        <div class="field"><label>Selling price <span class="req">*</span></label><input type="number" name="selling_price" value="${p.selling_price}" min="0" step="0.01" required></div>
        ${isNew ? html`<div class="field"><label>Initial quantity</label><input type="number" name="quantity" value="0" min="0" step="1"></div>` : ''}
        <div class="field"><label>Minimum stock level <span class="req">*</span></label><input type="number" name="min_stock" value="${p.min_stock}" min="0" step="1" required>
          <div class="hint">Shown as Low Stock at or below this number.</div></div>
        <div class="field full"><label>Description</label><textarea name="description" rows="2" maxlength="1000">${p.description}</textarea></div>
        <div class="field full"><label>Product image</label>
          <div class="img-edit">
            <div id="img-preview"></div>
            <div><input type="file" id="img-file" accept="image/png,image/jpeg,image/gif,image/webp"> <button type="button" class="btn btn-sm hidden" id="img-clear">Remove</button>
              <div class="hint">PNG, JPG, GIF or WEBP, up to 2 MB. Optional.</div></div>
            <input type="hidden" name="image" value="${p.image || ''}">
          </div></div>
      </div>`;
  }

  function wireImage(el) {
    const file = $('#img-file', el), hidden = $('input[name=image]', el), clear = $('#img-clear', el), prev = $('#img-preview', el);
    const showPreview = () => {
      const v = hidden.value;
      mount(prev, v ? zoomable(v, 'Product image', 'thumb preview', 'big') : html`<div class="thumb ph" style="width:64px;height:64px">${raw(icon('image'))}</div>`);
      clear.classList.toggle('hidden', !v);
    };
    showPreview();
    clear.addEventListener('click', () => { hidden.value = ''; file.value = ''; showPreview(); });
    file.addEventListener('change', () => {
      const f = file.files[0];
      if (!f) return;
      if (f.size > 2 * 1024 * 1024) { toast('That image is larger than 2 MB.', 'bad'); file.value = ''; return; }
      const reader = new FileReader();
      reader.onload = async () => {
        try {
          const res = await post('/api/uploads', { data: String(reader.result).split(',')[1] });
          hidden.value = res.path;
          showPreview();
        } catch (e) { toast(e.message, 'bad'); file.value = ''; }
      };
      reader.readAsDataURL(f);
    });
  }

  // the subcategory choices follow the selected category; the field is hidden when it has none
  function wireSubcategory(el, p) {
    const catSel = $('select[name=category_id]', el), subSel = $('select[name=subcategory_id]', el), field = $('#sub-field', el);
    const draw = (selected) => {
      const subs = subsOf(catSel.value);
      mount(subSel, html`<option value="">None</option>${subs.map((s) => html`<option value="${s.id}" ${String(s.id) === String(selected) ? 'selected' : ''}>${s.name}</option>`)}`);
      field.classList.toggle('hidden', subs.length === 0);
    };
    draw(p ? p.subcategory_id : filters.subcategory_id);
    catSel.addEventListener('change', () => draw(''));
  }

  function editProduct(p) {
    formModal({
      title: p ? `Edit product - ${p.name}` : 'Add product',
      size: 'wide',
      submitLabel: p ? 'Save changes' : 'Add product',
      body: productForm(p),
      onOpen: (el) => { wireImage(el); wireSubcategory(el, p); },
      onSubmit: async (v) => {
        const body = { ...v, category_id: Number(v.category_id), subcategory_id: v.subcategory_id ? Number(v.subcategory_id) : 0, supplier_id: v.supplier_id ? Number(v.supplier_id) : 0 };
        if (p) await put(`/api/products/${p.id}`, body);
        else await post('/api/products', body);
        toast(p ? 'Product updated.' : 'Product added.', 'ok');
        await reload();
      },
    });
  }

  function adjustStock(p) {
    formModal({
      title: `Adjust stock - ${p.name}`,
      size: 'narrow',
      submitLabel: 'Apply adjustment',
      body: html`
        <p style="margin-top:0">Currently in stock: <strong>${num(p.quantity)} ${p.unit}</strong></p>
        <div class="field"><label>Adjustment type</label>
          <div class="radio-row">
            <label><input type="radio" name="mode" value="add" checked> Stock in (add)</label>
            <label><input type="radio" name="mode" value="remove"> Stock out (remove)</label>
            <label><input type="radio" name="mode" value="set"> Set exact count</label>
          </div></div>
        <div class="field" style="margin-top:10px"><label>Quantity <span class="req">*</span></label><input type="number" name="quantity" min="0" step="1" required>
          <div class="hint" id="adj-preview"></div></div>
        <div class="field" style="margin-top:10px"><label>Reason <span class="req">*</span></label>
          <input type="text" name="reason" list="reasons" maxlength="255" required placeholder="e.g. Delivery received">
          <datalist id="reasons"><option value="Delivery received from supplier"><option value="Damaged item"><option value="Lost or missing"><option value="Physical count correction"><option value="Returned by customer"></datalist></div>`,
      onOpen: (el) => {
        const upd = () => {
          const mode = $('input[name=mode]:checked', el).value;
          const q = Number($('input[name=quantity]', el).value || 0);
          const after = mode === 'add' ? p.quantity + q : mode === 'remove' ? p.quantity - q : q;
          $('#adj-preview', el).textContent = `New stock level: ${num(after)} ${p.unit}`;
        };
        $$('input', el).forEach((i) => i.addEventListener('input', upd));
        upd();
      },
      onSubmit: async (v) => {
        const q = Number(v.quantity);
        const after = v.mode === 'add' ? p.quantity + q : v.mode === 'remove' ? p.quantity - q : q;
        const ok = await confirmDialog({
          title: 'Confirm stock change',
          message: html`<p style="margin:0">Change the stock of <strong>${p.name}</strong> from <strong>${num(p.quantity)}</strong> to <strong>${num(after)}</strong> ${p.unit}?</p><p class="muted">Reason: ${v.reason}. This is recorded in the stock history under your name.</p>`,
          confirmLabel: 'Yes, apply',
        });
        if (!ok) return false;
        await post(`/api/products/${p.id}/adjust`, { mode: v.mode, quantity: q, reason: v.reason });
        toast('Stock updated.', 'ok');
        await reload();
      },
    });
  }

  async function archive(p) {
    const ok = await confirmDialog({
      title: 'Archive product',
      message: html`<p style="margin:0">Archive <strong>${p.name}</strong>? It disappears from the inventory list and from new sales, but its history is kept. You can restore it later.</p>`,
      confirmLabel: 'Archive',
    });
    if (!ok) return;
    try { await post(`/api/products/${p.id}/archive`); toast('Product archived.', 'ok'); reload(); } catch (e) { toast(e.message, 'bad'); }
  }

  async function restore(p) {
    try { await post(`/api/products/${p.id}/restore`); toast('Product restored.', 'ok'); reload(); } catch (e) { toast(e.message, 'bad'); }
  }

  async function remove(p) {
    let message = '';
    const deleted = await confirmDelete({
      title: 'Delete product',
      message: html`<p style="margin:0">Delete <strong>${p.name}</strong>?</p><p class="muted">If this product has already been sold it is <strong>archived instead</strong>, so past sales and receipts stay correct (restore it from the Archived filter). Products that were never sold go to the Recycle Bin and can be restored from there.</p>`,
      request: async (pin) => { message = (await del(`/api/products/${p.id}`, { pin })).message; },
    });
    if (deleted) { toast(message, 'ok'); reload(); }
  }

  await load();
  if (query && query.product) await showProductDetails(Number(query.product));
}

// link: add a "View full details" button that opens the product in Inventory (for popups outside that page)
export async function showProductDetails(id, { link = false } = {}) {
  let p;
  try { p = await get(`/api/products/${id}`); } catch (e) { toast(e.message, 'bad'); return; }
  const modal = openModal({
    title: p.name,
    size: 'drawer',
    body: html`
      <dl class="kv">
          <dt>Product ID</dt><dd>${p.id}</dd>
          <dt>Product code / SKU</dt><dd class="mono">${p.sku}</dd>
          <dt>Category</dt><dd>${p.category}${p.subcategory ? html` &rsaquo; ${p.subcategory}` : ''}</dd>
          <dt>Supplier</dt><dd>${p.supplier_id && app.can('suppliers.view') ? html`<a href="#/suppliers?id=${p.supplier_id}" data-leave>${p.supplier}</a>` : (p.supplier || '-')}</dd>
          <dt>Description</dt><dd>${p.description || '-'}</dd>
      </dl>
      <dl class="kv" style="margin-top:14px">
        <dt>Available stock</dt><dd><strong>${num(p.quantity)}</strong> ${p.unit} &nbsp; ${p.status === 'archived' ? html`<span class="badge muted">Archived</span>` : stockBadge(p.stock_status)}</dd>
        <dt>Minimum stock level</dt><dd>${num(p.min_stock)} ${p.unit}</dd>
        ${p.purchase_price !== undefined ? html`<dt>Purchase price</dt><dd>${money(p.purchase_price)}</dd>` : ''}
        <dt>Selling price</dt><dd>${money(p.selling_price)}</dd>
        <dt>Date added</dt><dd>${dateTime(p.created_at)}</dd>
        <dt>Last updated</dt><dd>${dateTime(p.updated_at)}</dd>
      </dl>
      ${p.movements ? html`<h3 style="margin:16px 0 6px">Stock history</h3><div class="table-wrap" style="max-height:240px;overflow:auto">${movementTable(p.movements, false)}</div>` : ''}`,
    buttons: [
      ...(link && app.can('inventory.view') ? [{ label: 'View full details', kind: 'btn-primary', onClick: () => leaveTo(`#/inventory?product=${p.id}`) }] : []),
      { label: 'Close', onClick: (c) => c() },
    ],
  });
  modal.el.addEventListener('click', (e) => { if (e.target.closest('[data-leave]')) modal.close(); });
}

export function movementTable(list, showProduct) {
  if (!list.length) return html`<div class="empty">No stock movements yet.</div>`;
  return html`
    <table class="list">
      <thead><tr><th>Date</th>${showProduct ? html`<th>Product</th>` : ''}<th>Type</th><th class="num">Change</th><th class="num">Stock after</th><th>Reason / reference</th><th>User</th></tr></thead>
      <tbody>
        ${list.map((m) => html`<tr>
          <td class="nowrap">${dateTime(m.created_at)}</td>
          ${showProduct ? html`<td>${m.product_name}<div class="sub muted mono">${m.sku}</div></td>` : ''}
          <td>${MOVE_LABEL[m.type] || m.type}</td>
          <td class="num"><strong style="color:${m.change < 0 ? 'var(--bad)' : 'var(--ok)'}">${m.change > 0 ? '+' : ''}${num(m.change)}</strong></td>
          <td class="num">${num(m.after)}</td>
          <td>${[m.reason, m.reference].filter(Boolean).join(' - ')}</td>
          <td>${m.user}</td>
        </tr>`)}
      </tbody>
    </table>`;
}
