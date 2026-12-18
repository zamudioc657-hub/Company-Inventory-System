import { get, post, put, del } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, num, money, dateOnly, dateTime, debounce } from '../util.js';
import { icon } from '../icons.js';
import { rentalTable, registerEquipmentForm, ltopfCell, trashButton, EQUIPMENT_TYPES } from './rentals.js';
import { walkinForm, customerRequiredFields, changeTypeForm, canChangeType, typeOf, render as renderWalkins } from './walkins.js';
import { serverList, formModal, confirmDelete, toast, zoomable, backButton } from '../ui.js';

const avatar = (m, big = false) => (m.photo
  ? zoomable(m.photo, m.full_name, big ? 'thumb avatar-big' : 'thumb', big ? 'big' : 'small')
  : html`<div class="thumb ph ${big ? 'avatar-big' : ''}">${raw(icon('user'))}</div>`);

const TYPE_LABEL = { member: 'Member', regular: 'Regular customer', walkin: 'Walk-in' };

const statusBadge = (m) => (m.status === 'active' ? html`<span class="badge ok">Active</span>` : html`<span class="badge muted">Inactive</span>`);

export async function render(container, query) {
  const manage = app.can('members.manage');
  if (query && query.id) return renderProfile(container, query.id, manage);
  // All comes first and is the page people land on; the others follow it
  const tabs = [app.can('members.view') && app.can('sales.create') && ['all', 'All'], app.can('members.view') && ['members', 'Members'],
    app.can('sales.create') && ['regulars', 'Regular Customers'], app.can('sales.create') && ['walkins', 'Walk-in Customers']].filter(Boolean);
  const tab = query && tabs.some(([id]) => id === query.tab) ? query.tab : tabs[0][0];
  mount(container, html`<div class="tabs">${tabs.map(([id, label]) => html`<button type="button" data-tab="${id}" class="${id === tab ? 'active' : ''}">${label}</button>`)}</div><div id="sub"></div>`);
  container.querySelector('.tabs').addEventListener('click', (e) => {
    const b = e.target.closest('[data-tab]');
    if (b) location.hash = `#/members?tab=${b.dataset.tab}`;
  });
  const sub = $('#sub', container);
  if (tab === 'all') return renderList(sub, manage, true);
  return tab === 'members' ? renderList(sub, manage) : renderWalkins(sub, tab === 'regulars');
}

// ---------------------------------------------------------------- list
// all = every customer (members, regular customers and walk-ins) in one list
async function renderList(container, manage, all = false) {
  const filters = { search: '', status: '', type: all ? 'all' : 'member' };
  let list = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('idcard'))} ${all ? 'All Customers' : 'Members'}</h1>
      <span class="sub" id="mem-count"></span>
      <div class="actions">${manage && !all ? html`<button class="btn btn-primary" id="add" type="button">${raw(icon('plus'))} Add member</button>` : ''}</div>
    </div>
    <div class="filters">
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="m-search" placeholder="Search by name, number or contact number..."></div>
      ${all ? html`<select id="m-kind"><option value="all">All types</option><option value="member">Members</option><option value="walkin">Walk-in and regular customers</option></select>` : ''}
      <select id="m-status"><option value="">All statuses</option><option value="active">Active</option><option value="inactive">Inactive</option></select>
    </div>
    <div class="card flush"><div class="card-body table-wrap" id="mem-table"></div></div>`);

  const drawTable = (list) => list.length ? html`
      <table class="list">
        <thead><tr><th></th><th>${all ? 'Number' : 'Member no.'}</th><th>Name</th>${all ? html`<th>Type</th>` : ''}<th>Contact number</th>${manage ? html`<th class="num">Transactions</th><th class="num">Total spent</th>` : ''}<th>Joined</th><th>Status</th><th></th></tr></thead>
        <tbody>${list.map((m) => html`
          <tr class="${m.status === 'inactive' ? 'dim' : ''}" data-id="${m.id}" data-customer="${m.id}" data-name="${m.full_name}" data-photo="${m.photo || ''}">
            <td>${avatar(m)}</td>
            <td class="mono">${m.member_no}</td>
            <td><a href="#/members?id=${m.id}"><strong>${m.full_name}</strong></a></td>
            ${all ? html`<td>${TYPE_LABEL[typeOf(m)]}</td>` : ''}
            <td class="nowrap">${m.phone}</td>
            ${manage ? html`<td class="num">${num(m.transaction_count)}</td><td class="num">${money(m.total_spent)}</td>` : ''}
            <td data-sort="${m.joined_at}">${dateOnly(m.joined_at)}</td>
            <td>${statusBadge(m)}</td>
            <td class="actions">
              <a class="btn btn-sm btn-icon" href="#/members?id=${m.id}" title="Open profile">${raw(icon('eye'))}</a>
              ${canChangeType(m) ? html`<button class="btn btn-sm" data-act="type" title="Make a member or a regular customer${m.customer_type === 'member' ? ' (ends the membership)' : ''}">${raw(icon('user'))} Change type</button>` : ''}
              ${manage ? html`<button class="btn btn-sm btn-icon" data-act="edit" title="Edit">${raw(icon('edit'))}</button>
                <button class="btn btn-sm btn-icon btn-danger" data-act="delete" title="Delete">${raw(icon('trash'))}</button>` : ''}
            </td>
          </tr>`)}</tbody>
      </table>` : html`<div class="empty">No ${all ? 'customers' : 'members'} found.</div>`;
  const load = serverList($('#mem-table', container), '/api/members', 'members', filters, drawTable, (rows, total) => {
    list = rows;
    $('#mem-count', container).textContent = `${total} ${all ? 'customers' : 'members'}`;
  });

  $('#mem-table', container).addEventListener('click', async (e) => {
    const act = e.target.closest('[data-act]');
    if (!act) return;
    const m = list.find((x) => String(x.id) === act.closest('tr').dataset.id);
    if (act.dataset.act === 'type') return changeTypeForm(m, load);
    if (act.dataset.act === 'edit') return editCustomer(m.id, load);
    await deleteMember(m, load);
  });
  const kind = $('#m-kind', container);
  if (kind) kind.addEventListener('change', (e) => { filters.type = e.target.value; load(); });
  $('#m-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); load(); }));
  $('#m-status', container).addEventListener('change', (e) => { filters.status = e.target.value; load(); });
  const add = $('#add', container);
  if (add) add.addEventListener('click', () => memberForm(null, load));
  await load();
}

// ---------------------------------------------------------------- profile
function membershipTimeline(events) {
  if (!events) return '';
  const labels = { activated: 'Membership activated', terminated: 'Membership ended', reactivated: 'Membership reactivated' };
  return html`
    <h2 class="section-title">Membership history</h2>
    <div class="card"><div class="card-body">
      ${!events.length ? html`<span class="muted">No membership events recorded.</span>` : html`
        <ol class="membership-timeline" aria-label="Membership history, newest first">
          ${events.slice().reverse().map((e) => html`
            <li>
              <strong>${labels[e.event]}</strong>
              <div class="muted">${dateTime(e.changed_at)} · ${e.actor || 'User #' + e.changed_by}</div>
              ${e.reason ? html`<div>Reason: ${e.reason}</div>` : ''}
            </li>`)}
        </ol>
        ${events[0].event === 'terminated' ? html`<small class="muted">Earlier membership start dates were not recorded.</small>` : ''}`}
    </div></div>`;
}

async function renderProfile(container, id, manage) {
  let m;
  try { m = await get(`/api/members/${id}`); } catch (e) {
    mount(container, html`<div class="notice bad">${e.message}</div><p>${backButton('#/members', 'Back to members')}</p>`);
    return;
  }
  const reload = () => renderProfile(container, id, manage);
  const equipment = app.can('sales.create') ? (await get(`/api/members/${id}/equipment`)).equipment : null;

  mount(container, html`
    <div class="page-head">${backButton(m.regular ? '#/members?tab=regulars' : m.customer_type === 'walkin' ? '#/members?tab=walkins' : '#/members?tab=members', 'Back to the list')}</div>
    <div class="card profile-card">
      <div class="profile-head">
        ${avatar(m, true)}
        <div class="profile-id">
          <h1>${m.full_name}</h1>
          <div class="profile-sub"><span class="badge info">${TYPE_LABEL[typeOf(m)]}</span>${statusBadge(m)}<span class="mono">${m.member_no}</span></div>
        </div>
        <div class="profile-actions">
          ${canChangeType(m) ? html`<button class="btn" id="chtype" type="button">${raw(icon('user'))} Change type</button>` : ''}
          ${manage ? html`<button class="btn btn-primary" id="edit" type="button">${raw(icon('edit'))} Edit profile</button>` : ''}
        </div>
      </div>
    </div>
    <div class="profile-grid">
      <div class="card"><div class="card-head">About</div><div class="card-body">
        <p class="pre profile-about">${m.notes || 'No notes yet.'}</p>
        <dl class="kv">
          <dt>Registered</dt><dd>${dateOnly(m.joined_at)}</dd>
          ${m.email !== undefined ? html`<dt>Email address</dt><dd>${m.email || '-'}</dd>` : ''}
          <dt>Contact number</dt><dd>${m.phone ? html`<a href="tel:${m.phone}">${m.phone}</a>` : '-'}</dd>
          ${m.id_type ? html`<dt>ID presented</dt><dd>${m.id_type}<div class="sub muted mono">${m.id_number}</div></dd>` : ''}
        </dl>
      </div></div>
      <div>
        <h2 class="section-title" style="margin-top:0">Customer record</h2>
        <div class="card"><div class="card-body"><dl class="kv">
          <dt>Customer number</dt><dd class="mono">${m.member_no}</dd>
          <dt>Customer type</dt><dd>${TYPE_LABEL[typeOf(m)]}</dd>
          <dt>Account status</dt><dd>${m.status === 'active' ? 'Active' : 'Inactive'}</dd>
          ${m.total_spent !== undefined ? html`<dt>Completed transactions</dt><dd>${num(m.transaction_count)} (${money(m.total_spent)})</dd>` : ''}
        </dl></div></div>

        ${membershipTimeline(m.membership_history)}

        ${equipment ? html`<h2 class="section-title">Own equipment</h2>
        <div class="card flush"><div class="card-body table-wrap" id="eq-list">${equipmentTable(equipment)}</div></div>
        <p><button class="btn btn-sm" id="add-eq" type="button">${raw(icon('plus'))} Register equipment</button></p>` : ''}

        <h2 class="section-title">Transaction history</h2>
        ${m.history_visible ? html`<div class="card flush"><div class="card-body table-wrap">${transactionTable(m.transactions)}</div></div>`
          : html`<div class="notice">Your role cannot view other people's transactions.</div>`}

        <h2 class="section-title">Products used or bought</h2>
        ${m.history_visible ? html`<div class="card flush"><div class="card-body table-wrap">${productTable(m.products_used)}</div></div>`
          : html`<div class="notice">Your role cannot view other people's transactions.</div>`}

        <h2 class="section-title">Rental history</h2>
        ${m.history_visible ? html`<div class="card flush"><div class="card-body table-wrap">${rentalTable(m.rentals, false)}</div></div>`
          : html`<div class="notice">Your role cannot view other people's transactions.</div>`}
      </div>
    </div>`);
  const edit = $('#edit', container);
  if (edit) edit.addEventListener('click', () => (m.customer_type === 'walkin' ? walkinForm(m, reload) : memberForm(m, reload)));
  const chtype = $('#chtype', container);
  if (chtype) chtype.addEventListener('click', () => changeTypeForm(m, reload));
  const addEq = $('#add-eq', container);
  if (addEq) addEq.addEventListener('click', () => registerEquipmentForm(m.id, async () => { toast('Equipment registered.', 'ok'); await reload(); }));
  const eqList = $('#eq-list', container);
  if (eqList) eqList.addEventListener('click', async (e) => {
    const button = e.target.closest('[data-edit-eq], [data-delete]');
    if (!button) return;
    const item = equipment.find((x) => String(x.id) === button.closest('tr').dataset.id);
    if (button.matches('[data-edit-eq]')) registerEquipmentForm(m.id, async () => { toast('Equipment saved.', 'ok'); await reload(); }, 'Save changes', item);
    else if (await deleteEquipment(item)) await reload();
  });
}

// the server refuses equipment that is on a sale, so history stays complete
async function deleteEquipment(item) {
  const deleted = await confirmDelete({
    title: "Delete customer's equipment",
    message: html`<p style="margin:0">Delete <strong>${item.description}</strong>?</p><p class="muted">It goes to the Recycle Bin.</p>`,
    request: (pin) => del(`/api/customer-equipment/${item.id}`, { pin }),
  });
  if (deleted) toast('Deleted. You can restore it from the Recycle Bin.', 'ok');
  return deleted;
}

function equipmentTable(list) {
  if (!list.length) return html`<div class="empty">No own equipment registered yet.</div>`;
  return html`<table class="list">
    <thead><tr><th>Type</th><th>Equipment</th><th>Model</th><th>Calibre</th><th>Serial #</th><th>LTOPF control no.</th><th>LTOPF expiration</th><th></th></tr></thead>
    <tbody>${list.map((e) => html`<tr data-id="${e.id}"><td>${EQUIPMENT_TYPES[e.equipment_type] || e.equipment_type}</td><td><strong>${e.description}</strong></td>
      <td>${e.model || '-'}</td><td>${e.caliber || '-'}</td><td class="mono">${e.serial_no || '-'}</td><td class="mono">${e.ltopf_control_no || '-'}</td><td>${ltopfCell(e)}</td><td class="actions"><button class="btn btn-sm btn-icon" type="button" data-edit-eq title="Edit this equipment" aria-label="Edit">${raw(icon('edit'))}</button>${app.can('members.manage') ? trashButton() : ''}</td></tr>`)}</tbody></table>`;
}

function transactionTable(list) {
  if (!list.length) return html`<div class="empty">No transactions are linked to this member yet.</div>`;
  return html`<table class="list">
    <thead><tr><th>Date</th><th>Transaction</th><th class="num">Items</th><th class="num">Total</th><th>Payment</th><th>Status</th></tr></thead>
    <tbody>${list.map((s) => html`<tr class="${s.status === 'voided' ? 'dim' : ''}">
      <td>${dateTime(s.created_at)}</td><td class="mono">${s.transaction_no}</td><td class="num">${num(s.item_count)}</td>
      <td class="num">${money(s.total)}</td><td>${s.payment_method}</td>
      <td>${s.status === 'voided' ? html`<span class="badge out">Voided</span>` : html`<span class="badge ok">Completed</span>`}</td>
    </tr>`)}</tbody></table>`;
}

function productTable(list) {
  if (!list.length) return html`<div class="empty">No products yet. Items appear here once the member has completed transactions.</div>`;
  return html`<table class="list">
    <thead><tr><th>Product</th><th>Code</th><th class="num">Quantity</th><th class="num">Times</th><th class="num">Spent</th><th>Last</th></tr></thead>
    <tbody>${list.map((u) => html`<tr>
      <td>${u.name}</td><td class="mono">${u.sku}</td><td class="num">${num(u.quantity)}</td><td class="num">${num(u.times_bought)}</td>
      <td class="num">${money(u.total_spent)}</td><td>${dateOnly(u.last_used)}</td>
    </tr>`)}</tbody></table>`;
}

// ---------------------------------------------------------------- add / edit / delete
function memberForm(m, done) {
  const isNew = !m;
  m = m || { member_no: '', full_name: '', phone: '', email: '', notes: '', status: 'active', photo: '' };
  formModal({
    title: isNew ? 'Add member' : `Edit member - ${m.full_name}`,
    size: 'wide',
    body: html`
      <div class="form-grid">
        <div class="field full"><label>Full name <span class="req">*</span></label><input type="text" name="full_name" value="${m.full_name}" maxlength="120" required></div>
        <div class="field"><label>Status</label><select name="status"><option value="active" ${m.status === 'active' ? 'selected' : ''}>Active</option><option value="inactive" ${m.status === 'inactive' ? 'selected' : ''}>Inactive</option></select></div>
        ${customerRequiredFields(m)}
        <div class="field"><label>Email address</label><input type="email" name="email" value="${m.email}" maxlength="120"></div>
        <div class="field full"><label>Notes</label><textarea name="notes" rows="2" maxlength="500">${m.notes}</textarea></div>
        <div class="field full"><label>Profile picture</label>
          <div class="img-edit">
            <div id="img-preview"></div>
            <div><input type="file" id="img-file" accept="image/png,image/jpeg,image/gif,image/webp"> <button type="button" class="btn btn-sm hidden" id="img-clear">Remove</button>
              <div class="hint">PNG, JPG, GIF or WEBP, up to 2 MB. Optional.</div></div>
            <input type="hidden" name="photo" value="${m.photo || ''}">
          </div></div>
      </div>`,
    onOpen: (el) => wirePhoto(el),
    onSubmit: async (v) => {
      if (isNew) await post('/api/members', v);
      else await put(`/api/members/${m.id}`, v);
      toast('Member saved.', 'ok');
      await done();
    },
  });
}

export async function editCustomer(id, onSaved) {
  try {
    const m = await get(`/api/members/${id}/edit`);
    return m.customer_type === 'walkin' ? walkinForm(m, onSaved) : memberForm(m, onSaved);
  } catch (e) { toast(e.message, 'bad'); }
}

export function wirePhoto(el, uploadUrl = '/api/members/uploads') {
  const file = $('#img-file', el), hidden = $('input[name=photo]', el), clear = $('#img-clear', el), prev = $('#img-preview', el);
  const show = () => {
    const v = hidden.value;
    mount(prev, v ? zoomable(v, 'Profile picture', 'thumb preview', 'big') : html`<div class="thumb ph preview">${raw(icon('user'))}</div>`);
    clear.classList.toggle('hidden', !v);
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
        hidden.value = (await post(uploadUrl, { data: String(reader.result).split(',')[1] })).path;
        show();
      } catch (e) { toast(e.message, 'bad'); file.value = ''; }
    };
    reader.readAsDataURL(f);
  });
}

export async function deleteMember(m, done) {
  const deleted = await confirmDelete({
    title: 'Delete member',
    message: html`<p style="margin:0">Delete <strong>${m.full_name}</strong>?</p><p class="muted">Members with transactions cannot be deleted. Set them to inactive instead. A deleted member goes to the Recycle Bin.</p>`,
    request: (pin) => del(`/api/members/${m.id}`, { pin }),
  });
  if (deleted) { toast('Member deleted. It is in the Recycle Bin.', 'ok'); done(); }
}
