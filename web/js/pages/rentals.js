// Rentals: what is out, history, damage reports, and the rental equipment and services that can be sold.
import { get, post, put, del } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, money, dateTime, debounce } from '../util.js';
import { icon } from '../icons.js';
import { formModal, toast, confirmDelete } from '../ui.js';

export const EQUIPMENT_TYPES = { pistol: 'Pistol', rifle: 'Rifle', shotgun: 'Shotgun', sniper: 'Sniper', earmuffs: 'Earmuffs', eyewear: 'Eye protection', holster: 'Holster', other: 'Other' };
export const FIREARMS = ['pistol', 'rifle', 'shotgun', 'sniper'];
export const typeOptions = (chosen) => html`<option value="">Type...</option>${Object.entries(EQUIPMENT_TYPES).map(([v, l]) => html`<option value="${v}" ${v === chosen ? 'selected' : ''}>${l}</option>`)}`;

const badge = (cls, text) => html`<span class="badge ${cls}">${text}</span>`;

// today's date on this computer's clock, as YYYY-MM-DD
const today = () => new Date(Date.now() - new Date().getTimezoneOffset() * 60000).toISOString().slice(0, 10);

/** The LTOPF expiration date of a customer's gun, with a badge when it has run out. */
export const ltopfCell = (e) => (e.ltopf_expiry ? html`${e.ltopf_expiry} ${e.ltopf_expiry < today() ? badge('out', 'Expired') : ''}` : '-');

/**
 * Register a piece of equipment the customer owns. Firearms need the full gun info (model, caliber, serial
 * number, LTOPF expiration date and control number); the server enforces the same rule.
 * onSaved receives the saved equipment.
 */
export function registerEquipmentForm(memberId, onSaved, submitLabel = 'Register', eq = null) {
  const x = eq || {};
  formModal({
    title: eq ? "Edit the customer's equipment" : "Register the customer's equipment",
    submitLabel,
    size: 'wide',
    body: html`<div class="form-grid">
        <div class="field"><label>Type <span class="req">*</span></label><select name="equipment_type" required>${typeOptions(x.equipment_type || '')}</select></div>
        <div class="field"><label>Name or make <span class="req">*</span></label><input type="text" name="description" value="${x.description || ''}" maxlength="150" required placeholder="e.g. Glock"></div>
        <div class="field full"><strong>Gun info</strong><div class="hint">Required for pistols, rifles, shotguns and snipers.</div></div>
        <div class="field"><label>Model <span class="req gun-req hidden">*</span></label><input type="text" name="model" value="${x.model || ''}" maxlength="80" placeholder="e.g. 17 Gen 4"></div>
        <div class="field"><label>Calibre <span class="req gun-req hidden">*</span></label><input type="text" name="caliber" value="${x.caliber || ''}" maxlength="30" placeholder="e.g. 9mm, .45 ACP, 12 gauge"></div>
        <div class="field"><label>Serial # <span class="req gun-req hidden">*</span></label><input type="text" name="serial_no" value="${x.serial_no || ''}" maxlength="60"></div>
        <div class="field"><label>LTOPF control no. <span class="req gun-req hidden">*</span></label><input type="text" name="ltopf_control_no" value="${x.ltopf_control_no || ''}" maxlength="40"></div>
        <div class="field"><label>LTOPF expiration date <span class="req gun-req hidden">*</span></label><input type="date" name="ltopf_expiry" value="${x.ltopf_expiry || ''}" ${eq ? '' : html`min="${today()}"`}></div>
        <div class="field full"><label>Notes</label><input type="text" name="notes" value="${x.notes || ''}" maxlength="255"></div>
      </div>`,
    onOpen: (el) => {
      const type = $('[name=equipment_type]', el);
      const sync = () => {
        const gun = FIREARMS.includes(type.value);
        ['model', 'caliber', 'serial_no', 'ltopf_control_no', 'ltopf_expiry'].forEach((n) => { $(`[name=${n}]`, el).required = gun; });
        $$('.gun-req', el).forEach((s) => s.classList.toggle('hidden', !gun));
      };
      type.addEventListener('change', sync);
      sync();
    },
    onSubmit: async (v) => onSaved(eq ? await put(`/api/customer-equipment/${eq.id}`, v) : await post(`/api/members/${memberId}/equipment`, v)),
  });
}

// The details shown when a row is clicked.
const info = (r) => `Transaction: ${r.transaction_no}${r.released_by ? `\nReleased by: ${r.released_by}` : ''}${r.returned_by ? `\nReceived by: ${r.returned_by}` : ''}`
  + `${r.return_notes ? `\nReturn notes: ${r.return_notes}` : ''}${r.damaged ? `\nDamage: ${r.damage_notes}\nRepair cost: ${money(r.damage_cost)}` : ''}`;

// mode: "out" shows who handed it out; "history" also shows who took it back and whether it came back damaged;
// "damaged" is the Damage reports list. Without a mode (a member's profile) the officers are left out.
export function rentalTable(list, canReturn, mode = '', canRepair = false) {
  if (!list.length) return html`<div class="empty">${mode === 'damaged' ? 'No damaged equipment recorded.' : 'No rentals to show.'}</div>`;
  const state = (r) => {
    if (r.status === 'returned') return badge('ok', 'Returned');
    if (r.status === 'cancelled') return badge('muted', 'Cancelled');
    return r.overdue ? badge('out', 'Overdue') : badge('low', 'Out');
  };
  if (mode === 'damaged') {
    return html`<table class="list">
      <thead><tr><th>Equipment</th><th>Rented by</th><th>Returned</th><th>Received by</th><th>What is damaged</th><th class="num">Repair cost</th><th>Status</th><th></th></tr></thead>
      <tbody>${list.map((r) => html`<tr data-id="${r.id}" data-info="${info(r)}">
        <td>${r.asset_name} <span class="mono muted">${r.asset_code}</span></td><td>${r.member_name}</td><td>${dateTime(r.returned_at)}</td>
        <td>${r.returned_by || '-'}</td><td>${r.damage_notes}</td><td class="num">${money(r.damage_cost)}</td>
        <td>${r.damage_status === 'repaired' ? badge('ok', 'Repaired') : badge('out', 'Needs repair')}</td>
        <td class="actions">${canRepair && r.damage_status === 'open' ? html`<button class="btn btn-sm" type="button" data-repaired>Mark repaired</button>` : ''}</td>
      </tr>`)}</tbody></table>`;
  }
  const officers = mode === 'out' || mode === 'history';
  return html`<table class="list">
    <thead><tr><th>Equipment</th><th>Member</th><th>Started</th>${officers ? html`<th>Released by</th>` : ''}<th>Expected return</th><th>Actual return</th>${mode === 'history' ? html`<th>Received by</th>` : ''}<th>Status</th><th></th></tr></thead>
    <tbody>${list.map((r) => html`<tr data-id="${r.id}" data-info="${info(r)}">
      <td>${r.asset_name} <span class="mono muted">${r.asset_code}</span></td>
      <td>${r.member_name}</td><td>${dateTime(r.started_at)}</td>${officers ? html`<td>${r.released_by || '-'}</td>` : ''}<td>${dateTime(r.due_at)}</td>
      <td>${r.returned_at ? dateTime(r.returned_at) : '-'}</td>${mode === 'history' ? html`<td>${r.returned_by || '-'}</td>` : ''}
      <td>${state(r)}${r.damaged ? html` ${badge('out', 'Damaged')}` : ''}</td>
      <td class="actions">${canReturn && r.status === 'out' ? html`<button class="btn btn-sm" type="button" data-return>Return</button>` : ''}</td>
    </tr>`)}</tbody></table>`;
}

const TABS = {
  out: { label: 'Currently out' },
  history: { label: 'History' },
  assets: { label: 'Rental equipment', url: '/api/rental-assets', key: 'assets', add: 'Add equipment', noun: 'rental equipment', keep: 'retired' },
  services: { label: 'Services', url: '/api/services', key: 'services', add: 'Add service', noun: 'service', keep: 'inactive' },
  customers: { label: "Customers' equipment", url: '/api/customer-equipment', add: "Add customer's equipment", noun: "customer's equipment" },
  damaged: { label: 'Damage reports' },
};

export const trashButton = () => html`<button class="btn btn-sm btn-icon btn-danger" type="button" data-delete title="Delete" aria-label="Delete">${raw(icon('trash'))}</button>`;

export async function render(container) {
  const manage = app.can('inventory.manage');
  let tab = 'out';
  let list = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('history'))} Rentals</h1>
      <div class="actions"><button class="btn btn-primary hidden" id="add" type="button"></button></div>
    </div>
    <div class="tabs">${Object.entries(TABS).map(([id, t]) => html`<button type="button" data-tab="${id}" class="${id === tab ? 'active' : ''}">${t.label}</button>`)}</div>
    <div class="notice">Rental equipment is what the range lends out and gets back. Add each item once and set how many units there are. Renting is optional for every customer. A unit becomes available again after you press <strong>Return</strong> under Currently out. If it comes back damaged, tick that box and it is listed under <strong>Damage reports</strong>.</div>
    <div class="card flush"><div class="card-body table-wrap" id="r-table"></div></div>`);

  const assetStatus = (a) => {
    if (a.status !== 'active') return badge('muted', a.status === 'maintenance' ? 'Maintenance' : 'Retired');
    return a.rented ? badge('low', 'All rented out') : badge('ok', `Available ${a.available} of ${a.units}`);
  };

  async function load() {
    const t = TABS[tab];
    const add = $('#add', container);
    // registering a customer's own gun uses the same permission as the cashier at the counter
    const mayAdd = tab === 'customers' ? app.can('sales.create') && app.can('members.view') : manage;
    add.classList.toggle('hidden', !(mayAdd && t.add));
    add.textContent = t.add || '';

    if (tab === 'customers') {
      list = (await get('/api/customer-equipment')).equipment;
      mount($('#r-table', container), list.length ? html`<table class="list">
        <thead><tr><th>Type</th><th>Equipment</th><th>Model</th><th>Calibre</th><th>Serial #</th><th>LTOPF control no.</th><th>LTOPF expiration</th><th>Owner</th><th>Registered</th><th></th></tr></thead>
        <tbody>${list.map((e) => html`<tr data-id="${e.id}" data-info="Notes: ${e.notes || '-'}"><td>${EQUIPMENT_TYPES[e.equipment_type] || e.equipment_type}</td><td><strong>${e.description}</strong></td><td>${e.model || '-'}</td><td>${e.caliber || '-'}</td><td class="mono">${e.serial_no || '-'}</td>
          <td class="mono">${e.ltopf_control_no || '-'}</td><td>${ltopfCell(e)}</td>
          <td><a href="#/members?id=${e.member_id}">${e.member_name}</a> <span class="mono muted">${e.member_no}</span></td><td>${dateTime(e.created_at)}</td>
          <td class="actions"><button class="btn btn-sm btn-icon" type="button" data-edit-eq title="Edit this equipment">${raw(icon('edit'))}</button>${app.can('members.manage') ? trashButton() : ''}</td></tr>`)}</tbody></table>` : html`<div class="empty">No customer has registered their own equipment yet. Use the button above, or it appears here when a cashier registers it during a sale.</div>`);
      return;
    }
    if (!t.url) {
      const status = tab === 'out' ? 'out' : tab === 'damaged' ? 'damaged' : '';
      list = (await get('/api/rentals', status ? { status } : {})).rentals;
      mount($('#r-table', container), rentalTable(list, true, tab, manage));
      return;
    }
    list = (await get(t.url))[t.key];
    const assets = tab === 'assets';
    mount($('#r-table', container), list.length ? html`<table class="list">
      <thead><tr>${assets ? html`<th>Code</th><th>Type</th>` : ''}<th>Name</th><th class="num">${assets ? 'Rental fee' : 'Price'}</th><th>Status</th><th></th></tr></thead>
      <tbody>${list.map((x) => html`<tr data-id="${x.id}">
        ${assets ? html`<td class="mono">${x.asset_code}</td><td>${EQUIPMENT_TYPES[x.equipment_type]}</td>` : ''}<td>${x.name}</td>
        <td class="num">${money(assets ? x.rate : x.price)}</td>
        <td>${assets ? assetStatus(x) : x.status === 'active' ? badge('ok', 'Active') : badge('muted', 'Inactive')}</td>
        <td class="actions">${manage ? html`<button class="btn btn-sm btn-icon" type="button" data-edit title="Edit">${raw(icon('edit'))}</button>${trashButton()}` : ''}</td>
      </tr>`)}</tbody></table>` : html`<div class="empty">Nothing here yet.</div>`);
  }

  function edit(item) {
    const t = TABS[tab];
    const assets = tab === 'assets';
    const x = item || { asset_code: '', name: '', rate: '', price: '', units: 1, status: 'active' };
    const statuses = assets ? ['active', 'maintenance', 'retired'] : ['active', 'inactive'];
    formModal({
      title: item ? `Edit ${x.name}` : t.add,
      size: 'narrow',
      body: html`
        ${assets ? html`<div class="field"><label>Equipment code <span class="req">*</span></label><input type="text" name="asset_code" value="${x.asset_code}" maxlength="40" required></div>` : ''}
        ${assets ? html`<div class="field"><label>Type <span class="req">*</span></label><select name="equipment_type" required>${typeOptions(item ? x.equipment_type : '')}</select></div>` : ''}
        ${assets ? html`<div class="field"><label>Caliber</label><input type="text" name="caliber" value="${x.caliber || ''}" maxlength="30" placeholder="e.g. 9mm, .45 ACP, 12 gauge"><div class="hint">Used to check that the ammunition fits the firearm.</div></div>` : ''}
        <div class="field"><label>Name <span class="req">*</span></label><input type="text" name="name" value="${x.name}" maxlength="120" required></div>
        <div class="field"><label>${assets ? 'Rental fee' : 'Price'} <span class="req">*</span></label><input type="number" name="${assets ? 'rate' : 'price'}" value="${assets ? x.rate : x.price}" min="0" step="0.01" required></div>
        ${assets ? html`<div class="field"><label>Number of units <span class="req">*</span></label><input type="number" name="units" value="${x.units}" min="1" max="1000" step="1" required>
          <div class="hint">How many identical pieces the range owns, e.g. 5 earmuffs. Use 1 for a single firearm with its own code.</div></div>` : ''}
        <div class="field"><label>Status</label><select name="status">${statuses.map((s) => html`<option value="${s}" ${s === x.status ? 'selected' : ''}>${s}</option>`)}</select></div>`,
      onSubmit: async (v) => {
        if (item) await put(`${t.url}/${item.id}`, v);
        else await post(t.url, v);
        toast('Saved.', 'ok');
        await load();
      },
    });
  }

  // returning an item; a damaged one goes to Damage reports
  function giveBack(rental) {
    formModal({
      title: `Return ${rental.asset_name}`,
      size: 'narrow',
      submitLabel: 'Mark as returned',
      body: html`<div class="field"><label>Notes about its condition (optional)</label><input type="text" name="notes" maxlength="255"></div>
        <div class="field" style="margin-top:10px"><label class="check-row"><input type="checkbox" name="damaged"> It came back damaged or needs repair</label></div>
        <div id="damage-box" class="hidden">
          <div class="field" style="margin-top:10px"><label>What is damaged <span class="req">*</span></label><input type="text" name="damage_notes" maxlength="255" placeholder="e.g. Cracked grip, missing magazine"></div>
          <div class="field" style="margin-top:10px"><label>Estimated repair cost (optional)</label><input type="number" name="damage_cost" min="0" step="0.01"></div>
          <div class="hint">It is then listed under Damage reports, with who rented it and who received it.</div>
        </div>`,
      onOpen: (el) => {
        const box = $('#damage-box', el), check = $('input[name=damaged]', el);
        check.addEventListener('change', () => {
          box.classList.toggle('hidden', !check.checked);
          $('input[name=damage_notes]', el).required = check.checked;
        });
      },
      onSubmit: async (v) => {
        await post(`/api/rentals/${rental.id}/return`, { notes: v.notes, damaged: !!v.damaged, damage_notes: v.damage_notes || '', damage_cost: v.damage_cost || 0 });
        toast(v.damaged ? 'Equipment returned and added to Damage reports.' : 'Equipment returned.', 'ok');
        await load();
      },
    });
  }

  $$('.tabs button', container).forEach((b) => b.addEventListener('click', () => {
    tab = b.dataset.tab;
    $$('.tabs button', container).forEach((x) => x.classList.toggle('active', x === b));
    load().catch((e) => toast(e.message, 'bad'));
  }));
  // the server refuses records that were sold or rented, so history stays complete
  async function removeItem(item) {
    const t = TABS[tab];
    const name = item.name || item.description;
    const hint = t.keep ? ` If it was already used, set it to ${t.keep} instead.` : '';
    const deleted = await confirmDelete({
      title: `Delete ${t.noun}`,
      message: html`<p style="margin:0">Delete <strong>${name}</strong>?</p><p class="muted">It goes to the Recycle Bin.${hint}</p>`,
      request: (pin) => del(`${t.url}/${item.id}`, { pin }),
    });
    if (deleted) { toast('Deleted. You can restore it from the Recycle Bin.', 'ok'); await load(); }
  }
  // step 1: whose equipment it is; step 2: the same form the cashier sees during a sale
  async function pickCustomer() {
    const members = (await get('/api/members', { status: 'active', type: 'all' })).members;
    if (!members.length) { toast('There are no active customers yet. Add the customer under Members first.', 'bad'); return; }
    // customers that have no equipment registered yet come first; only the first 10 matches are shown
    const owners = new Set(list.map((x) => x.member_id));
    const ranked = [...members].sort((a, b) => owners.has(a.id) - owners.has(b.id) || a.full_name.localeCompare(b.full_name));
    const matches = (q) => {
      const s = q.trim().toLowerCase();
      return ranked.filter((m) => !s || `${m.full_name} ${m.member_no}`.toLowerCase().includes(s)).slice(0, 10);
    };
    const drawOptions = (el, q) => {
      const found = matches(q);
      mount($('select[name=member_id]', el), found.length
        ? html`${found.map((m) => html`<option value="${m.id}">${m.full_name} (${m.member_no})${owners.has(m.id) ? '' : ' - no equipment yet'}</option>`)}`
        : html`<option value="" disabled>No customer found</option>`);
    };
    formModal({
      title: "Add customer's equipment",
      submitLabel: 'Next',
      body: html`<div class="field"><label>Customer <span class="req">*</span></label>
        <div class="searchbox">${raw(icon('search'))}<input type="text" id="cust-search" placeholder="Search name or customer number..." autocomplete="off"></div>
        <select name="member_id" size="6" required style="margin-top:8px"></select>
        <div class="hint">Up to 10 customers are shown. Those with no equipment yet are listed first.</div></div>`,
      onOpen: (el) => {
        drawOptions(el, '');
        $('#cust-search', el).addEventListener('input', debounce((e) => drawOptions(el, e.target.value), 150));
      },
      onSubmit: async (v) => {
        setTimeout(() => registerEquipmentForm(Number(v.member_id), async () => { toast('Equipment registered.', 'ok'); await load(); }, 'Save'), 0);
      },
    });
  }
  $('#add', container).addEventListener('click', () => (tab === 'customers' ? pickCustomer().catch((e) => toast(e.message, 'bad')) : edit(null)));
  $('#r-table', container).addEventListener('click', (e) => {
    const row = e.target.closest('tr[data-id]');
    if (!row) return;
    const item = list.find((x) => String(x.id) === row.dataset.id);
    if (e.target.closest('[data-return]')) giveBack(item);
    if (e.target.closest('[data-edit]')) edit(item);
    if (e.target.closest('[data-edit-eq]')) registerEquipmentForm(item.member_id, async () => { toast('Equipment saved.', 'ok'); await load(); }, 'Save changes', item);
    if (e.target.closest('[data-delete]')) removeItem(item);
    if (e.target.closest('[data-repaired]')) {
      post(`/api/rentals/${item.id}/repaired`).then(() => { toast('Marked as repaired.', 'ok'); return load(); }).catch((err) => toast(err.message, 'bad'));
    }
  });
  await load();
}
