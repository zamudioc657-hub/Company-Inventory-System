// Categories: a picture card for each category. Open one to see its products; the edit buttons show when the
// mouse is over the picture.
import { get, post, put, del } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, num, debounce } from '../util.js';
import { icon } from '../icons.js';
import { formModal, confirmDelete, toast, paginate } from '../ui.js';
import { showProductDetails } from './inventory.js';
import { productTile, hoverButton, DEFAULT_CATEGORY_IMAGE } from '../tiles.js';

const PER_PAGE = 12;

export async function render(container) {
  const manage = app.can('categories.manage');
  let list = [];
  let types = [];
  let tab = 'all';  // 'all' = the picture cards, otherwise the id of the open category
  const filters = { search: '', stock: '', sort: 'name', subcategory_id: '', inventory_type: '' };

  mount(container, html`
    <div class="page-head">
      <button class="btn btn-icon back-btn hidden" type="button" id="cat-arrow" data-back title="Back to all categories" aria-label="Back to all categories">${raw(icon('back', 18))}</button>
      <h1>${raw(icon('tag'))} Categories</h1>
      <span class="sub" id="cat-count"></span>
      <div class="actions">${manage ? html`<button class="btn btn-primary" id="add" type="button">${raw(icon('plus'))} Add category</button>` : ''}</div>
    </div>
    <div id="cat-back"></div>
    <div class="filters" id="cat-filters"></div>
    <div id="cat-body"></div>`);

  const typeLabel = (code) => (types.find((t) => t.code === code) || { label: code }).label;
  const current = () => list.find((c) => String(c.id) === tab);

  async function load() {
    const data = await get('/api/categories');
    list = data.categories;
    types = data.inventory_types || [];
    if (tab !== 'all' && !current()) tab = 'all';
    $('#cat-count', container).textContent = `${list.length} categories`;
    drawBack();
    drawFilters();
    await drawBody();
  }

  // inside a category: a way back and a way to jump to another category (these replace the old row of tabs)
  function drawBack() {
    const c = current();
    $('#cat-arrow', container).classList.toggle('hidden', !c);
    mount($('#cat-back', container), c ? html`<div class="cat-back">
      <h2>${c.name}</h2>
      <select data-jump title="Go to another category">${list.map((x) => html`<option value="${x.id}" ${x.id === c.id ? 'selected' : ''}>${x.name}</option>`)}</select>
    </div>` : '');
  }

  function drawFilters() {
    const c = current();
    const option = (value, label, chosen) => html`<option value="${value}" ${String(value) === String(chosen) ? 'selected' : ''}>${label}</option>`;
    mount($('#cat-filters', container), !c ? html`
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" data-f="search" placeholder="Search categories..." value="${filters.search}"></div>
      <select data-f="inventory_type">${option('', 'All inventory types', filters.inventory_type)}${types.map((t) => option(t.code, t.label, filters.inventory_type))}</select>` : html`
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" data-f="search" placeholder="Search products in ${c.name}..." value="${filters.search}"></div>
      <select data-f="stock">${option('', 'Any stock level', filters.stock)}${option('in_stock', 'In stock', filters.stock)}${option('low_stock', 'Low stock', filters.stock)}${option('out_of_stock', 'Out of stock', filters.stock)}</select>
      ${(c.subcategories || []).length ? html`<select data-f="subcategory_id">${option('', 'All subcategories', filters.subcategory_id)}${c.subcategories.map((s) => option(s.id, s.name, filters.subcategory_id))}</select>` : ''}
      <select data-f="sort">${option('name', 'Sort: Name', filters.sort)}${option('quantity', 'Sort: Quantity', filters.sort)}${option('price', 'Sort: Price', filters.sort)}</select>`);
  }

  // paginate() listens on the box it is given, so every redraw gets a fresh box
  function freshBox() {
    const box = document.createElement('div');
    $('#cat-body', container).replaceChildren(box);
    return box;
  }

  async function drawBody() {
    const c = current();
    if (!c) {
      const q = filters.search.toLowerCase();
      const shown = list.filter((x) => (!q || x.name.toLowerCase().includes(q)) && (!filters.inventory_type || x.inventory_type === filters.inventory_type));
      if (!shown.length) return mount(freshBox(), html`<div class="empty">No categories match.</div>`);
      return paginate(freshBox(), shown, (rows) => html`<div class="cat-grid">${rows.map((x) => html`<div class="cat-tile" data-id="${x.id}">
        <div class="cat-pic" data-act="open" role="button" tabindex="0" title="Open ${x.name}">
          <img src="${x.image || DEFAULT_CATEGORY_IMAGE}" alt="" loading="lazy">
          <div class="hover-actions">
            ${hoverButton('open', 'Products', 'list')}
            ${manage ? html`${hoverButton('edit', 'Edit', 'edit')}${hoverButton('delete', 'Delete', 'trash', 'btn-danger')}` : ''}
          </div>
        </div>
        <div class="cat-name">${x.name}</div>
        <div class="cat-meta">${typeLabel(x.inventory_type)} &middot; ${num(x.product_count)} product${x.product_count === 1 ? '' : 's'}</div>
      </div>`)}</div>`, PER_PAGE);
    }
    const asked = tab;
    const products = (await get('/api/products', {
      category_id: c.id, search: filters.search, stock: filters.stock, sort: filters.sort, subcategory_id: filters.subcategory_id,
    })).products;
    if (asked !== tab) return;
    if (!products.length) return mount(freshBox(), html`<div class="empty">No products match in this category.</div>`);
    paginate(freshBox(), products, (rows) => html`<div class="tiles">${rows.map((p) => productTile(p))}</div>`, PER_PAGE);
  }

  const fail = (e) => toast(e.message, 'bad');
  function openTab(id) {
    tab = String(id);
    Object.assign(filters, { search: '', stock: '', sort: 'name', subcategory_id: '', inventory_type: '' });
    drawBack();
    drawFilters();
    drawBody().catch(fail);
  }

  // the picture of a category: choose a file, it is uploaded at once and the path is kept in a hidden field
  function wireImage(el) {
    const file = $('#cat-img-file', el), hidden = $('input[name=image]', el), clear = $('#cat-img-clear', el), prev = $('#cat-img-preview', el);
    const show = () => {
      prev.src = hidden.value || DEFAULT_CATEGORY_IMAGE;
      clear.classList.toggle('hidden', !hidden.value);
    };
    show();
    clear.addEventListener('click', () => { hidden.value = ''; file.value = ''; show(); });
    file.addEventListener('change', () => {
      const f = file.files[0];
      if (!f) return;
      if (f.size > 2 * 1024 * 1024) { toast('That image is larger than 2 MB.', 'bad'); file.value = ''; return; }
      const reader = new FileReader();
      reader.onload = async () => {
        try {
          hidden.value = (await post('/api/categories/uploads', { data: String(reader.result).split(',')[1] })).path;
          show();
        } catch (e) { toast(e.message, 'bad'); file.value = ''; }
      };
      reader.readAsDataURL(f);
    });
  }

  function categoryForm(c) {
    formModal({
      title: c ? 'Edit category' : 'Add category',
      size: 'narrow',
      body: html`
        <div class="field"><label>Name <span class="req">*</span></label><input type="text" name="name" value="${c ? c.name : ''}" maxlength="80" required></div>
        <div class="field" style="margin-top:10px"><label>Inventory type <span class="req">*</span></label>
          <select name="inventory_type">${types.map((t) => html`<option value="${t.code}" ${c && c.inventory_type === t.code ? 'selected' : ''}>${t.label}</option>`)}</select></div>
        <div class="field" style="margin-top:10px"><label>Description</label><input type="text" name="description" value="${c ? c.description : ''}" maxlength="255"></div>
        <div class="field" style="margin-top:10px"><label>Picture</label>
          <div class="img-edit">
            <img id="cat-img-preview" class="thumb preview" alt="">
            <div><input type="file" id="cat-img-file" accept="image/png,image/jpeg,image/gif,image/webp"> <button type="button" class="btn btn-sm hidden" id="cat-img-clear">Remove</button>
              <div class="hint">PNG, JPG, GIF or WEBP, up to 2 MB. Optional: a default picture is shown without one.</div></div>
            <input type="hidden" name="image" value="${c ? c.image : ''}">
          </div></div>`,
      onOpen: wireImage,
      onSubmit: async (v) => {
        if (c) await put(`/api/categories/${c.id}`, v);
        else await post('/api/categories', v);
        toast('Category saved.', 'ok');
        await load();
      },
    });
  }

  async function removeCategory(category) {
    if (category.product_count > 0 || (category.subcategories || []).length) {
      return toast(`"${category.name}" is still in use. Move its products first, then delete it.`, 'bad');
    }
    const deleted = await confirmDelete({
      title: 'Delete category',
      message: html`<p style="margin:0">Delete <strong>${category.name}</strong>?</p><p class="muted">Only categories without products can be deleted, so no product is lost. The category goes to the Recycle Bin and can be restored.</p>`,
      request: (pin) => del(`/api/categories/${category.id}`, { pin }),
    });
    if (deleted) { toast('Category deleted. It is in the Recycle Bin.', 'ok'); await load(); }
  }

  $('#cat-arrow', container).addEventListener('click', () => openTab('all'));
  $('#cat-back', container).addEventListener('change', (e) => { if (e.target.dataset.jump !== undefined) openTab(e.target.value); });
  $('#cat-filters', container).addEventListener('input', debounce((e) => {
    if (!e.target.dataset.f) return;
    filters[e.target.dataset.f] = e.target.value.trim();
    drawBody().catch(fail);
  }, 200));
  $('#cat-body', container).addEventListener('click', (e) => {
    const tile = e.target.closest('.tile[data-id]');
    if (tile) { showProductDetails(Number(tile.dataset.id)); return; }  // opens over the category, which stays as it is
    const card = e.target.closest('.cat-tile');
    if (!card) return;
    const category = list.find((x) => String(x.id) === card.dataset.id);
    const actEl = e.target.closest('[data-act]');
    if (!actEl) return;
    const act = actEl.dataset.act;
    if (act === 'edit') categoryForm(category);
    else if (act === 'delete') removeCategory(category).catch(fail);
    else openTab(category.id);
  });
  const add = $('#add', container);
  if (add) add.addEventListener('click', () => categoryForm(null));
  await load();
}
