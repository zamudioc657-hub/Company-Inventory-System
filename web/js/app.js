import { get, poll, post, setUnauthorizedHandler } from './api.js';
import { app, detectLogo } from './state.js';
import { html, raw, mount, $, $$, esc } from './util.js';
import { icon } from './icons.js';
import { toast, formModal, openModal, confirmDialog } from './ui.js';
import { theme, toggleTheme, sidebarCollapsed, toggleSidebar } from './prefs.js';

import * as dashboard from './pages/dashboard.js';
import * as inventory from './pages/inventory.js';
import * as categories from './pages/categories.js';
import * as suppliers from './pages/suppliers.js';
import * as members from './pages/members.js';
import * as rentals from './pages/rentals.js';
import * as daily from './pages/daily.js';
import * as submissions from './pages/submissions.js';
import * as chat from './pages/chat.js';
import * as calendar from './pages/calendar.js';
import * as profile from './pages/profile.js';
import * as notifications from './pages/notifications.js';
import { noteBody } from './notice.js';
import { openSearch } from './search.js';
import * as sales from './pages/sales.js';
import * as salesHistory from './pages/history.js';
import * as receipts from './pages/receipts.js';
import * as reports from './pages/reports.js';
import * as users from './pages/users.js';
import * as settings from './pages/settings.js';
import * as recycle from './pages/recycle.js';

const routes = [
  { id: 'dashboard', label: 'Dashboard', icon: 'dashboard', allowed: () => app.can('dashboard.view'), page: dashboard },
  { id: 'inventory', label: 'Inventory', icon: 'box', allowed: () => app.can('inventory.view'), page: inventory },
  { id: 'categories', label: 'Categories', icon: 'tag', allowed: () => app.can('categories.view'), page: categories },
  { id: 'suppliers', label: 'Suppliers', icon: 'truck', allowed: () => app.can('suppliers.view'), page: suppliers },
  { id: 'members', label: 'Customers', icon: 'idcard', allowed: () => app.canAny('members.view', 'sales.create'), page: members },
  { id: 'sales', label: 'Sales / Transactions', icon: 'cart', allowed: () => app.can('sales.create'), page: sales },
  { id: 'rentals', label: 'Rentals', icon: 'history', allowed: () => app.can('sales.create'), page: rentals },
  { id: 'history', label: 'Sales History', icon: 'history', allowed: () => app.canAny('sales.view_all', 'sales.view_own'), page: salesHistory },
  { id: 'receipts', label: 'Receipts', icon: 'receipt', allowed: () => app.can('receipts.print'), page: receipts },
  { id: 'daily', label: 'Daily Report', icon: 'receipt', allowed: () => app.can('reports.daily'), page: daily },
  { id: 'submissions', label: 'Report Submissions', icon: 'download', allowed: () => app.canAny('reports.submit', 'reports.review'), page: submissions },
  { id: 'chat', label: 'Chat', icon: 'chat', allowed: () => app.can('chat.use'), page: chat },
  { id: 'user', label: 'Profile', icon: 'user', hidden: true, allowed: () => true, page: profile },
  { id: 'recycle', label: 'Recycle Bin', icon: 'restore', hidden: true, allowed: () => app.can('recycle.manage'), page: recycle },
  { id: 'notifications', label: 'Notifications', icon: 'bell', hidden: true, allowed: () => true, page: notifications },
  { id: 'calendar', label: 'Sales Calendar', icon: 'calendar', allowed: () => app.can('calendar.view'), page: calendar },
  { id: 'reports', label: 'Reports & Analytics', icon: 'chart', allowed: () => app.can('reports.view'), page: reports },
  { id: 'users', label: 'User Management', icon: 'users', allowed: () => app.can('users.view'), page: users },
  { id: 'settings', label: 'System Settings', icon: 'cog', allowed: () => true, page: settings },
];

const root = document.getElementById('app');
let currentCleanup = null;
let shellEvents;

// ---------------------------------------------------------------- login
function showLogin(info, message) {
  shellEvents?.abort();
  bellItems = [];
  currentCleanup && currentCleanup();
  currentCleanup = null;
  mount(root, html`
    <div class="login-page">
      <form class="login-box" id="login-form" autocomplete="off">
        <div class="logo">
          <img src="${info.company_logo || app.logo}" alt="Company logo">
          <h1>${info.company_name || 'El Paso Firing Range'}</h1>
          <div class="muted">Inventory Management System</div>
        </div>
        ${message ? html`<div class="form-error">${message}</div>` : ''}
        <div class="field"><label for="u">Username</label><input id="u" name="username" type="text" required autofocus></div>
        <div class="field"><label for="p">Password</label><input id="p" name="password" type="password" required></div>
        <button class="btn btn-primary" type="submit">Sign in</button>
      </form>
    </div>`);

  $('#login-form', root).addEventListener('submit', async (e) => {
    e.preventDefault();
    const form = e.target;
    const btn = $('button[type=submit]', form);
    btn.disabled = true;
    try {
      const me = await post('/api/login', { username: form.username.value, password: form.password.value });
      app.setMe(me);
      startShell();
    } catch (err) {
      showLogin(info, err.message);
    }
  });
}

// ---------------------------------------------------------------- shell
function startShell() {
  shellEvents?.abort();
  shellEvents = new AbortController();
  const { signal } = shellEvents;
  const first = routes.find((r) => r.allowed());
  if (!location.hash || location.hash === '#') window.history.replaceState(null, '', `#/${first ? first.id : 'inventory'}`);

  mount(root, html`
    <header id="topbar">
      <div class="brand"><img src="${app.logo}" alt=""><span>${app.company.company_name || 'El Paso Firing Range'}</span></div>
      <div class="spacer"></div>
      <button class="topicon" id="search-btn" type="button" title="Search (Ctrl+K)" aria-label="Search">${raw(icon('search', 18))}</button>
      <button class="topicon" id="theme-btn" type="button"></button>
      <div class="userbox">
        <button class="topicon" id="bell-btn" type="button" title="Notifications" aria-label="Notifications">${raw(icon('bell', 18))}<span class="dot hidden" id="bell-count"></span></button>
        <div class="usermenu wide hidden" id="bell-menu"></div>
      </div>
      <a class="topicon" href="#/settings" title="Settings" aria-label="Settings">${raw(icon('cog', 18))}</a>
      <div class="userbox">
        <button class="userbtn" id="userbtn" type="button">${app.user.photo ? html`<img class="avatar" src="${app.user.photo}" alt="">` : html`<span class="avatar ph">${raw(icon('user'))}</span>`}<span class="who"><strong>${app.user.full_name}</strong><small>${app.user.role_name}</small></span>${raw(icon('caret', 14))}</button>
        <div class="usermenu hidden" id="usermenu">
          <a href="#/user">${raw(icon('user', 16))} My profile</a>
          <button type="button" id="pw-btn">${raw(icon('key', 16))} Change my password</button>
          <button type="button" id="logout-btn">${raw(icon('logout', 16))} Sign out</button>
        </div>
      </div>
    </header>
    <div id="layout" class="${sidebarCollapsed() ? 'collapsed' : ''}">
      <nav id="sidebar">
        <button class="side-toggle" id="side-toggle" type="button" title="Show or hide menu names" aria-label="Collapse menu">${raw(icon('menu', 18))}<span>Modules</span></button>
        ${routes.filter((r) => r.allowed() && !r.hidden).map((r) => html`<a class="nav" href="#/${r.id}" data-route="${r.id}" title="${r.label}">${raw(icon(r.icon))}<span>${r.label}</span></a>`)}
      </nav>
      <main id="content"></main>
    </div>`);

  const menu = $('#usermenu', root);
  const bellMenu = $('#bell-menu', root);
  const themeBtn = $('#theme-btn', root);
  const drawTheme = () => {
    const dark = theme() === 'dark';
    mount(themeBtn, raw(icon(dark ? 'sun' : 'moon', 18)));
    themeBtn.title = dark ? 'Switch to light mode' : 'Switch to dark mode';
    themeBtn.setAttribute('aria-label', themeBtn.title);
  };
  drawTheme();
  themeBtn.addEventListener('click', () => { toggleTheme(); drawTheme(); });
  window.addEventListener('epfr:theme', drawTheme, { signal });
  $('#side-toggle', root).addEventListener('click', toggleSidebar);
  const search = () => openSearch(routes.filter((r) => r.allowed() && !r.hidden));
  $('#search-btn', root).addEventListener('click', search);
  document.addEventListener('keydown', (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k' && app.me && !document.querySelector('.overlay')) { e.preventDefault(); search(); }
  }, { signal });
  bellMenu.addEventListener('click', async (e) => {
    try {
      if (e.target.closest('[data-all]')) {
        e.stopPropagation();
        await post('/api/notifications/read-all');
        showNotices();
        return;
      }
      const note = e.target.closest('[data-note]');
      if (note) await notifications.openNotification(bellItems.find((i) => String(i.id) === note.dataset.note));
    } catch (err) { toast(err.message, 'bad'); }
  });
  $('#bell-btn', root).addEventListener('click', (e) => { e.stopPropagation(); menu.classList.add('hidden'); bellMenu.classList.toggle('hidden'); showNotices(); });
  const closeMenus = () => {
    menu.classList.add('hidden');
    bellMenu.classList.add('hidden');
  };
  document.addEventListener('click', closeMenus, { signal });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') closeMenus(); }, { signal });
  $('#userbtn', root).addEventListener('click', (e) => { e.stopPropagation(); bellMenu.classList.add('hidden'); menu.classList.toggle('hidden'); });
  $('#logout-btn', root).addEventListener('click', logout);
  $('#pw-btn', root).addEventListener('click', changePassword);

  renderRoute();

  showNotices();
}

async function logout() {
  const sure = await confirmDialog({
    title: 'Sign out', confirmLabel: 'Yes, sign out',
    message: html`<p style="margin:0">Are you sure you want to sign out?</p>`,
  });
  if (!sure) return;
  sessionStorage.clear();  // unfinished sale drafts belong to this user only
  try { await post('/api/logout'); } catch (e) { /* already gone */ }
  app.setMe(null);
  window.history.replaceState(null, '', location.pathname);
  showLogin(await get('/api/app-info'));
}

function changePassword() {
  formModal({
    title: 'Change my password',
    size: 'narrow',
    submitLabel: 'Change password',
    body: html`
      <div class="field"><label>Current password</label><input type="password" name="current_password" required></div>
      <div class="field" style="margin-top:10px"><label>New password</label><input type="password" name="new_password" required minlength="8"><div class="hint">At least 8 characters.</div></div>
      <div class="field" style="margin-top:10px"><label>Repeat new password</label><input type="password" name="repeat" required></div>`,
    onSubmit: async (v) => {
      if (v.new_password !== v.repeat) throw new Error('The two new passwords do not match.');
      await post('/api/me/password', { current_password: v.current_password, new_password: v.new_password });
      toast('Password changed.', 'ok');
    },
  });
}

// ---------------------------------------------------------------- router
function renderRoute() {
  if (!app.me) return;
  shownHash = location.hash;
  const [path, queryString] = location.hash.replace(/^#\/?/, '').split('?');
  const query = Object.fromEntries(new URLSearchParams(queryString || ''));
  const route = routes.find((r) => r.id === (path || '')) || routes.find((r) => r.allowed());

  $$('#sidebar a.nav', root).forEach((a) => a.classList.toggle('active', route && a.dataset.route === route.id));
  const content = $('#content', root);
  if (!content) return;
  currentCleanup && currentCleanup();
  currentCleanup = null;

  if (!route || !route.allowed()) {
    mount(content, html`<div class="card"><div class="card-body"><h2>No access</h2><p class="muted">Your account does not have permission to open this page.</p></div></div>`);
    return;
  }
  content.scrollTop = 0;
  try {
    const result = route.page.render(content, query);
    if (result && result.catch) result.catch((e) => showPageError(content, e));
    if (result && typeof result.then !== 'function' && typeof result === 'function') currentCleanup = result;
  } catch (e) {
    showPageError(content, e);
  }
}

function showPageError(content, e) {
  console.error(e);
  mount(content, html`<div class="notice bad">This page could not be loaded: ${e.message}</div>`);
}

function setNavBadge(route, count) {
  const link = $(`#sidebar a.nav[data-route="${route}"]`, root);
  if (!link) return;
  const old = $('.badge', link);
  if (old) old.remove();
  if (!count) return;
  const badge = document.createElement('span');
  badge.className = 'badge out';
  badge.textContent = count;
  link.appendChild(badge);
}

let bellItems = [];
let noticeJob;
window.addEventListener('online', () => showNotices());
document.addEventListener('visibilitychange', () => { if (!document.hidden) showNotices(); });

// keeps the bell current while the user stays on one page
setInterval(() => { if (app.me) showNotices(); }, 20000);  // also keeps "online" current while the app is open

// the bell and the number on "Report Submissions": report results, reports to review, overdue rentals
async function showNotices() {
  if (!app.me || !shellEvents || shellEvents.signal.aborted) return;
  const session = shellEvents;
  if (noticeJob?.session === session && noticeJob.pending) {
    noticeJob.again = true;
    return;
  }
  if (noticeJob?.session !== session) noticeJob = { session, unread: 0 };
  const job = noticeJob;
  job.pending = true;
  try {
    const [reports, chat, preview] = await Promise.allSettled([
      poll('/api/report-notices', { background: 1 }),
      app.can('chat.use') ? poll('/api/chat/unread', { background: 1 }) : { unread: 0 },
      poll('/api/notifications', { background: 1, filter: 'preview' }),
    ]);
    if (session !== shellEvents || session.signal.aborted) return;
    if (reports.status === 'fulfilled' && reports.value)
      setNavBadge('submissions', reports.value.results + reports.value.to_review);
    if (chat.status === 'fulfilled' && chat.value) {
      job.unread = chat.value.unread;
      setNavBadge('chat', job.unread);
    }
    if (preview.status !== 'fulfilled' || !preview.value) return;
    const notes = preview.value, unread = job.unread;
    $('#n-list', root)?.dispatchEvent(new CustomEvent('epfr:preview', { detail: notes }));
    const count = notes.unread + unread;
    const dot = $('#bell-count', root), bellMenu = $('#bell-menu', root);
    if (!dot || !bellMenu) return;
    dot.textContent = count > 99 ? '99+' : count;
    dot.classList.toggle('hidden', !count);
    bellItems = notes.items.slice(0, 8);
    mount(bellMenu, html`
      <div class="note-head"><strong>Notifications</strong>${notes.unread ? html`<button type="button" data-all>Mark all as read</button>` : ''}</div>
      ${unread ? html`<a href="#/chat">${unread} unread chat message(s)</a>` : ''}
      ${bellItems.length ? bellItems.map((i) => html`<button type="button" class="note-item note-card ${i.read ? '' : 'unread'}" data-note="${i.id}">${noteBody(i)}</button>`)
        : html`<div class="muted" style="padding:8px 14px">No notifications yet.</div>`}
      <a href="#/notifications"><strong>See all notifications</strong></a>`);
  } finally {
    job.pending = false;
    if (job.again && session === shellEvents) {
      job.again = false;
      showNotices();
    }
  }
}
// Leaving an unfinished sale asks first. The page stays as it is until the user answers.
let shownHash = location.hash;
const isSales = (hash) => hash.startsWith('#/sales');
const draftKey = () => `epfr.sale.${app.user.id}`;

function unfinishedSale() {
  try {
    const d = JSON.parse(sessionStorage.getItem(draftKey()));
    return !!d && !!(d.cart.length || d.extras.length || d.memberId || d.notes);
  } catch { return false; }
}

function goTo(hash) {
  app.previousHash = shownHash;
  shownHash = hash;
  window.history.replaceState(null, '', hash);
  renderRoute();
  showNotices();
}

window.addEventListener('hashchange', () => {
  const target = location.hash;
  if (!app.me || !isSales(shownHash) || isSales(target) || !unfinishedSale()) { goTo(target); return; }
  window.history.replaceState(null, '', shownHash);
  openModal({
    title: 'Leave this transaction?',
    size: 'narrow',
    body: html`<p style="margin:0">You have an unfinished transaction. Do you want to leave and keep your inputs temporarily?</p>`,
    buttons: [
      { label: 'Stay here', onClick: (close) => close() },
      { label: 'No, discard inputs', kind: 'btn-danger', onClick: (close) => { sessionStorage.removeItem(draftKey()); close(); goTo(target); } },
      { label: 'Yes, keep and leave', kind: 'btn-primary', onClick: (close) => { close(); goTo(target); } },
    ],
  });
});
window.addEventListener('epfr:notices', showNotices);

setUnauthorizedHandler(async () => {
  if (!app.me) return;
  app.setMe(null);
  toast('Your session has ended. Please sign in again.', 'bad');
  window.history.replaceState(null, '', location.pathname);
  showLogin(await get('/api/app-info'));
});

// ---------------------------------------------------------------- start
(async function boot() {
  app.logo = await detectLogo();
  try {
    const info = await get('/api/app-info');
    try {
      app.setMe(await get('/api/me'));
      startShell();
    } catch (e) {
      showLogin(info);
    }
  } catch (e) {
    mount(root, html`<div class="login-page"><div class="login-box"><h1>Cannot reach the program</h1><p class="muted">${e.message}</p></div></div>`);
  }
})();
