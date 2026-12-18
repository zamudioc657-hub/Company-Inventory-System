// Notification center: everything the signed-in user was told about.
import { poll, post } from '../api.js';
import { html, raw, mount, $, $$, dateTime } from '../util.js';
import { icon } from '../icons.js';
import { toast, backButton, pagerMarkup } from '../ui.js';
import { noteBody } from '../notice.js';

export const KINDS = { report: 'Report submitted', review: 'Report result', stock: 'Stock', void: 'Voided sale', overdue: 'Overdue rental', security: 'Security' };

export async function openNotification(item) {
  if (!item.read) await post(`/api/notifications/${item.id}/read`);
  window.dispatchEvent(new Event('epfr:notices'));
  if (location.hash !== item.link) location.hash = item.link;
}

export async function render(container) {
  let onlyUnread = false;
  let items = [];
  let page = 1, version = 0, loading = false, preview = '';
  const session = location.hash;

  mount(container, html`
    <div class="page-head">${backButton()}<h1>${raw(icon('bell'))} Notifications</h1><span class="sub" id="n-count"></span>
      <div class="actions"><button class="btn btn-primary" type="button" id="n-all">${raw(icon('check'))} Mark all as read</button></div></div>
    <div class="tabs"><button type="button" data-f="all" class="active">All</button><button type="button" data-f="unread">Unread</button></div>
    <div class="card flush"><div class="card-body" id="n-list"></div></div>`);

  const list = $('#n-list', container);
  async function load(target = page, background = false) {
    const request = ++version;
    loading = true;
    let data;
    try {
      data = await poll('/api/notifications', {
        filter: onlyUnread ? 'unread' : 'all', page: target, page_size: 15,
        background: background ? 1 : undefined,
      });
    } finally {
      if (request === version) loading = false;
    }
    if (request !== version || !list.isConnected || session !== location.hash) return;
    page = data.page;
    items = data.items;
    $('#n-count', container).textContent = `${data.unread} unread`;
    const pages = Math.ceil(data.total / data.page_size);
    mount($('#n-list', container), items.length ? html`${items.map((n) => html`
      <div class="note ${n.read ? '' : 'unread'}" data-id="${n.id}">
        <button type="button" class="note-open note-card">${noteBody(n)}</button>
        ${n.read ? '' : html`<button type="button" class="btn btn-sm" data-read>Mark as read</button>`}
      </div>`)}${pagerMarkup(page, pages, data.page_size, data.total)}`
      : html`<div class="empty">${onlyUnread ? 'No unread notifications.' : 'No notifications.'}</div>`);
  }

  // The existing bell poll also refreshes an open center after another tab
  // reads a notice. Don't let a background response supersede navigation.
  list.addEventListener('epfr:preview', async ({ detail }) => {
    const key = JSON.stringify([detail.unread, detail.items.map((n) => [n.id, n.read])]);
    if (loading || document.hidden || key === preview) return;
    try {
      await load(page, true);
      preview = key;
    } catch { /* retry on the next successful bell poll */ }
  });
  const fail = (e) => toast(e.message, 'bad');
  $('#n-list', container).addEventListener('click', async (e) => {
    const button = e.target.closest('[data-page]');
    if (button) return load(Number(button.dataset.page)).catch(fail);
    const row = e.target.closest('.note');
    if (!row) return;
    const item = items.find((n) => String(n.id) === row.dataset.id);
    try {
      if (e.target.closest('[data-read]')) {
        await post(`/api/notifications/${item.id}/read`);
        window.dispatchEvent(new Event('epfr:notices'));
        await load();
      } else if (e.target.closest('.note-open')) await openNotification(item);
    } catch (err) { fail(err); }
  });
  $('#n-all', container).addEventListener('click', async () => {
    try { await post('/api/notifications/read-all'); window.dispatchEvent(new Event('epfr:notices')); await load(); } catch (e) { fail(e); }
  });
  $$('.tabs button', container).forEach((b) => b.addEventListener('click', () => {
    onlyUnread = b.dataset.f === 'unread';
    $$('.tabs button', container).forEach((x) => x.classList.toggle('active', x === b));
    page = 1;
    load().catch(fail);
  }));
  await load().catch(fail);
}
