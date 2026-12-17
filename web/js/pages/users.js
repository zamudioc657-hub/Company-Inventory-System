import { get, post, put, del } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, dateTime } from '../util.js';
import { icon } from '../icons.js';
import { formModal, confirmDelete, toast } from '../ui.js';
import { avatar } from './chat.js';

const RESERVED = ['roles.manage', 'db.manage'];

export async function render(container) {
  const manage = app.can('users.manage');
  const isSuper = app.user.role === 'super_admin';
  let tab = 'users';
  let users = [];
  let rolesData = null;

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('users'))} User Management</h1>
      <span class="sub" id="u-count"></span>
      <div class="actions">${manage ? html`<button class="btn btn-primary" id="add" type="button">${raw(icon('plus'))} Add user</button>` : ''}</div>
    </div>
    ${app.canAny('roles.manage', 'roles.limited') ? html`<div class="tabs"><button type="button" data-tab="users" class="active">Users</button><button type="button" data-tab="roles">Roles &amp; permissions</button></div>` : ''}
    ${!isSuper && manage ? html`<div class="notice">You can manage Staff accounts. Admin and Super Admin accounts can only be changed by a Super Admin.</div>` : ''}
    <div id="tab-users"><div class="card flush"><div class="card-body table-wrap" id="u-table"></div></div></div>
    <div id="tab-roles" class="hidden"></div>`);

  const editable = (u) => manage && (isSuper || u.role === 'staff');

  async function loadUsers() {
    users = (await get('/api/users')).users;
    $('#u-count', container).textContent = `${users.length} accounts`;
    mount($('#u-table', container), html`
      <table class="list">
        <thead><tr><th>Name</th><th>Username</th><th>Email</th><th>Contact number</th><th>Role</th><th>Status</th><th>Last sign-in</th><th></th></tr></thead>
        <tbody>${users.map((u) => html`
          <tr data-id="${u.id}" data-profile="${u.id}" data-photo="${u.photo}" class="${u.status === 'disabled' ? 'dim' : ''} ${u.id === app.user.id ? 'is-me' : ''}">
            <td><span class="name-cell">${avatar(u.photo, u.full_name)}<span><strong>${u.full_name}</strong></span></span></td>
            <td class="mono">${u.username}</td><td>${u.email}</td><td class="nowrap">${u.phone || ''}</td>
            <td><span class="badge ${u.role === 'super_admin' ? 'bad' : u.role === 'admin' ? 'low' : 'info'}">${u.role_name}</span></td>
            <td>${u.status === 'active' ? html`<span class="badge ok">Active</span>` : html`<span class="badge muted">Disabled</span>`}</td>
            <td class="nowrap">${u.last_login ? dateTime(u.last_login) : html`<span class="muted">Never</span>`}</td>
            <td class="actions">${editable(u) ? html`
              <button class="btn btn-sm btn-icon" data-act="edit" title="Edit">${raw(icon('edit'))}</button>
              <button class="btn btn-sm btn-icon" data-act="password" title="Reset password">${raw(icon('key'))}</button>
              ${u.id !== app.user.id ? html`<button class="btn btn-sm btn-icon btn-danger" data-act="delete" title="Delete">${raw(icon('trash'))}</button>` : ''}` : ''}</td>
          </tr>`)}</tbody>
      </table>`);
  }

  async function roleChoices() {
    if (!rolesData) rolesData = await get('/api/roles');
    return rolesData.roles.filter((r) => isSuper || r.code === 'staff');
  }

  async function userForm(u) {
    const roles = await roleChoices();
    const isNew = !u;
    u = u || { username: '', full_name: '', email: '', phone: '', role: 'staff', status: 'active' };
    formModal({
      title: isNew ? 'Add user' : `Edit user - ${u.full_name}`,
      submitLabel: isNew ? 'Create user' : 'Save changes',
      body: html`
        <div class="form-grid">
          <div class="field"><label>Full name <span class="req">*</span></label><input type="text" name="full_name" value="${u.full_name}" maxlength="100" required></div>
          <div class="field"><label>Username <span class="req">*</span></label><input type="text" name="username" value="${u.username}" maxlength="40" required ${isNew || u.id === app.user.id ? '' : 'disabled'}>${isNew || u.id === app.user.id ? '' : html`<div class="hint">Only the owner of the account can change a username.</div>`}</div>
          <div class="field"><label>Email</label><input type="email" name="email" value="${u.email}" maxlength="120"></div>
          <div class="field"><label>Contact number</label><input type="text" name="phone" value="${u.phone || ''}" maxlength="40" placeholder="For emergencies and urgent work"></div>
          <div class="field"><label>Role <span class="req">*</span></label>
            <select name="role" ${u.id === app.user.id ? 'disabled' : ''}>${roles.map((r) => html`<option value="${r.code}" ${r.code === u.role ? 'selected' : ''}>${r.name}</option>`)}</select></div>
          ${isNew ? html`<div class="field"><label>Password <span class="req">*</span></label><input type="password" name="password" minlength="8" required autocomplete="new-password"><div class="hint">At least 8 characters.</div></div>` : ''}
          <div class="field"><label>Status</label>
            <select name="status" ${u.id === app.user.id ? 'disabled' : ''}><option value="active" ${u.status === 'active' ? 'selected' : ''}>Active</option><option value="disabled" ${u.status === 'disabled' ? 'selected' : ''}>Disabled (cannot sign in)</option></select></div>
        </div>`,
      onSubmit: async (v, form) => {
        const body = { ...v };
        if (!isNew) {
          // disabled inputs are not part of the form data, keep their current values
          body.role = body.role || u.role;
          body.status = body.status || u.status;
          await put(`/api/users/${u.id}`, body);
        } else {
          await post('/api/users', body);
        }
        toast('User saved.', 'ok');
        await loadUsers();
      },
    });
  }

  function resetPassword(u) {
    formModal({
      title: `Reset password - ${u.full_name}`,
      size: 'narrow',
      submitLabel: 'Set password',
      body: html`<div class="field"><label>New password</label><input type="password" name="password" minlength="8" required autocomplete="new-password"><div class="hint">At least 8 characters. Tell the user to change it after signing in.</div></div>`,
      onSubmit: async (v) => { await post(`/api/users/${u.id}/password`, { password: v.password }); toast('Password updated.', 'ok'); },
    });
  }

  $('#u-table', container).addEventListener('click', async (e) => {
    const act = e.target.closest('[data-act]');
    if (!act) return;
    const u = users.find((x) => String(x.id) === act.closest('tr').dataset.id);
    if (act.dataset.act === 'edit') return userForm(u);
    if (act.dataset.act === 'password') return resetPassword(u);
    let message = '';
    const deleted = await confirmDelete({
      title: 'Delete user',
      message: html`<p style="margin:0">Delete the account <strong>${u.username}</strong>?</p><p class="muted">If this person already has sales or stock history, the account is <strong>disabled instead</strong> so the records stay intact. A deleted account goes to the Recycle Bin.</p>`,
      request: async (pin) => { message = (await del(`/api/users/${u.id}`, { pin })).message; },
    });
    if (deleted) { toast(message, 'ok'); loadUsers(); }
  });

  const add = $('#add', container);
  if (add) add.addEventListener('click', () => userForm(null));

  // ---------------------------------------------------------------- roles tab
  async function drawRoles() {
    rolesData = await get('/api/roles');
    const roles = rolesData.roles;
    const full = app.can('roles.manage');
    // an Admin may only turn on or off the listed permissions, and only for Staff (the server checks this too)
    const toggle = rolesData.admin_can_toggle || [];
    const locked = (r, code) => r.locked || RESERVED.includes(code) ||
      (r.code === 'staff' && ['settings.manage', 'roles.limited', 'users.manage', 'users.view', 'inventory.manage', 'categories.manage', 'suppliers.manage'].includes(code)) || (!full && !(r.code === 'staff' && toggle.includes(code)));
    const modules = [...new Set(rolesData.permissions.map((p) => p.module))];
    mount($('#tab-roles', container), html`
      <div class="notice"></div>
      <div class="card flush"><div class="card-body table-wrap">
        <table class="list perm-table">
          <thead><tr><th>Permission</th>${roles.map((r) => html`<th class="center">${r.name}</th>`)}</tr></thead>
          <tbody>${modules.map((m) => html`
            <tr class="module-row"><td colspan="${roles.length + 1}">${m}</td></tr>
            ${rolesData.permissions.filter((p) => p.module === m).map((p) => html`
              <tr><td>${p.description}<div class="sub muted mono">${p.code}</div></td>
                ${roles.map((r) => html`<td class="center"><input type="checkbox" data-role="${r.id}" data-perm="${p.code}" ${r.permissions.includes(p.code) ? 'checked' : ''} ${locked(r, p.code) ? 'disabled' : ''}></td>`)}
              </tr>`)}`)}</tbody>
        </table>
      </div></div>
      <div style="text-align:right"><button class="btn btn-primary" id="save-roles" type="button">${raw(icon('check'))} Save permissions</button></div>`);

    $('#save-roles', container).addEventListener('click', async () => {
      try {
        for (const r of roles.filter((x) => !x.locked && (full || x.code === 'staff'))) {
          const perms = $$(`input[data-role="${r.id}"]:checked`, container).map((i) => i.dataset.perm).filter((c) => !RESERVED.includes(c));
          await put(`/api/roles/${r.id}/permissions`, { permissions: perms });
        }
        toast('Permissions saved.', 'ok');
        await drawRoles();
      } catch (e) { toast(e.message, 'bad'); }
    });
  }

  $$('.tabs button', container).forEach((b) => b.addEventListener('click', async () => {
    tab = b.dataset.tab;
    $$('.tabs button', container).forEach((x) => x.classList.toggle('active', x === b));
    $('#tab-users', container).classList.toggle('hidden', tab !== 'users');
    $('#tab-roles', container).classList.toggle('hidden', tab !== 'roles');
    if (add) add.classList.toggle('hidden', tab !== 'users');
    if (tab === 'roles') await drawRoles();
  }));

  await loadUsers();
}
