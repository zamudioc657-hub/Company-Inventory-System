import { get, post, put } from '../api.js';
import { app, detectLogo } from '../state.js';
import { html, raw, mount, $, $$, formValues } from '../util.js';
import { icon } from '../icons.js';
import { openModal, toast } from '../ui.js';
import { passwordSection } from '../mypassword.js';
import { render as recycleBin } from './recycle.js';
import { theme, setTheme, sidebarCollapsed, setSidebarCollapsed } from '../prefs.js';
import { receiptMarkup } from '../receipt.js';

const sampleSale = () => ({
  receipt_no: 'RCP-000123', transaction_no: 'TXN-20260101-0001', created_at: '2026-01-01 10:30:00', staff: app.user.full_name,
  status: 'completed', payment_method: 'Cash', total: 28.98, amount_received: 30, change: 1.02,
  payment_status: 'paid', amount_paid: 28.98, balance: 0,
  items: [
    { name: '9mm FMJ 115gr (50 rds)', quantity: 1, unit_price: 17.99, subtotal: 17.99 },
    { name: 'Foam Earplugs (10 pairs)', quantity: 1, unit_price: 5.99, subtotal: 5.99 },
    { name: 'Gun Oil 4 oz', quantity: 1, unit_price: 4.99, subtotal: 4.99 },
  ],
});

export async function render(container) {
  const canCompany = app.can('settings.manage');
  const canDb = app.can('db.manage');
  let tab = 'preferences';

  mount(container, html`
    <div class="page-head"><h1>${raw(icon('cog'))} Settings</h1></div>
    <div class="tabs">
      <button type="button" data-tab="preferences" class="active">Preferences &amp; account</button>
      ${canCompany ? html`<button type="button" data-tab="company" class="${tab === 'company' ? 'active' : ''}">Company &amp; receipt</button>` : ''}
      ${canDb ? html`<button type="button" data-tab="audit">Audit log</button>` : ''}
      ${canDb ? html`<button type="button" data-tab="database" class="${tab === 'database' ? 'active' : ''}">Database connection</button>` : ''}
      ${app.can('recycle.manage') ? html`<button type="button" data-tab="recycle">Recycle Bin</button>` : ''}
      <button type="button" data-tab="about">About</button>
    </div>
    <div id="panel"></div>`);

  const panel = $('#panel', container);

  // ---------------------------------------------------------------- company
  async function company() {
    const c = await get('/api/settings/company');
    if (tab !== 'company') return;
    mount(panel, html`
      <div class="notice">These details appear on every receipt and printed report. The address, phone and e-mail start as placeholders, replace them with the real company information.</div>
      <div style="display:grid;grid-template-columns:minmax(0,1.2fr) minmax(0,1fr);gap:16px;align-items:start">
        <form class="card" id="company-form"><div class="card-head">Company details</div><div class="card-body">
          <div class="form-grid">
            <div class="field full"><label>Company name</label><input type="text" name="company_name" value="${c.company_name}" maxlength="100" required></div>
            <div class="field full"><label>Address</label><input type="text" name="company_address" value="${c.company_address}" maxlength="200"></div>
            <div class="field"><label>Phone</label><input type="text" name="company_phone" value="${c.company_phone}" maxlength="40"></div>
            <div class="field"><label>Email</label><input type="text" name="company_email" value="${c.company_email}" maxlength="100"></div>
            <div class="field"><label>Website</label><input type="text" name="company_website" value="${c.company_website}" maxlength="100"></div>
            <div class="field"><label>Tax ID / EIN</label><input type="text" name="tax_id" value="${c.tax_id}" maxlength="40"></div>
            <div class="field"><label>Currency symbol</label><input type="text" name="currency_symbol" value="${c.currency_symbol}" maxlength="4" required></div>
            <div class="field"><label>Receipt number prefix</label><input type="text" name="receipt_prefix" value="${c.receipt_prefix}" maxlength="8" required><div class="hint">Applies to new receipts only.</div></div>
            <div class="field"><label>Transaction ID prefix</label><input type="text" name="transaction_prefix" value="${c.transaction_prefix}" maxlength="8" required></div>
            <div class="field full"><label>Receipt thank-you message</label><input type="text" name="receipt_footer" value="${c.receipt_footer}" maxlength="200"></div>
          </div>
          <div id="company-msg"></div>
          <div style="margin-top:12px;text-align:right"><button class="btn btn-primary" type="submit">${raw(icon('check'))} Save settings</button></div>
        </div></form>
        <div class="card">
          <div class="card-head company-receipt-head">Receipt preview
            <button class="btn btn-sm" type="button" id="view-receipt" aria-haspopup="dialog">${raw(icon('eye', 16))} View receipt</button>
          </div>
          <div class="card-body"><div class="receipt-preview company-receipt-preview" id="preview"></div></div>
        </div>
      </div>`);

    const logoCard = document.createElement('div');
    logoCard.className = 'card';
    mount(logoCard, html`<div class="card-head">Company logo</div><div class="card-body logo-row">
      <img src="${c.company_logo || app.logo}" alt="Current logo">
      <div><label class="btn btn-primary">${raw(icon('image'))} Upload logo<input type="file" id="logo-file" accept="image/png,image/jpeg,image/gif,image/webp" class="hidden"></label>
        ${c.company_logo ? html`<button class="btn btn-danger" type="button" id="logo-remove">&times; Remove</button>` : ''}
        <div class="hint">Shown on the sign-in page, top bar and receipts. PNG, JPG, GIF or WEBP, up to 2 MB.</div></div></div>`);
    panel.prepend(logoCard);
    const saveLogo = async (data) => {
      try {
        const saved = await post('/api/settings/logo', { data });
        app.setMe(await get('/api/me'));
        if (!saved.company_logo) app.logo = await detectLogo();
        document.querySelectorAll('#topbar .brand img').forEach((i) => { i.src = app.logo; });
        toast('Logo saved.', 'ok');
        await company();
      } catch (err) { toast(err.message, 'bad'); }
    };
    $('#logo-file', logoCard).addEventListener('change', (e) => {
      const f = e.target.files[0];
      if (!f) return;
      if (f.size > 2 * 1024 * 1024) { toast('That image is larger than 2 MB.', 'bad'); return; }
      const reader = new FileReader();
      reader.onload = () => saveLogo(String(reader.result).split(',')[1]);
      reader.readAsDataURL(f);
    });
    const removeLogo = $('#logo-remove', logoCard);
    if (removeLogo) removeLogo.addEventListener('click', () => saveLogo(''));

    const form = $('#company-form', panel);
    const preview = $('#preview', panel);
    const viewReceipt = $('#view-receipt', panel);
    const drawPreview = () => {
      mount(preview, receiptMarkup(sampleSale(), formValues(form)));
      $('.logo img', preview).src = c.company_logo || app.logo;
    };
    drawPreview();
    form.addEventListener('input', drawPreview);
    viewReceipt.addEventListener('click', () => {
      openModal({
        title: 'Sample receipt',
        body: html`<div class="receipt-preview company-receipt-preview company-receipt-view"></div>`,
        onOpen: (modal) => {
          $('.company-receipt-view', modal).append(preview.firstElementChild.cloneNode(true));
          $('[data-close]', modal).focus();
        },
        onClose: () => viewReceipt.focus(),
      });
    });
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      try {
        await put('/api/settings/company', formValues(form));
        app.setMe(await get('/api/me'));
        toast('Settings saved.', 'ok');
        mount($('#company-msg', panel), '');
      } catch (err) {
        mount($('#company-msg', panel), html`<div class="form-error">${err.message}</div>`);
      }
    });
  }

  // ---------------------------------------------------------------- database
  async function database() {
    const d = await get('/api/settings/database');
    if (tab !== 'database') return;
    const demo = d.active_driver === 'sqlite';
    mount(panel, html`
      <div class="card"><div class="card-head">Current connection</div><div class="card-body">
        <dl class="kv">
          <dt>In use right now</dt><dd><strong>${d.active_description}</strong> ${demo ? html`<span class="badge muted">SQLite file</span>` : html`<span class="badge ok">MySQL / MariaDB</span>`}</dd>
          <dt>Config file</dt><dd class="mono">${d.config_file}</dd>
          <dt>MySQL driver in this build</dt><dd>${d.mysql_driver_available ? html`<span class="badge ok">Included</span>` : html`<span class="badge muted">Not included</span> <span class="muted">- rebuild with -DEPFR_WITH_MYSQL=ON (see README)</span>`}</dd>
        </dl>
        ${demo ? html`<div class="notice warn" style="margin:12px 0 0">The system is running on the local SQLite demo file. Nothing is connected to MySQL yet. When the MySQL server is ready, import the SQL files with HeidiSQL, enter the connection below and restart the program.</div>` : ''}
      </div></div>
      <form class="card" id="db-form"><div class="card-head">Connection settings (saved in config/database.ini)</div><div class="card-body">
        <div class="form-grid">
          <div class="field"><label>Database type</label><select name="driver"><option value="sqlite" ${d.driver === 'sqlite' ? 'selected' : ''}>SQLite demo file (no server)</option><option value="mysql" ${d.driver === 'mysql' ? 'selected' : ''}>MySQL / MariaDB</option></select></div>
          <div class="field"><label>Database name</label><input type="text" name="name" value="${d.name}" maxlength="80"></div>
          <div class="field"><label>Host</label><input type="text" name="host" value="${d.host}" maxlength="120"></div>
          <div class="field"><label>Port</label><input type="number" name="port" value="${d.port}" min="1" max="65535"></div>
          <div class="field"><label>User</label><input type="text" name="user" value="${d.user}" maxlength="80" autocomplete="off"></div>
          <div class="field"><label>Password</label><input type="password" name="password" placeholder="${d.password_set ? 'Saved - leave empty to keep it' : 'Not set'}" autocomplete="new-password"></div>
        </div>
        <div id="db-msg" style="margin-top:12px"></div>
        <div style="margin-top:12px;display:flex;gap:8px;justify-content:flex-end">
          <button class="btn" type="button" id="db-test">${raw(icon('db'))} Test connection</button>
          <button class="btn btn-primary" type="submit">${raw(icon('check'))} Save connection</button>
        </div>
      </div></form>`);

    const form = $('#db-form', panel);
    const msg = $('#db-msg', panel);
    $('#db-test', panel).addEventListener('click', async () => {
      mount(msg, html`<div class="notice">Testing...</div>`);
      try {
        const r = await post('/api/settings/database/test', formValues(form));
        mount(msg, html`<div class="${r.ok ? 'notice' : 'form-error'}">${r.message}</div>`);
      } catch (e) { mount(msg, html`<div class="form-error">${e.message}</div>`); }
    });
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      try {
        const r = await put('/api/settings/database', formValues(form));
        mount(msg, html`<div class="notice">${r.message}</div>`);
      } catch (err) { mount(msg, html`<div class="form-error">${err.message}</div>`); }
    });
  }

  async function audit() {
    const rows = await get('/api/settings/audit');
    if (tab !== 'audit') return;
    mount(panel, html`<div class="card"><div class="card-head">Latest 100 audit and security events</div>
      <div class="card-body">
        ${rows.length ? html`<table><thead><tr><th>Time</th><th>Actor ID</th><th>Action</th></tr></thead>
          <tbody>${rows.map((row) => html`<tr><td>${row.recorded_at}</td><td>${row.actor_id || 'Unauthenticated'}</td>
            <td>${row.action}</td></tr>`)}</tbody></table>` : html`<p>No audit events recorded yet.</p>`}
      </div></div>`);
  }

  function about() {
    mount(panel, html`
      <div class="card"><div class="card-head">About this system</div><div class="card-body">
        <dl class="kv">
          <dt>Application</dt><dd>El Paso Firing Range - Inventory Management System</dd>
          <dt>Version</dt><dd>1.0</dd>
          <dt>Signed in as</dt><dd>${app.user.full_name} (${app.user.role_name})</dd>
          <dt>Database</dt><dd>${app.info.database}</dd>
          <dt>Data</dt><dd>${app.info.demo_data ? 'Includes sample records' : 'Live data'}</dd>
        </dl></div></div>`);
  }

  function preferences() {
    mount(panel, html`
      <div class="card"><div class="card-head">Display (this computer)</div><div class="card-body">
        <div class="form-grid">
          <div class="field"><label>Theme</label><select id="pref-theme"><option value="light" ${theme() === 'light' ? 'selected' : ''}>Light</option><option value="dark" ${theme() === 'dark' ? 'selected' : ''}>Dark</option></select></div>
          <div class="field"><label>Side menu</label><select id="pref-side"><option value="open" ${sidebarCollapsed() ? '' : 'selected'}>Icons and names</option><option value="collapsed" ${sidebarCollapsed() ? 'selected' : ''}>Icons only</option></select></div>
        </div></div></div>
      <div class="card"><div class="card-head">My account</div><div class="card-body">
        <dl class="kv"><dt>Name</dt><dd>${app.user.full_name}</dd><dt>Username</dt><dd>${app.user.username}</dd><dt>Role</dt><dd>${app.user.role_name}</dd><dt>Password</dt><dd id="pref-secret"></dd></dl>
        <div style="display:flex;gap:8px;margin-top:12px">
          <button class="btn" type="button" id="pref-password">${raw(icon('key'))} Change my password</button>
          <button class="btn btn-danger" type="button" id="pref-logout">${raw(icon('logout'))} Log out</button>
        </div></div></div>`);
    passwordSection($('#pref-secret', panel)).catch((e) => toast(e.message, 'bad'));
    const mine = document.createElement('a');
    mine.className = 'btn btn-primary';
    mine.href = '#/user';
    mine.textContent = 'View and edit my profile';
    $('#pref-password', panel).before(mine);
    $('#pref-theme', panel).addEventListener('change', (e) => setTheme(e.target.value));
    $('#pref-side', panel).addEventListener('change', (e) => setSidebarCollapsed(e.target.value === 'collapsed'));
    // the same actions as the user menu, so there is only one implementation of each
    $('#pref-password', panel).addEventListener('click', () => document.getElementById('pw-btn').click());
    $('#pref-logout', panel).addEventListener('click', () => document.getElementById('logout-btn').click());
  }

  const show = async () => {
    $$('.tabs button', container).forEach((b) => b.classList.toggle('active', b.dataset.tab === tab));
    try {
      if (tab === 'preferences') preferences();
      else if (tab === 'company') await company();
      else if (tab === 'audit') await audit();
      else if (tab === 'database') await database();
      else if (tab === 'recycle') {
        const box = document.createElement('div');  // fresh each time, so its listeners go away with it
        panel.replaceChildren(box);
        await recycleBin(box, {}, { embedded: true });
      } else about();
    } catch (e) { mount(panel, html`<div class="notice bad">${e.message}</div>`); }
  };
  $$('.tabs button', container).forEach((b) => b.addEventListener('click', () => { tab = b.dataset.tab; show(); }));
  await show();
}
