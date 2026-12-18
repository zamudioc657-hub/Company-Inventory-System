// Walk-in customers: registered at the counter with the ID they present and any firearm papers.
import { get, post, put } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, dateOnly, debounce } from '../util.js';
import { icon } from '../icons.js';
import { serverList, formModal, confirmDialog, toast, zoomable, pinField } from '../ui.js';
import { wirePhoto, deleteMember, editCustomer } from './members.js';

export const ID_TYPES = ['National ID (PhilSys)', 'PhilHealth', 'Pag-IBIG', "Driver's License", 'Passport', 'UMID / SSS', "Voter's ID", 'Other'];

/** The contact number and ID every customer must give, whether member, walk-in or regular. */
export const customerRequiredFields = (x) => html`
  <div class="field"><label>Contact number <span class="req">*</span></label><input type="text" name="phone" value="${x.phone || ''}" maxlength="40" required></div>
  <div class="field"><label>Personal ID presented <span class="req">*</span></label>
    <select name="id_type" required><option value="">Choose...</option>${ID_TYPES.map((t) => html`<option value="${t}" ${t === x.id_type ? 'selected' : ''}>${t}</option>`)}</select></div>
  <div class="field"><label>ID number <span class="req">*</span></label><input type="text" name="id_number" value="${x.id_number || ''}" maxlength="40" required></div>`;

/** Register (w = null) or edit a walk-in. onSaved receives the saved record. */
export function walkinForm(w, onSaved, regular = false) {
  const x = w || { full_name: '', phone: '', id_type: '', id_number: '', status: 'active' };
  formModal({
    title: w ? `Edit customer - ${w.full_name}` : regular ? 'Add regular customer' : 'Register walk-in customer',
    size: 'wide',
    body: html`
      <div class="form-grid">
        <div class="field"><label>Full name <span class="req">*</span></label><input type="text" name="full_name" value="${x.full_name}" maxlength="120" required></div>
        ${customerRequiredFields(x)}
        <div class="field full"><label>Profile picture</label>
          <div class="img-edit"><div id="img-preview"></div>
            <div><input type="file" id="img-file" accept="image/png,image/jpeg,image/gif,image/webp"> <button type="button" class="btn btn-sm hidden" id="img-clear">Remove</button>
              <div class="hint">PNG, JPG, GIF or WEBP, up to 2 MB. Optional.</div></div>
            <input type="hidden" name="photo" value="${x.photo || ''}"></div></div>
        <div class="field full"><div class="hint">Gun info and LTOPF are asked when the customer's own firearm is registered (during a sale, or in the customer's profile).</div></div>
        ${w ? html`<div class="field"><label>Status</label><select name="status"><option value="active" ${x.status === 'active' ? 'selected' : ''}>Active</option><option value="inactive" ${x.status === 'inactive' ? 'selected' : ''}>Inactive</option></select></div>` : ''}
      </div>`,
    onOpen: (el) => wirePhoto(el, '/api/walkins/uploads'),
    onSubmit: async (v) => {
      // keep what the walk-in form does not show
      const saved = w ? await put(`/api/members/${w.id}`, { email: w.email || '', notes: w.notes || '', ...v }) : await post('/api/walkins', regular ? { ...v, regular: true } : v);
      toast(`Customer ${saved.member_no} saved.`, 'ok');
      await onSaved(saved);
    },
  });
}

const TYPES = [['member', 'Member'], ['regular', 'Regular customer'], ['walkin', 'New walk-in customer']];
const isAdmin = () => ['admin', 'super_admin'].includes(app.user.role);
export const typeOf = (c) => (c.customer_type === 'member' ? 'member' : c.regular ? 'regular' : 'walkin');

// Where a customer may go: a new walk-in can become regular or member, a regular customer a member, and a
// member only a regular customer again. Nobody goes back to new walk-in. The server enforces the same rules.
const NEXT = { walkin: ['regular', 'member'], regular: ['member'], member: ['regular'] };

// Why a member becomes a regular customer again (the last choice asks for words).
const END_REASONS = ['Membership expired', 'Membership was not renewed', "At the member's request", 'Broke the range rules', 'Other'];

/** Whether the signed-in user may change this customer's type at all (only an admin or super admin ends a membership). */
export const canChangeType = (c) => app.can('sales.create') && (c.customer_type !== 'member' || isAdmin());

/**
 * Move a customer to member or regular customer; the record and history stay.
 * An admin or super admin only confirms a new member; staff must have an admin type their credentials.
 * A member who becomes a regular customer again needs a reason and the admin's own PIN.
 * The server makes the same checks.
 */
export function changeTypeForm(c, onDone) {
  const current = typeOf(c);
  const options = NEXT[current].map((k) => TYPES.find(([x]) => x === k));
  const label = (k) => TYPES.find(([x]) => x === k)[1];
  formModal({
    title: `Change customer type - ${c.full_name}`,
    submitLabel: 'Change type',
    body: html`
      <p style="margin-top:0">${c.full_name} (${c.member_no}) is now: <strong>${label(current)}</strong>. All records, history and the customer number stay.</p>
      <div class="field"><label>Change to</label><select name="type">${options.map(([k, l]) => html`<option value="${k}">${l}</option>`)}</select></div>
      <div id="approval" class="hidden">
        <div class="notice">An <strong>admin or super admin</strong> must approve a new member. Ask them to type their own username and password below.</div>
        <div class="field"><label>Approver's username <span class="req">*</span></label><input type="text" name="approver_username" autocomplete="off"></div>
        <div class="field"><label>Approver's password <span class="req">*</span></label><input type="password" name="approver_password" autocomplete="new-password"></div>
      </div>
      <div id="ending" class="hidden">
        <div class="field"><label>Why is this member becoming a regular customer? <span class="req">*</span></label>
          <select name="reason_choice"><option value="">Choose a reason...</option>${END_REASONS.map((r) => html`<option value="${r}">${r}</option>`)}</select></div>
        <div class="field hidden" id="reason-other"><label>Write the reason <span class="req">*</span></label><input type="text" name="reason_text" maxlength="200" autocomplete="off"></div>
        ${pinField()}
      </div>`,
    onOpen: (el) => {
      const sync = () => {
        const to = $('select[name=type]', el).value;
        const approve = to === 'member' && !isAdmin();
        const ending = current === 'member' && to === 'regular';
        $('#approval', el).classList.toggle('hidden', !approve);
        $$('#approval input', el).forEach((i) => { i.required = approve; });
        $('#ending', el).classList.toggle('hidden', !ending);
        $('select[name=reason_choice]', el).required = ending;
        $('input[name=pin]', el).required = ending;
        const other = ending && $('select[name=reason_choice]', el).value === 'Other';
        $('#reason-other', el).classList.toggle('hidden', !other);
        $('input[name=reason_text]', el).required = other;
      };
      $('select[name=type]', el).addEventListener('change', sync);
      $('select[name=reason_choice]', el).addEventListener('change', sync);
      sync();
    },
    onSubmit: async (v) => {
      if (v.type === 'member' && isAdmin() && !(await confirmDialog({
        title: 'Make this customer a member?',
        message: html`<p style="margin:0">Are you sure you want to make <strong>${c.full_name}</strong> (${c.member_no}) a member? All records, history and the customer number stay.</p>`,
        confirmLabel: 'Yes, make member',
      }))) return false;
      const ending = current === 'member';
      const reason = v.reason_choice === 'Other' ? v.reason_text : v.reason_choice;
      const saved = await post(`/api/customers/${c.id}/type`, {
        type: v.type,
        approver_username: v.approver_username || '',
        approver_password: v.approver_password || '',
        reason: ending ? reason : '',
        pin: ending ? v.pin : '',
      });
      toast(`${saved.full_name} is now ${label(typeOf(saved)).toLowerCase()} (${saved.member_no}).`, 'ok');
      await onDone();
    },
  });
}
export async function render(container, regulars = false) {
  const manage = app.can('members.manage');
  const filters = { search: '', kind: regulars ? 'regular' : 'new' };
  let list = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('user'))} ${regulars ? 'Regular Customers' : 'Walk-in Customers'}</h1>
      <span class="sub" id="w-count"></span>
      <div class="actions"><button class="btn btn-primary" id="add" type="button">${raw(icon('plus'))} ${regulars ? 'Add regular customer' : 'Register walk-in'}</button></div>
    </div>
    ${regulars ? html`<div class="notice">A walk-in becomes a regular customer after completing 2 transactions, or when staff register them as regular straight away.</div>` : ''}
    <div class="filters"><div class="searchbox grow">${raw(icon('search'))}<input type="text" id="w-search" placeholder="Search by name, number or contact number..."></div></div>
    <div class="card flush"><div class="card-body table-wrap" id="w-table"></div></div>`);

  const drawTable = (list) => list.length ? html`<table class="list">
      <thead><tr><th>Photo</th><th>Number</th><th>Name</th><th>Contact number</th><th>ID presented</th><th>Registered</th><th></th></tr></thead>
      <tbody>${list.map((w) => html`<tr data-id="${w.id}" data-customer="${w.id}" data-name="${w.full_name}" data-photo="${w.photo || ''}" class="${w.status === 'inactive' ? 'dim' : ''}">
        <td>${w.photo ? zoomable(w.photo, w.full_name) : html`<div class="thumb ph">${raw(icon('user'))}</div>`}</td>
        <td class="mono">${w.member_no}</td>
        <td>${app.can('members.view') ? html`<a href="#/members?id=${w.id}"><strong>${w.full_name}</strong></a>` : w.full_name}</td>
        <td>${w.phone}</td>
        <td class="mono">${w.id_masked || '-'}</td>
        <td data-sort="${w.joined_at}">${dateOnly(w.joined_at)}</td>
        <td class="actions">
          ${app.can('members.view') ? html`<a class="btn btn-sm btn-icon" href="#/members?id=${w.id}" title="Open profile">${raw(icon('eye'))}</a>` : ''}
          ${canChangeType(w) ? html`<button class="btn btn-sm" type="button" data-type title="Make a regular customer or a member">${raw(icon('user'))} Change type</button>` : ''}
          ${manage ? html`<button class="btn btn-sm btn-icon" type="button" data-edit title="Edit">${raw(icon('edit'))}</button>
            <button class="btn btn-sm btn-icon btn-danger" type="button" data-delete title="Delete">${raw(icon('trash'))}</button>` : ''}</td>
      </tr>`)}</tbody></table>` : html`<div class="empty">${regulars ? 'No regular customers yet.' : 'No walk-in customers yet.'}</div>`;
  const load = serverList($('#w-table', container), '/api/walkins', 'walkins', filters, drawTable, (rows, total) => {
    list = rows;
    $('#w-count', container).textContent = `${total} ${regulars ? 'regular' : 'walk-in'} customers`;
  });

  $('#add', container).addEventListener('click', () => walkinForm(null, load, regulars));
  $('#w-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); load(); }));
  $('#w-table', container).addEventListener('click', (e) => {
    const id = e.target.closest('tr') && e.target.closest('tr').dataset.id;
    const w = list.find((x) => String(x.id) === id);
    if (e.target.closest('[data-type]')) changeTypeForm(w, load);
    else if (e.target.closest('[data-edit]')) editCustomer(w.id, load);
    else if (e.target.closest('[data-delete]')) deleteMember(w, load);
  });
  await load();
}
