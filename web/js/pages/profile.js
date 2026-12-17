// A user's profile card, opened from the chat. People can change their own picture here.
import { get, post, put } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, num, money, dateOnly, dateTime, presence } from '../util.js';
import { icon } from '../icons.js';
import { toast, zoomable, formModal, openModal, paginate, backButton } from '../ui.js';

// the same picture markup the top bar uses, as DOM nodes
const mountNodes = (photo) => {
  const box = document.createElement('div');
  mount(box, photo ? html`<img class="avatar" src="${photo}" alt="">` : html`<span class="avatar ph">${raw(icon('user'))}</span>`);
  return [...box.childNodes];
};

// back to wherever the profile was opened from, named after that page
const PAGE_NAMES = { chat: 'chat', users: 'User Management', settings: 'Settings', dashboard: 'Dashboard', members: 'Customers', notifications: 'notifications' };

function backLink() {
  const page = (app.previousHash || '').replace(/^#\/?/, '').split('?')[0];
  if (!page || page === 'user') return '';
  return backButton('', PAGE_NAMES[page] ? `Back to ${PAGE_NAMES[page]}` : 'Back');
}

export async function render(container, query) {
  const id = Number((query && query.id) || app.user.id);
  const p = await get(`/api/profiles/${id}`);
  const own = p.id === app.user.id;

  if (own) {
    // keep the picture in the top bar in step with the profile
    app.user.photo = p.photo;
    const slot = $('#userbtn > .avatar');
    if (slot) slot.replaceWith(...mountNodes(p.photo));
  }

  mount(container, html`
    <div class="page-head">${backLink()}</div>
    <div class="card profile-card">
      <div class="profile-head">
        ${p.photo ? zoomable(p.photo, p.name, 'thumb avatar-big', 'big') : html`<div class="thumb ph avatar-big">${raw(icon('user'))}</div>`}
        <div class="profile-id">
          <h1>${p.name}${own ? html` <span class="you-tag">(You)</span>` : ''}</h1>
          <div class="profile-sub"><span class="badge info">${p.role}</span><span class="${p.online ? 'profile-on' : ''}">${presence(p.online, p.last_seen)}</span></div>
        </div>
        ${own ? html`<div class="profile-actions">
          <button class="btn btn-primary" type="button" id="p-edit">${raw(icon('edit'))} Edit profile</button>
          <label class="btn">${raw(icon('image'))} Change picture<input type="file" id="p-file" accept="image/png,image/jpeg,image/gif,image/webp" class="hidden"></label>
          ${p.photo ? html`<button class="btn btn-danger" type="button" id="p-remove">&times; Remove picture</button>` : ''}
        </div>` : ''}
      </div>
      ${own ? html`<div class="hint profile-hint">Picture: PNG, JPG, GIF or WEBP, up to 2 MB.</div>` : ''}
    </div>
    <div class="profile-grid">
      <div class="card"><div class="card-head">About</div><div class="card-body">
        <p class="pre profile-about">${p.description || 'No introduction yet.'}</p>
        <dl class="kv"><dt>Joined</dt><dd>${p.joined_at ? dateOnly(p.joined_at) : '-'}</dd>
          ${p.email !== undefined ? html`<dt>Email address</dt><dd>${p.email || '-'}</dd>` : ''}
          <dt>Contact number</dt><dd>${p.phone ? html`<a href="tel:${p.phone}">${p.phone}</a>` : '-'}</dd></dl>
      </div></div>
      <div id="p-records"></div>
    </div>`);
  if (own || app.can('users.records')) await records(container, id);
  if (!own) return;

  $('#p-edit', container).addEventListener('click', () => formModal({
    title: 'Edit my profile',
    body: html`
      <div class="field"><label>Full name <span class="req">*</span></label><input type="text" name="full_name" value="${p.name}" maxlength="100" required></div>
      <div class="field" style="margin-top:10px"><label>Email address</label><input type="email" name="email" value="${p.email || ''}" maxlength="120"></div>
      <div class="field" style="margin-top:10px"><label>Contact number</label><input type="text" name="phone" value="${p.phone || ''}" maxlength="40" placeholder="For emergencies and urgent work"></div>
      <div class="field" style="margin-top:10px"><label>About me</label><textarea name="description" rows="3" maxlength="500">${p.description || ''}</textarea></div>`,
    onSubmit: async (v) => {
      await put('/api/me/profile', v);
      toast('Profile saved.', 'ok');
      await render(container, query);
    },
  }));

  const save = async (data) => {
    try { await post('/api/me/photo', { data }); toast('Profile picture saved.', 'ok'); await render(container, query); } catch (e) { toast(e.message, 'bad'); }
  };
  $('#p-file', container).addEventListener('change', (e) => {
    const f = e.target.files[0];
    if (!f) return;
    e.target.value = '';  // choosing the same file again must ask again
    if (f.size > 2 * 1024 * 1024) { toast('That picture is larger than 2 MB.', 'bad'); return; }
    const reader = new FileReader();
    reader.onload = () => confirmPicture(String(reader.result), save);
    reader.readAsDataURL(f);
  });
  const remove = $('#p-remove', container);
  if (remove) remove.addEventListener('click', () => save(''));
}

// nothing is uploaded until the user says yes
function confirmPicture(dataUrl, save) {
  openModal({
    title: 'Set profile picture?',
    size: 'narrow',
    body: html`<div class="picture-preview"><img src="${dataUrl}" alt="Preview"></div><p class="center">Do you want to set this as your profile picture?</p>`,
    buttons: [
      { label: 'No', onClick: (close) => close() },
      { label: 'Yes, set picture', kind: 'btn-primary', onClick: async (close) => { close(); await save(dataUrl.split(',')[1]); } },
    ],
  });
}

// account details, activity and sign-in record: your own, or anyone's for the Super Admin (the server enforces it)
async function records(container, id) {
  const r = await get(`/api/profiles/${id}/records`);
  mount($('#p-records', container), html`
    <h2 class="section-title">Account record</h2>
    <div class="card"><div class="card-body"><dl class="kv">
      <dt>Username</dt><dd class="mono">${r.username}</dd><dt>Email</dt><dd>${r.email || '-'}</dd>
      <dt>Account status</dt><dd>${r.status === 'active' ? 'Active' : 'Disabled'}</dd>
      <dt>Account created</dt><dd>${dateTime(r.created_at)}</dd>
      <dt>Last sign-in</dt><dd>${r.last_login ? dateTime(r.last_login) : 'Never'}</dd>
      <dt>Completed transactions</dt><dd>${num(r.sales)} (${money(r.sales_total)})</dd>
      <dt>Transactions voided</dt><dd>${num(r.voids)}</dd>
      <dt>Reports submitted</dt><dd>${num(r.reports)} (${num(r.late_reports)} late, ${num(r.rejected_reports)} rejected)</dd>
    </dl></div></div>
    <h2 class="section-title">Recent activity</h2>
    <div class="card flush"><div class="card-body table-wrap" id="p-activity"></div></div>
    <h2 class="section-title">Attendance (from sign-ins)</h2>
    <div class="card flush"><div class="card-body table-wrap" id="p-attendance"></div></div>`);

  paginate($('#p-activity', container), r.recent, (rows) => (rows.length ? html`<table class="list">
    <thead><tr><th>Date and time</th><th>Activity</th><th>Details</th></tr></thead>
    <tbody>${rows.map((a) => html`<tr data-more="${a.link || ''}"><td class="nowrap">${dateTime(a.at)}</td><td>${a.kind}</td><td>${a.text}</td></tr>`)}</tbody>
  </table>` : html`<div class="empty">No activity yet.</div>`), 10, true);
  paginate($('#p-attendance', container), r.attendance, (rows) => (rows.length ? html`<table class="list">
    <thead><tr><th>Date</th><th>First sign-in</th><th>Last sign-out</th><th class="num">Sign-ins</th></tr></thead>
    <tbody>${rows.map((d) => html`<tr><td>${dateOnly(d.date)}</td><td>${d.first_in ? dateTime(d.first_in) : '-'}</td><td>${d.last_out ? dateTime(d.last_out) : '-'}</td><td class="num">${num(d.sign_ins)}</td></tr>`)}</tbody>
  </table>` : html`<div class="empty">No sign-ins recorded yet.</div>`), 10, true);
}
