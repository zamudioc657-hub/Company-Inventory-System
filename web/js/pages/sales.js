import { get, post } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, money, num, dateTime, debounce, stockBadge } from '../util.js';
import { icon } from '../icons.js';
import { openModal, formModal, toast } from '../ui.js';
import { showReceipt } from '../receipt.js';
import { walkinForm } from './walkins.js';
import { EQUIPMENT_TYPES, FIREARMS, registerEquipmentForm } from './rentals.js';
import { fits, isAmmo, ammoCaliber } from '../firearms.js';

// Likely cash handed over: the total rounded up to common bills, without repeats.
function cashSuggestions(totalCents) {
  const total = totalCents / 100;
  const rounded = [20, 50, 100, 200, 500, 1000].map((bill) => Math.ceil(total / bill) * bill);
  return [...new Set([...rounded, 500, 1000, 2000])].filter((a) => a > total).sort((a, b) => a - b).slice(0, 4);
}

const TYPE_NAMES = { walkin: 'Walk-in customer', regular: 'Regular customer', member: 'Member' };

export async function render(container) {
  let products = [];
  let categories = [];
  const cart = new Map();  // product id -> quantity
  const filters = { search: '', category: '' };
  const draftKey = `epfr.sale.${app.user.id}`;
  let method = 'Cash';
  let terms = 'full';  // full / partial / unpaid
  let received = '';
  let notes = '';
  let custType = 'walkin';  // walkin / regular / member
  let memberId = '';        // the chosen customer (member or registered walk-in)
  let chosen = null;        // the selected customer record
  let query = '';           // customer search box
  let matches = [];
  let extras = [];  // services, rentals and member-owned equipment: { type, id, name, price, qty, due }
  let services = [];
  let assets = [];
  let owned = [];   // the selected member's own equipment
  let ongoing = []; // equipment this customer still has out, so the cashier knows a service is in progress

  if (app.can('categories.view')) categories = (await get('/api/categories')).categories;
  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('cart'))} Sales / Transactions</h1>
      <span class="sub">New sale for ${app.user.full_name}</span>
    </div>
    <div class="pos">
      <div class="card">
        <div class="card-head">1. Choose products</div>
        <div class="card-body" style="border-bottom:1px solid var(--line-soft)">
          <div class="filters" style="margin:0">
            <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="p-search" placeholder="Search by product name or code..." autofocus></div>
            <select id="p-cat"><option value="">All categories</option>${categories.map((c) => html`<option value="${c.id}">${c.name}</option>`)}</select>
          </div>
        </div>
        <div class="quick-picks" id="quick-picks"></div>
        <div class="suggest hidden" id="suggest"></div>
        <div class="pos-products" id="p-list"></div>
      </div>
      <div>
        <div class="card" style="margin-bottom:14px">
          <div class="card-head">Customer, services and equipment</div>
          <div class="card-body" id="x-add"></div>
        </div>
        <div class="card">
          <div class="card-head">2. Review the sale <span class="tools"><button class="btn btn-sm" id="clear" type="button">Clear</button></span></div>
          <div id="cart"></div>
        </div>
      </div>
    </div>`);

  let ranking = [];  // product ids, best seller first
  let onlyFit = true;   // with a firearm on the sale, list only the ammunition that fits it
  let shownGuns = '';   // the firearms the product list was last drawn for

  // the most availed product of every category and the services, so they are one click away
  function drawQuickPicks() {
    const rank = (p) => { const i = ranking.indexOf(p.id); return i < 0 ? ranking.length : i; };
    const best = new Map();
    products.filter((p) => p.quantity > 0).sort((a, b) => rank(a) - rank(b))
      .forEach((p) => { if (!best.has(p.category_id)) best.set(p.category_id, p); });
    mount($('#quick-picks', container), html`<strong>Most availed</strong>
      ${[...best.values()].map((p) => html`<button class="btn btn-sm" type="button" data-quick="${p.id}" title="${p.category}">${p.name} - ${money(p.selling_price)}</button>`)}
      ${services.map((s) => html`<button class="btn btn-sm btn-primary" type="button" data-quick-service="${s.id}">${s.name} - ${money(s.price)}</button>`)}`);
  }

  async function loadProducts() {
    ranking = (await get('/api/quick-picks')).product_ids;
    products = (await get('/api/products', { status: 'active' })).products;
    services = (await get('/api/services')).services.filter((s) => s.status === 'active');
    assets = (await get('/api/rental-assets')).assets.filter((a) => a.status === 'active');
    drawProducts();
    drawQuickPicks();
    drawExtraPicker();
    drawCart();
  }

  // two hours from now, in the format a datetime-local input expects
  const defaultDue = () => {
    const d = new Date(Date.now() + 2 * 3600 * 1000);
    return new Date(d - d.getTimezoneOffset() * 60000).toISOString().slice(0, 16);
  };

  const ownLabel = (e) => `${e.equipment_type !== 'other' ? `${EQUIPMENT_TYPES[e.equipment_type]}: ` : ''}${e.description}${e.model ? ` ${e.model}` : ''}${e.caliber ? ` ${e.caliber}` : ''}${e.serial_no ? ` (${e.serial_no})` : ''}`;

  // an item already on the sale is greyed out in the pickers, so it cannot be chosen twice
  const added = (type, id) => extras.some((x) => x.type === type && x.id === id);

  function drawExtraPicker() {
    mount($('#x-add', container), html`
      <div class="form-grid" style="margin-bottom:10px">
        <div class="field"><label>Customer type</label>
          <select id="ctype"><option value="walkin" ${custType === 'walkin' ? 'selected' : ''}>Walk-in</option><option value="regular" ${custType === 'regular' ? 'selected' : ''}>Regular customer</option><option value="member" ${custType === 'member' ? 'selected' : ''}>Member</option></select></div>
        <div class="field"><label>${TYPE_NAMES[custType]} <span class="req">*</span></label>
          ${chosen ? html`<div class="filters" style="margin:0"><strong>${chosen.full_name}</strong> <span class="mono muted">${chosen.member_no}</span>
              <button class="btn btn-sm" type="button" data-change>Change</button></div>`
            : html`<input type="search" id="cust-search" placeholder="Search name, number or contact..." value="${query}" autocomplete="off">`}</div>
      </div>
      <div id="cust-results"></div>
      ${ongoing.length ? html`<div class="ongoing"><strong>${chosen.full_name} has an ongoing service.</strong>
        ${ongoing.map((r) => html`<div>${r.asset_name} is still out, due ${dateTime(r.due_at)}${r.overdue ? ' (overdue)' : ''}${r.released_by ? `, released by ${r.released_by}` : ''}.</div>`)}</div>` : ''}
      ${custType === 'walkin' ? html`<div style="margin-bottom:10px"><button class="btn btn-sm" type="button" data-new-walkin>${raw(icon('plus'))} Register new walk-in</button></div>` : ''}
      <p class="muted" style="margin:0 0 8px">Choosing an item below adds it to the sale.</p>
      <fieldset class="optional-box"><legend>Service and rental <small>(optional)</small></legend>
        <div class="filters">
          <select id="x-service"><option value="">Add a service...</option>${services.map((s) => html`<option value="${s.id}" ${added('service', s.id) ? 'disabled' : ''}>${s.name} - ${money(s.price)}${added('service', s.id) ? ' - already added' : ''}</option>`)}</select>
          <select id="x-asset"><option value="">Add rental equipment...</option>${assets.map((a) => html`<option value="${a.id}" ${a.available && !added('rental', a.id) ? '' : 'disabled'}>${EQUIPMENT_TYPES[a.equipment_type]}: ${a.name} (${a.asset_code}) - ${money(a.rate)} - ${added('rental', a.id) ? 'already added' : a.available ? `${a.available} available` : 'all rented out'}</option>`)}</select>
        </div>
      </fieldset>
      <fieldset class="optional-box"><legend>Customer's own equipment <small>(only if the customer brought some)</small></legend>
        ${memberId ? html`<div class="filters">
          <input type="search" id="x-own" list="own-list" class="grow" placeholder="Search the customer's registered equipment..." autocomplete="off">
          <datalist id="own-list">${owned.filter((e) => !added('member_owned', e.id)).map((e) => html`<option value="${ownLabel(e)}"></option>`)}</datalist>
          <button class="btn btn-sm" type="button" data-register>${raw(icon('plus'))} Register new equipment</button>
        </div>
        ${owned.length ? '' : html`<p class="muted" style="margin:0">Nothing registered for this customer yet.</p>`}` : html`<p class="muted" style="margin:0">Choose the customer to record equipment they brought.</p>`}
      </fieldset>`);
  }

  const photoOf = (m) => (m.photo ? html`<img class="pick-avatar" src="${m.photo}" alt="">` : html`<span class="pick-avatar">${raw(icon('user'))}</span>`);
  function drawMatches() {
    const box = $('#cust-results', container);
    if (!box) return;
    mount(box, !query ? '' : matches.length ? html`<div class="filters">${matches.slice(0, 8).map((m) => html`<button class="btn btn-sm" type="button" data-pick="${m.id}">${photoOf(m)}${m.full_name} (${m.member_no})</button>`)}
      ${matches.length > 8 ? html`<span class="muted">${matches.length - 8} more, keep typing</span>` : ''}</div>` : html`<p class="muted">No customer matches.</p>`);
  }

  // searched on the server, so it stays usable with thousands of customers
  const findCustomers = debounce(async () => {
    const asked = query;
    const type = custType;
    if (!asked) { matches = []; drawMatches(); return; }
    const params = { search: asked, status: 'active' };
    try {
      // the walk-in search still finds regulars, so staff can be told about the change
      const found = type === 'member' ? (await get('/api/members', params)).members
        : (await get('/api/walkins', { ...params, kind: type === 'regular' ? 'regular' : 'all' })).walkins;
      if (asked !== query || type !== custType) return;  // the user typed on while this was loading
      matches = found;
      drawMatches();
    } catch (e) { toast(e.message, 'bad'); }
  }, 200);

  // picking a regular under "Walk-in" tells the cashier and switches the customer type
  function choose(record) {
    if (custType === 'walkin' && record.regular) {
      openModal({
        title: 'Regular customer',
        size: 'narrow',
        body: html`<p style="margin:0"><strong>${record.full_name}</strong> is a regular customer now. Be reminded.</p>`,
        buttons: [{ label: 'OK', kind: 'btn-primary', onClick: (close) => close() }],
      });
      custType = 'regular';
    }
    selectMember(record).catch(fail);
  }

  async function selectMember(record) {
    chosen = record;
    query = '';
    matches = [];
    const id = record ? String(record.id) : '';
    memberId = id;
    if (!id || custType !== 'member') terms = 'full';  // only members may leave a balance
    extras = extras.filter((x) => x.type !== 'member_owned');
    owned = id ? (await get(`/api/members/${id}/equipment`)).equipment : [];
    ongoing = id ? (await get('/api/rentals', { status: 'out' })).rentals.filter((r) => String(r.member_id) === id) : [];
    addOwnedAutomatically();
    drawExtraPicker();
    drawCart();
  }

  // A member's registered equipment goes on the sale as soon as the member is chosen. A gun whose LTOPF
  // has expired is left out and the cashier is told, so it cannot be used by mistake.
  function addOwnedAutomatically() {
    const todayIso = new Date(Date.now() - new Date().getTimezoneOffset() * 60000).toISOString().slice(0, 10);
    const usable = owned.filter((o) => !o.ltopf_expiry || o.ltopf_expiry >= todayIso);
    usable.forEach((o) => extras.push({ type: 'member_owned', id: o.id, qty: 1, price: 0, due: '', name: `Customer's own - ${ownLabel(o)}` }));
    if (usable.length) toast(`Added the customer's own equipment (${usable.length}).`, 'ok');
    if (owned.length > usable.length) toast('A firearm with an expired LTOPF was not added.', 'bad');
  }

  function addExtra(type, id) {
    if (!id) return;
    if (extras.some((x) => x.type === type && x.id === id)) { toast('That item is already added.', 'bad'); drawExtraPicker(); return; }
    const x = { type, id, qty: 1, price: 0, due: '' };
    if (type === 'service') {
      const s = services.find((i) => i.id === id);
      Object.assign(x, { name: s.name, price: s.price });
    } else if (type === 'rental') {
      const a = assets.find((i) => i.id === id);
      Object.assign(x, { name: `${a.name} (${a.asset_code})`, price: a.rate, due: defaultDue() });
    } else {
      x.name = `Customer's own - ${ownLabel(owned.find((i) => i.id === id))}`;
    }
    extras.push(x);
    drawExtraPicker();
    drawCart();
  }

  // no transaction without a firearm: either one rented from the range or the customer's own
  const hasFirearm = () => extras.some((x) => {
    if (x.type === 'rental') return FIREARMS.includes((assets.find((a) => a.id === x.id) || {}).equipment_type);
    if (x.type === 'member_owned') return FIREARMS.includes((owned.find((o) => o.id === x.id) || {}).equipment_type);
    return false;
  });

  function askForFirearm() {
    const rentable = assets.filter((a) => FIREARMS.includes(a.equipment_type) && a.available);
    const mine = owned.filter((o) => FIREARMS.includes(o.equipment_type));
    formModal({
      title: 'Choose a firearm',
      submitLabel: 'Add firearm',
      body: html`
        <p style="margin-top:0">The transaction cannot be completed without a firearm. Rent one, or record the customer's own.</p>
        <div class="field"><label>Rent a firearm</label><select name="rent"><option value="">Choose...</option>
          ${rentable.map((a) => html`<option value="${a.id}">${EQUIPMENT_TYPES[a.equipment_type]}: ${a.name} (${a.asset_code}) - ${money(a.rate)}</option>`)}</select></div>
        <p class="center muted">or the customer's own firearm</p>
        ${mine.length ? html`<div class="field"><label>Already on file</label><select name="mine"><option value="">Choose...</option>
          ${mine.map((o) => html`<option value="${o.id}">${EQUIPMENT_TYPES[o.equipment_type]}: ${o.description}</option>`)}</select></div>` : ''}
        <p class="muted" style="margin-bottom:0">A firearm that is not on file yet: close this window and press <strong>Register new equipment</strong> in the Customer's own equipment box. It asks for the full gun info and LTOPF.</p>`,
      onSubmit: async (v) => {
        if (!!v.rent === !!v.mine) throw new Error('Choose one: a rental or a firearm on file.');
        if (v.rent) addExtra('rental', Number(v.rent));
        else addExtra('member_owned', Number(v.mine));
        toast('Firearm added. Review the sale again.', 'ok');
      },
    });
  }

  // The details of what the customer brought. "Register and add" saves it in the customer's own equipment
  // list (Rentals > Customers' equipment) and puts it on this sale.
  function registerEquipment() {
    registerEquipmentForm(memberId, async (saved) => {
      owned = (await get(`/api/members/${memberId}/equipment`)).equipment;
      addExtra('member_owned', saved.id);
      toast('Equipment registered and added.', 'ok');
    }, 'Register and add');
  }

  const extraCents = (x) => Math.round(x.price * 100) * x.qty;

  function drawProducts() {
    const q = filters.search.toLowerCase();
    let shown = products.filter((p) =>
      (!filters.category || String(p.category_id) === filters.category) &&
      (!q || p.name.toLowerCase().includes(q) || p.sku.toLowerCase().includes(q)));
    // with a firearm on the sale, the ammunition that fits it comes first (or alone)
    const guns = activeGuns();
    const fitsGun = (p) => isAmmo(p) && ammoCaliber(p) && guns.some((g) => fits(g, p));
    if (guns.length) shown = onlyFit ? shown.filter(fitsGun) : [...shown.filter(fitsGun), ...shown.filter((p) => !fitsGun(p))];
    const banner = guns.length ? html`<div class="notice fit-banner">Ammunition for ${guns.map((g) => g.name).join(' / ')}
      <button class="btn btn-sm" type="button" data-fit-toggle>${onlyFit ? 'Show all products' : 'Show only matching ammunition'}</button></div>` : '';
    mount($('#p-list', container), html`${banner}${shown.length ? html`${shown.map((p) => html`
      <div class="pos-item ${p.quantity <= 0 ? 'disabled' : ''}" data-id="${p.id}">
        <div class="grow"><div class="name">${p.name}</div><div class="muted"><span class="mono">${p.sku}</span> &middot; ${num(p.quantity)} ${p.unit} available</div></div>
        <div>${stockBadge(p.stock_status)}</div>
        <div class="nowrap"><strong>${money(p.selling_price)}</strong></div>
        <div>${raw(icon('plus', 16))}</div>
      </div>`)}` : html`<div class="empty">${guns.length && onlyFit ? 'No matching ammunition found. Use "Show all products".' : 'No products match.'}</div>`}`);
  }

  function lineData() {
    const lines = [];
    cart.forEach((qty, id) => {
      const p = products.find((x) => x.id === id);
      if (p) lines.push({ p, qty, sub: Math.round(p.selling_price * 100) * qty });
    });
    return lines;
  }
  const totalCents = () => lineData().reduce((a, l) => a + l.sub, 0) + extras.reduce((a, x) => a + extraCents(x), 0);

  // The unfinished sale survives leaving the page. It lasts as long as the window and is cleared on logout.
  const saveDraft = () => sessionStorage.setItem(draftKey,
    JSON.stringify({ cart: [...cart], extras, custType, memberId, chosen, owned, terms, method, received, notes }));

  function restoreDraft() {
    let d;
    try { d = JSON.parse(sessionStorage.getItem(draftKey)); } catch { return; }
    if (!d) return;
    d.cart.forEach(([id, qty]) => cart.set(id, qty));
    ({ extras, custType, memberId, chosen, owned, terms, method, received, notes } = d);
  }

  // ---- firearms and ammunition: what fits what ----
  // the firearms on this sale, rented or the customer's own
  const activeGuns = () => extras.map((x) => {
    const src = x.type === 'rental' ? assets.find((a) => a.id === x.id) : x.type === 'member_owned' ? owned.find((o) => o.id === x.id) : null;
    if (!src || !FIREARMS.includes(src.equipment_type)) return null;
    return { type: src.equipment_type, caliber: src.caliber, name: src.name || src.description };
  }).filter(Boolean);
  const ammoInCart = () => lineData().filter((l) => isAmmo(l.p)).map((l) => l.p);

  // ammunition that does not suit any chosen firearm (a rule the cashier cannot overlook)
  function mismatches() {
    const guns = activeGuns();
    if (!guns.length) return [];
    return ammoInCart().filter((p) => !guns.some((g) => fits(g, p)))
      .map((p) => `${p.name} does not fit ${guns.map((g) => g.name).join(' / ')}.`);
  }

  // The system suggests the other half: ammunition for a chosen firearm, or a firearm for chosen ammunition.
  function drawSuggest() {
    const box = $('#suggest', container);
    const guns = activeGuns();
    const ammo = ammoInCart();
    let content = '';
    if (guns.length) {
      const rank = (p) => { const i = ranking.indexOf(p.id); return i < 0 ? ranking.length : i; };
      const ammoFor = products.filter((p) => isAmmo(p) && p.quantity > 0 && !cart.has(p.id) && guns.some((g) => fits(g, p)) && /\d/.test(p.name))
        .sort((a, b) => rank(a) - rank(b)).slice(0, 6);
      if (ammoFor.length) content = html`<strong>Ammunition that fits ${guns.map((g) => g.name).join(' / ')}:</strong><br>
        ${ammoFor.map((p) => html`<button class="btn btn-sm" type="button" data-suggest-product="${p.id}">${p.name} - ${money(p.selling_price)}</button>`)}`;
    } else if (ammo.length) {
      const fitsAll = (g) => ammo.every((p) => fits(g, p));
      const rent = assets.filter((a) => FIREARMS.includes(a.equipment_type) && a.available && fitsAll({ type: a.equipment_type, caliber: a.caliber, name: a.name }));
      const mine = owned.filter((o) => FIREARMS.includes(o.equipment_type) && fitsAll({ type: o.equipment_type, caliber: o.caliber, name: o.description }));
      if (rent.length || mine.length) content = html`<strong>Firearms that fit ${ammo.map((p) => p.name).join(' / ')}:</strong><br>
        ${mine.map((o) => html`<button class="btn btn-sm" type="button" data-suggest-own="${o.id}">Customer's ${o.description}</button>`)}
        ${rent.map((a) => html`<button class="btn btn-sm" type="button" data-suggest-rent="${a.id}">Rent ${a.name} - ${money(a.rate)}</button>`)}`;
    }
    box.classList.toggle('hidden', !content);
    mount(box, content || '');
  }

  function drawCart() {
    saveDraft();
    const gunKey = JSON.stringify(activeGuns());
    if (gunKey !== shownGuns) { shownGuns = gunKey; drawProducts(); }
    drawSuggest();
    // drop lines for products that vanished or ran out
    cart.forEach((qty, id) => {
      const p = products.find((x) => x.id === id);
      if (!p || p.quantity <= 0) cart.delete(id);
      else if (qty > p.quantity) cart.set(id, p.quantity);
    });
    const lines = lineData();
    const total = totalCents();
    const el = $('#cart', container);


    const recv = Math.round(Number(received || 0) * 100);
    const change = recv - total;
    const full = terms === 'full';

    mount(el, html`
      ${!lines.length && !extras.length ? html`<div class="empty">Nothing added yet. Products are optional: add any product, service or equipment.</div>` : html`<div class="table-wrap"><table class="list">
        <thead><tr><th>Item</th><th class="num">Price</th><th class="center">Qty</th><th class="num">Subtotal</th><th></th></tr></thead>
        <tbody>${lines.map((l) => html`<tr data-id="${l.p.id}">
          <td>${l.p.name}<div class="sub muted">${num(l.p.quantity)} available</div></td>
          <td class="num">${money(l.p.selling_price)}</td>
          <td class="center nowrap">
            <button class="btn btn-sm" data-step="-1" type="button">&minus;</button>
            <input type="number" class="qty-input" min="1" max="${l.p.quantity}" step="1" value="${l.qty}">
            <button class="btn btn-sm" data-step="1" type="button">+</button>
          </td>
          <td class="num"><strong>${money(l.sub / 100)}</strong></td>
          <td><button class="btn btn-sm btn-icon btn-danger" data-remove type="button" title="Remove">${raw(icon('trash'))}</button></td>
        </tr>`)}${extras.map((x, i) => html`<tr data-extra="${i}">
          <td>${x.name}${x.type === 'rental' ? html`<div class="sub muted">Return by <input type="datetime-local" data-due value="${x.due}"></div>` : ''}</td>
          <td class="num">${money(x.price)}</td>
          <td class="center">${x.type === 'service' ? html`<input type="number" class="qty-input" data-xqty min="1" step="1" value="${x.qty}">` : x.qty}</td>
          <td class="num"><strong>${money(extraCents(x) / 100)}</strong></td>
          <td><button class="btn btn-sm btn-icon btn-danger" data-remove-extra type="button" title="Remove">${raw(icon('trash'))}</button></td>
        </tr>`)}</tbody>
      </table></div>`}
      ${mismatches().length ? html`<div class="mismatch"><strong>Ammunition and firearm do not match</strong>${mismatches().map((m) => html`<div>${m}</div>`)}<div class="muted">Remove one of them or choose the right one before completing the sale.</div></div>` : ''}
      <div class="totals">
        <div class="row"><span>Items</span><span>${num(lines.reduce((a, l) => a + l.qty, 0) + extras.reduce((a, x) => a + x.qty, 0))}</span></div>
        <div class="row"><span>Total amount</span><span class="grand">${money(total / 100)}</span></div>
      </div>
      <div class="card-body">
        <div class="form-grid">
          <div class="field"><label>Payment method</label>
            <select id="method">${['Cash', 'Card', 'E-Wallet', 'Online Banking', 'Other'].map((m) => html`<option ${m === method ? 'selected' : ''}>${m}</option>`)}</select></div>
          ${memberId && custType === 'member' ? html`<div class="field"><label>Payment</label>
            <select id="terms">${[['full', 'Full payment'], ['partial', 'Partial payment'], ['unpaid', 'Pay later (unpaid)']].map(([v, label]) => html`<option value="${v}" ${v === terms ? 'selected' : ''}>${label}</option>`)}</select></div>` : ''}
          <div class="field ${terms === 'unpaid' ? 'hidden' : ''}"><label>Amount received</label>
            <input type="number" id="received" min="0" step="0.01" value="${received}" placeholder="0.00"></div>
          <div class="field ${full ? '' : 'hidden'} full">
            <div class="radio-row" id="quick" style="align-items:center">
              <span class="muted">Quick amounts:</span>
              <button class="btn btn-sm" type="button" data-amt="${(total / 100).toFixed(2)}">Exact</button>
              ${method === 'Cash' ? cashSuggestions(total).map((a) => html`<button class="btn btn-sm" type="button" data-amt="${a}">${money(a)}</button>`) : ''}
            </div></div>
          <div class="field full ${full ? '' : 'hidden'}"><div class="row" style="display:flex;justify-content:space-between"><strong>Change due</strong><strong id="change" style="color:${change < 0 ? 'var(--bad)' : 'var(--ok)'}">${received === '' ? '-' : change < 0 ? `Short by ${money(-change / 100)}` : money(change / 100)}</strong></div></div>
          <div class="field full"><label>Notes (optional)</label><input type="text" id="notes" maxlength="255" value="${notes}"></div>
        </div>
        <div style="margin-top:12px;text-align:right"><button class="btn btn-success" id="review" type="button" style="padding:9px 18px;font-size:14px">${raw(icon('check'))} Review &amp; complete sale</button></div>
      </div>`);
  }

  const fail = (err) => toast(err.message, 'bad');

  $('#suggest', container).addEventListener('click', (e) => {
    const p = e.target.closest('[data-suggest-product]');
    const own = e.target.closest('[data-suggest-own]');
    const rent = e.target.closest('[data-suggest-rent]');
    if (p) { cart.set(Number(p.dataset.suggestProduct), 1); drawCart(); }
    if (own) addExtra('member_owned', Number(own.dataset.suggestOwn));
    if (rent) addExtra('rental', Number(rent.dataset.suggestRent));
  });
  $('#quick-picks', container).addEventListener('click', (e) => {
    const product = e.target.closest('[data-quick]');
    const service = e.target.closest('[data-quick-service]');
    if (service) addExtra('service', Number(service.dataset.quickService));
    if (!product) return;
    const p = products.find((x) => String(x.id) === product.dataset.quick);
    const have = cart.get(p.id) || 0;
    if (have >= p.quantity) { toast(`Only ${p.quantity} ${p.unit} of ${p.name} in stock.`, 'bad'); return; }
    cart.set(p.id, have + 1);
    drawCart();
  });

  // ---- events: product list ----
  $('#p-list', container).addEventListener('click', (e) => {
    if (e.target.closest('[data-fit-toggle]')) { onlyFit = !onlyFit; drawProducts(); return; }
    const item = e.target.closest('.pos-item');
    if (!item) return;
    const p = products.find((x) => String(x.id) === item.dataset.id);
    if (!p || p.quantity <= 0) { toast('That product is out of stock.', 'bad'); return; }
    const have = cart.get(p.id) || 0;
    if (have >= p.quantity) { toast(`Only ${p.quantity} ${p.unit} of ${p.name} in stock.`, 'bad'); return; }
    cart.set(p.id, have + 1);
    drawCart();
  });
  $('#p-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); drawProducts(); }, 120));
  $('#p-search', container).addEventListener('keydown', (e) => {
    if (e.key !== 'Enter') return;
    const q = filters.search.toLowerCase();
    const hits = products.filter((p) => p.quantity > 0 && (p.sku.toLowerCase() === q || p.name.toLowerCase() === q));
    const only = hits.length === 1 ? hits[0] : products.filter((p) => p.quantity > 0 && (p.name.toLowerCase().includes(q) || p.sku.toLowerCase().includes(q)));
    const target = Array.isArray(only) ? (only.length === 1 ? only[0] : null) : only;
    if (target) { cart.set(target.id, Math.min((cart.get(target.id) || 0) + 1, target.quantity)); drawCart(); e.target.select(); }
  });
  $('#p-cat', container).addEventListener('change', (e) => { filters.category = e.target.value; drawProducts(); });
  $('#clear', container).addEventListener('click', () => { cart.clear(); extras = []; received = ''; notes = ''; custType = 'walkin'; selectMember(null).catch(fail); });
  $('#x-add', container).addEventListener('click', (e) => {
    if (e.target.closest('[data-register]')) registerEquipment();
    if (e.target.closest('[data-new-walkin]')) {
      walkinForm(null, selectMember);
    }
    if (e.target.closest('[data-change]')) selectMember(null).catch(fail);
    const pick = e.target.closest('[data-pick]');
    if (pick) choose(matches.find((m) => String(m.id) === pick.dataset.pick));
  });
  $('#x-add', container).addEventListener('input', (e) => {
    if (e.target.id === 'cust-search') { query = e.target.value.trim(); findCustomers(); }
  });
  $('#x-add', container).addEventListener('change', (e) => {
    const { id, value } = e.target;
    if (id === 'ctype') { custType = value; selectMember(null).catch(fail); }
    else if (id === 'x-service') addExtra('service', Number(value));
    else if (id === 'x-asset') addExtra('rental', Number(value));
    else if (id === 'x-own') {
      const pickedOwn = owned.find((o) => ownLabel(o) === value);
      if (pickedOwn) addExtra('member_owned', pickedOwn.id);
      else if (value) toast('Pick one of the registered equipment from the list, or register new equipment.', 'bad');
    }
  });
  // ---- events: cart ----
  const cartEl = $('#cart', container);
  cartEl.addEventListener('click', (e) => {
    const row = e.target.closest('tr[data-id]');
    const quick = e.target.closest('[data-amt]');
    if (quick) { received = quick.dataset.amt; drawCart(); return; }
    if (e.target.closest('#review')) { review(); return; }
    if (e.target.closest('[data-remove-extra]')) {
      extras.splice(Number(e.target.closest('tr').dataset.extra), 1);
      drawExtraPicker();  // a removed item can be chosen again
      drawCart();
      return;
    }
    if (!row) return;
    const id = Number(row.dataset.id);
    const p = products.find((x) => x.id === id);
    if (e.target.closest('[data-remove]')) { cart.delete(id); drawCart(); return; }
    const step = e.target.closest('[data-step]');
    if (step) {
      const next = (cart.get(id) || 1) + Number(step.dataset.step);
      if (next < 1) cart.delete(id);
      else if (next > p.quantity) toast(`Only ${p.quantity} ${p.unit} in stock.`, 'bad');
      else cart.set(id, next);
      drawCart();
    }
  });
  cartEl.addEventListener('change', (e) => {
    if (e.target.hasAttribute('data-due')) {
      extras[Number(e.target.closest('tr').dataset.extra)].due = e.target.value;  // no redraw while typing a date
      saveDraft();
    } else if (e.target.hasAttribute('data-xqty')) {
      extras[Number(e.target.closest('tr').dataset.extra)].qty = Math.max(1, Math.floor(Number(e.target.value)) || 1);
      drawCart();
    } else if (e.target.classList.contains('qty-input')) {
      const id = Number(e.target.closest('tr').dataset.id);
      const p = products.find((x) => x.id === id);
      let q = Math.floor(Number(e.target.value));
      if (!(q >= 1)) q = 1;
      if (q > p.quantity) { toast(`Only ${p.quantity} ${p.unit} in stock.`, 'bad'); q = p.quantity; }
      cart.set(id, q);
      drawCart();
    } else if (e.target.id === 'method') {
      method = e.target.value;
      drawCart();
    } else if (e.target.id === 'terms') {
      terms = e.target.value;
      received = '';
      drawCart();
    } else if (e.target.id === 'received') {
      received = e.target.value;  // no redraw here, it would swallow the click on "Review"
    }
  });
  cartEl.addEventListener('input', (e) => {
    if (e.target.id === 'notes') { notes = e.target.value; saveDraft(); }
    if (e.target.id === 'received') {
      received = e.target.value;
      saveDraft();
      if (terms !== 'full') return;
      const total = totalCents();
      const change = Math.round(Number(received || 0) * 100) - total;
      const out = $('#change', container);
      out.textContent = received === '' ? '-' : change < 0 ? `Short by ${money(-change / 100)}` : money(change / 100);
      out.style.color = change < 0 ? 'var(--bad)' : 'var(--ok)';
    }
  });

  // ---- review and save ----
  function review() {
    const lines = lineData();
    const total = totalCents();
    if (!lines.length && !extras.length) { toast('Add at least one product, service or equipment first.', 'bad'); return; }
    if (!memberId) { toast('Choose a member or a registered walk-in customer.', 'bad'); return; }
    if (!hasFirearm()) { askForFirearm(); return; }
    const wrong = mismatches();
    if (wrong.length) {
      openModal({ title: 'Ammunition does not match the firearm', size: 'narrow', body: html`${wrong.map((m) => html`<p style="margin:0 0 6px">${m}</p>`)}<p class="muted" style="margin-bottom:0">Choose ammunition for that firearm, or another firearm.</p>`,
        buttons: [{ label: 'OK', kind: 'btn-primary', onClick: (close) => close() }] });
      return;
    }
    if (extras.some((x) => x.type === 'rental' && !(new Date(x.due) > new Date()))) { toast('Set an expected return later than now.', 'bad'); return; }
    const recv = Math.round(Number(received || 0) * 100);
    if (terms === 'partial' && !(recv > 0 && recv < total)) {
      toast(`Enter a partial amount below ${money(total / 100)}.`, 'bad');
      return;
    }
    if (terms === 'full' && (received === '' || recv < total)) {
      toast(`Enter the amount received (at least ${money(total / 100)}).`, 'bad');
      const r = $('#received', container);
      if (r) r.focus();
      return;
    }
    notes = notes.trim();

    openModal({
      title: 'Confirm transaction',
      body: html`
        <table class="list">
          <thead><tr><th>Product</th><th class="num">Qty</th><th class="num">Unit price</th><th class="num">Subtotal</th></tr></thead>
          <tbody>${lines.map((l) => html`<tr><td>${l.p.name}</td><td class="num">${l.qty}</td><td class="num">${money(l.p.selling_price)}</td><td class="num">${money(l.sub / 100)}</td></tr>`)}${extras.map((x) => html`<tr><td>${x.name}</td><td class="num">${x.qty}</td><td class="num">${money(x.price)}</td><td class="num">${money(extraCents(x) / 100)}</td></tr>`)}</tbody>
          <tfoot><tr><td colspan="3">Total amount</td><td class="num">${money(total / 100)}</td></tr></tfoot>
        </table>
        <dl class="kv" style="margin-top:12px">
          <dt>Payment method</dt><dd>${method}</dd>
          ${terms === 'full' ? html`<dt>Amount received</dt><dd>${money(recv / 100)}</dd><dt>Change</dt><dd><strong>${money((recv - total) / 100)}</strong></dd>` : ''}
          ${terms === 'partial' ? html`<dt>Paying now</dt><dd>${money(recv / 100)}</dd><dt>Balance left</dt><dd><strong>${money((total - recv) / 100)}</strong></dd>` : ''}
          ${terms === 'unpaid' ? html`<dt>Payment</dt><dd><strong>Unpaid - balance ${money(total / 100)}</strong></dd>` : ''}
          <dt>Type</dt><dd>${lines.length ? 'Product sale' : extras.some((x) => x.type === 'rental') ? 'Rental' : 'Service'}</dd>
          <dt>${TYPE_NAMES[custType]}</dt><dd>${chosen.full_name}</dd>
          <dt>Cashier</dt><dd>${app.user.full_name}</dd>
          <dt>Date and time</dt><dd>Set by the system when the sale is saved</dd>
        </dl>
        <p class="muted" style="margin-bottom:0">Completing the sale saves it, deducts the stock and creates the receipt. Prices are checked again by the system when the sale is saved.</p>`,
      buttons: [
        { label: 'Back', onClick: (close) => close() },
        {
          label: 'Complete sale', kind: 'btn-success',
          onClick: async (close, el) => {
            try {
              const res = await post('/api/sales', {
                items: lines.map((l) => ({ product_id: l.p.id, quantity: l.qty })),
                payment_method: method,
                payment_terms: terms,
                amount_received: terms === 'unpaid' ? null : recv / 100,
                notes,
                member_id: memberId ? Number(memberId) : null,
                extras: extras.map((x) => ({ type: x.type, id: x.id, quantity: x.qty, due_at: x.due })),
              });
              close();
              cart.clear();
              extras = [];
              owned = [];
              received = '';
              memberId = '';
              chosen = null;
              custType = 'walkin';
              terms = 'full';
              notes = '';
              sessionStorage.removeItem(draftKey);
              toast(`Sale ${res.sale.transaction_no} completed.`, 'ok');
              await loadProducts();
              showReceipt(res.sale, res.company);
            } catch (e) {
              close();
              toast(e.message, 'bad');
              await loadProducts();  // stock may have changed
            }
          },
        },
      ],
    });
  }

  restoreDraft();
  await loadProducts();
}
