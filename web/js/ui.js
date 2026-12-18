// Modals, toasts, confirmation dialogs and printing.
import { html, mount, esc, raw, Raw, $, $$ } from './util.js';
import { icon } from './icons.js';
import { app } from './state.js';
import { get } from './api.js';
import { documentPages, documentTable, layoutDocument, paperSizes } from './documents.js';
import { documentPdf } from './documentPdf.js';

const toastTypes = {
  success: { label: 'Success', iconName: 'check' },
  error: { label: 'Error', iconName: 'error' },
  warning: { label: 'Warning', iconName: 'alert' },
  info: { label: 'Information', iconName: 'info' },
};
const toastAliases = { ok: 'success', bad: 'error', warn: 'warning' };

export function toast(message, kind = 'info') {
  const box = document.getElementById('toasts');
  const type = Object.hasOwn(toastAliases, kind) ? toastAliases[kind] : kind;
  const variant = Object.hasOwn(toastTypes, type) ? type : 'info';
  const { label, iconName } = toastTypes[variant];
  const ms = variant === 'error' ? 6000 : 3500;
  const el = document.createElement('div');
  el.className = `toast toast-${variant}`;
  el.style.setProperty('--toast-ms', `${ms}ms`);
  mount(el, html`
    <span class="toast-icon">${raw(icon(iconName, 18))}</span>
    <div class="toast-text">
      <strong class="toast-title">${label}</strong>
      <div class="toast-message"></div>
    </div>
    <button type="button" class="toast-close" aria-label="Dismiss">&times;</button>
    <span class="toast-bar" aria-hidden="true"></span>`);
  $('.toast-message', el).textContent = message;
  box.appendChild(el);
  box.scrollTop = box.scrollHeight;

  // The bar runs down while the message is open and pauses under the mouse; with reduced motion a timer is used.
  let gone = false;
  const dismiss = () => {
    if (gone) return;
    gone = true;
    el.classList.add('leaving');
    setTimeout(() => el.remove(), 180);
  };
  $('.toast-close', el).addEventListener('click', dismiss);
  if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) setTimeout(dismiss, ms);
  else $('.toast-bar', el).addEventListener('animationend', dismiss);
}

/**
 * openModal({ title, body, size, buttons, onOpen })
 *   buttons: [{ label, kind, onClick(close, modalEl) }]  (onClick may return a promise)
 * returns { close, el }
 */
export function openModal({ title, body, size = '', buttons = [], onOpen, onClose }) {
  // size "drawer": the details slide in from the right side of the screen instead of opening in the middle.
  // Its buttons sit right under the title (the X closes it, so a "Close" button is not repeated).
  const drawer = size === 'drawer';
  if (drawer) buttons = buttons.filter((b) => b.label !== 'Close');
  const overlay = document.createElement('div');
  overlay.className = drawer ? 'overlay drawer-overlay' : 'overlay';
  overlay.innerHTML = `
    <div class="modal ${size}" role="dialog" aria-modal="true">
      <div class="modal-head"><h2>${esc(title)}</h2>${drawer ? '<button type="button" data-expand aria-label="Make wider" title="Make wider">&#x2922;</button>' : ''}<button type="button" data-close aria-label="Close">&times;</button></div>
      <div class="modal-body"></div>
      <div class="modal-foot"></div>
    </div>`;
  document.body.appendChild(overlay);
  if (drawer) {
    $('.modal-head', overlay).after($('.modal-foot', overlay));
    $('[data-expand]', overlay).addEventListener('click', () => $('.modal', overlay).classList.toggle('expanded'));
  }

  const bodyEl = $('.modal-body', overlay);
  mount(bodyEl, body instanceof Raw ? body : html`${body}`);
  const foot = $('.modal-foot', overlay);

  let closed = false;
  const close = () => {
    if (closed) return;
    closed = true;
    overlay.remove();
    document.removeEventListener('keydown', onKey);
    if (onClose) onClose();
  };
  const onKey = (e) => { if (e.key === 'Escape') close(); };
  document.addEventListener('keydown', onKey);
  $('[data-close]', overlay).addEventListener('click', close);
  overlay.addEventListener('mousedown', (e) => { if (e.target === overlay) overlay.dataset.down = '1'; });
  overlay.addEventListener('mouseup', (e) => { if (e.target === overlay && overlay.dataset.down) close(); delete overlay.dataset.down; });

  if (!buttons.length) foot.remove();
  buttons.forEach((b) => {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = `btn ${b.kind || ''}`;
    btn.textContent = b.label;
    btn.addEventListener('click', async () => {
      if (btn.disabled) return;
      btn.disabled = true;
      try { await b.onClick(close, overlay); } finally { if (!closed) btn.disabled = false; }
    });
    foot.appendChild(btn);
  });

  if (onOpen) onOpen(overlay, close);
  const first = $('input:not([type=hidden]):not([disabled]), select, textarea', bodyEl);
  if (first) first.focus();
  return { close, el: overlay };
}

/** A picture with a magnifying-glass-plus badge. Clicking it opens the image viewer (see the listener below). */
export function zoomable(src, title, imgClass = 'thumb', size = 'small') {
  return html`<button type="button" class="zoomable ${size}" data-zoom="${src}" data-title="${title}" title="View larger image" aria-label="View larger image"><img class="${imgClass}" src="${src}" alt="" loading="lazy">${raw(icon('zoomin'))}</button>`;
}

const ZOOM_STEPS = [1, 1.5, 2, 3, 4];

export function openImageViewer(src, title) {
  let step = 0;
  const viewer = openModal({
    title: title || 'Image',
    size: 'wide',
    body: html`
      <div class="viewer-tools">
        <button type="button" class="btn btn-sm btn-icon" data-v="out" title="Zoom out">${raw(icon('zoomout'))}</button>
        <button type="button" class="btn btn-sm btn-icon" data-v="in" title="Zoom in">${raw(icon('zoomin'))}</button>
        <button type="button" class="btn btn-sm" data-v="fit">Fit to window</button>
      </div>
      <div class="viewer-stage"><img src="${src}" alt=""></div>`,
    buttons: [{ label: 'Close', onClick: (close) => close() }],
  });
  const img = $('.viewer-stage img', viewer.el);
  const apply = () => { img.style.width = `${ZOOM_STEPS[step] * 100}%`; img.style.maxHeight = step === 0 ? '70vh' : 'none'; };
  $('.viewer-tools', viewer.el).addEventListener('click', (e) => {
    const b = e.target.closest('[data-v]');
    if (!b) return;
    if (b.dataset.v === 'in') step = Math.min(step + 1, ZOOM_STEPS.length - 1);
    else if (b.dataset.v === 'out') step = Math.max(step - 1, 0);
    else step = 0;
    apply();
  });
  apply();
}

// One listener for every picture marked with data-zoom, including ones drawn later.
document.addEventListener('click', (e) => {
  const z = e.target.closest('[data-zoom]');
  if (!z) return;
  e.stopPropagation();
  openImageViewer(z.dataset.zoom, z.dataset.title);
}, true);

export function showError(modalEl, message) {
  let box = $('.form-error', modalEl);
  if (!box) {
    box = document.createElement('div');
    box.className = 'form-error';
    $('.modal-body', modalEl).prepend(box);
  }
  box.textContent = message;
  box.scrollIntoView({ block: 'nearest' });
}

/**
 * A form in a modal. onSubmit(values, form) runs when the user presses the main button or Enter.
 * If it throws, the message is shown inside the dialog and nothing is closed.
 */
export function formModal({ title, body, submitLabel = 'Save', size = '', onSubmit, onOpen, onClose }) {
  let modal;
  const run = async (close, el) => {
    const form = $('form', el);
    if (!form.reportValidity()) return;
    try {
      const values = {};
      new FormData(form).forEach((v, k) => { values[k] = typeof v === 'string' ? v.trim() : v; });
      const result = await onSubmit(values, form, el);
      if (result !== false) close();
    } catch (e) {
      showError(el, e.message || 'Something went wrong.');
    }
  };
  modal = openModal({
    title,
    size,
    onClose,
    body: html`<form autocomplete="off">${body}</form>`,
    buttons: [
      { label: 'Cancel', onClick: (close) => close() },
      { label: submitLabel, kind: 'btn-primary', onClick: run },
    ],
    onOpen: (el, close) => {
      $('form', el).addEventListener('submit', (e) => { e.preventDefault(); run(close, el); });
      if (onOpen) onOpen(el, close);
    },
  });
  return modal;
}

export function confirmDialog({ title = 'Please confirm', message, confirmLabel = 'Confirm', danger = false }) {
  return new Promise((resolve) => {
    let answered = false;
    openModal({
      title,
      size: 'narrow',
      body: message instanceof Raw ? message : html`<p style="margin:0">${message}</p>`,
      buttons: [
        { label: 'Cancel', onClick: (close) => { answered = true; resolve(false); close(); } },
        { label: confirmLabel, kind: danger ? 'btn-danger solid' : 'btn-primary', onClick: (close) => { answered = true; resolve(true); close(); } },
      ],
      onClose: () => { if (!answered) resolve(false); },
    });
  });
}

// A 4-digit PIN field (numbers only, hidden). Used wherever the signed-in person confirms an action.
export const pinField = (label = 'PIN') => html`
  <div class="field"><label>${label} <span class="req">*</span></label>
    <input type="password" name="pin" inputmode="numeric" pattern="[0-9]{4}" maxlength="4" minlength="4" autocomplete="off" placeholder="4 numbers" required>
    <div class="hint">Your own 4-digit PIN. Set it in Settings &gt; My account if you have none.</div></div>`;

// Every delete goes through here: first the usual question, then the 4-digit PIN of the signed-in person.
// The server checks the PIN again, so this is not only a screen. `request(pin)` does the delete and
// may throw; the message is shown inside the PIN window so the person can try again.
export async function confirmDelete({ title, message, request }) {
  const ok = await confirmDialog({ title, message, confirmLabel: 'Delete', danger: true });
  if (!ok) return false;
  let done = false;
  await new Promise((resolve) => {
    formModal({
      title: 'Enter your PIN',
      size: 'narrow',
      submitLabel: 'Delete',
      body: html`<p style="margin-top:0">To protect your data, enter your 4-digit PIN to finish deleting.</p>${pinField()}`,
      onSubmit: async (v) => { await request(v.pin); done = true; },
      onClose: resolve,
    });
  });
  return done;
}

// A left arrow for the start of a page heading. It goes back to the page the person came from;
// `fallback` is used when there is no such page (for example when the link was opened directly).
export function backButton(fallback = '', title = 'Back') {
  const previous = app.previousHash || '';
  const target = previous && previous !== location.hash ? previous : fallback;
  if (!target) return '';
  return html`<a class="btn btn-icon back-btn" href="${target}" title="${title}" aria-label="${title}">${raw(icon('back', 18))}</a>`;
}

export function alertDialog(title, message) {
  openModal({ title, size: 'narrow', body: html`<p style="margin:0">${message}</p>`, buttons: [{ label: 'OK', kind: 'btn-primary', onClick: (c) => c() }] });
}

// Shows the page as it will print, and only prints when the user presses Print.
// content: markup from html`` or a DOM node. The page itself is printed through the hidden #print-area
// (see @media print in app.css).
export function printMarkup(content, hint = 'Print preview. Check the page, then press Print to send it to the printer.', doc = null) {
  const fill = (target) => {
    if (content instanceof Node) target.appendChild(content.cloneNode(true));
    else mount(target, content);
  };
  const preview = document.createElement('div');
  preview.className = 'print-preview';
  const paper = doc ? `<label>Paper <select data-paper-size>${Object.keys(paperSizes).map((size) => `<option>${size}</option>`).join('')}</select></label>
    ${doc.allowPdf === false ? '' : '<button type="button" class="btn" data-pp="pdf">Download PDF</button>'}` : '';
  preview.innerHTML = `<div class="pp-bar"><span>${esc(hint)}</span>${paper}<button type="button" class="btn btn-primary" data-pp="print">Print</button><button type="button" class="btn" data-pp="close">Close</button></div><div class="pp-scroll"><div class="pp-page"></div></div>`;
  document.body.appendChild(preview);
  const sheet = $('.pp-page', preview);
  fill(sheet);
  let layout = doc?.layout;
  if (doc) {
    const select = $('[data-paper-size]', preview);
    const print = $('[data-pp="print"]', preview), pdf = $('[data-pp="pdf"]', preview);
    select.addEventListener('change', async () => {
      select.disabled = print.disabled = true;
      if (pdf) pdf.disabled = true;
      try {
        layout = await layoutDocument(doc, select.value);
        mount(sheet, documentPages(layout));
      } catch (e) {
        select.value = layout.paper;
        toast(e.message, 'bad');
      } finally {
        select.disabled = print.disabled = false;
        if (pdf) pdf.disabled = false;
      }
    });
  }

  const close = () => { preview.remove(); document.removeEventListener('keydown', onKey); };
  const onKey = (e) => { if (e.key === 'Escape') close(); };
  document.addEventListener('keydown', onKey);
  preview.addEventListener('click', async (e) => {
    const b = e.target.closest('[data-pp]');
    if (!b) return;
    if (b.dataset.pp === 'close') { close(); return; }
    if (b.dataset.pp === 'pdf') {
      b.disabled = true;
      try { await saveDocumentPdf(doc, layout); } catch (err) { toast(err.message, 'bad'); }
      finally { b.disabled = false; }
      return;
    }
    const area = document.getElementById('print-area');
    area.textContent = '';
    if (doc) area.appendChild(sheet.firstElementChild.cloneNode(true));
    else fill(area);
    const done = () => { area.innerHTML = ''; window.removeEventListener('afterprint', done); };
    window.addEventListener('afterprint', done);
    window.print();
  });
}

async function saveDocumentPdf(doc, layout) {
  const { permissions } = await get('/api/me');
  if (doc.pdfPermissions && !doc.pdfPermissions.some((permission) => permissions.includes(permission)))
    throw new Error('You do not have permission to export this document.');
  const url = URL.createObjectURL(await documentPdf(layout));
  const link = document.createElement('a');
  link.href = url;
  link.download = `${doc.title.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'document'}.pdf`;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 4000);
}

export async function showDocument(doc, action) {
  try {
    const layout = await layoutDocument(doc);
    if (action === 'pdf') await saveDocumentPdf(doc, layout);
    else printMarkup(documentPages(layout), undefined, { ...doc, layout });
  } catch (err) { toast(err.message, 'bad'); }
}
export function downloadUrl(url) {
  const a = document.createElement('a');
  a.href = url;
  a.download = '';
  document.body.appendChild(a);
  a.click();
  a.remove();
}

// ---------------------------------------------------------------- list popups
// Works for every table with class "list", so each page gets it without its own code.
const noPopup = '#cart, .modal, #print-area, .print-preview, .perm-table';

function rowDetails(row) {
  const heads = $$('thead th', row.closest('table')).map((th) => th.textContent.trim());
  const customer = row.dataset.customer;  // customer rows show the real name, the picture and a way to the profile
  // a two-column summary table has no headings: the first cell names the figure
  const summary = !heads.length && row.cells.length === 2;
  const pairs = (summary
    ? [[row.cells[0].innerText.trim(), row.cells[1].innerText.trim()]]
    : [...row.cells].map((cell, i) => [heads[i], cell.classList.contains('actions') ? '' : cell.innerText.trim()]))
    .filter(([label, value]) => label && value);
  const extra = (row.dataset.info || '').split('\n').filter(Boolean).map((line) => line.split(/: (.*)/s));
  // the title is the column that names the record (Name, Product, ...), not an id column
  const naming = pairs.find(([label]) => /^(full )?name$|^(product|item|customer|supplier|equipment|category|user|member)\b/i.test(label));
  const heading = row.dataset.name || (summary && pairs[0] ? pairs[0][0] : (naming || pairs[0] || ['', 'Details'])[1].split('\n')[0]);
  const mine = row.dataset.profile !== undefined && Number(row.dataset.profile) === app.user.id;
  openModal({
    title: mine ? `${heading} (You)` : heading,
    size: 'drawer',
    // rows that stand for a person carry data-photo ("" when they have no picture yet)
    // the picture of a person sits on the right of the details
    body: html`<div class="popup-person"><dl class="kv">${[...pairs, ...extra].map(([label, value]) => html`<dt>${label}</dt><dd class="pre">${value}</dd>`)}</dl>${row.dataset.photo === undefined ? '' : html`<div class="popup-photo">${row.dataset.photo
      ? html`<img src="${row.dataset.photo}" alt="Profile picture">` : raw(icon('user'))}</div>`}</div>`,
    buttons: [
      // rows that know where their full record is (recent activity) lead there instead of just closing
      ...(row.dataset.more ? [{ label: 'More details', kind: 'btn-primary', onClick: (c) => { c(); location.hash = row.dataset.more; } }] : []),
      ...(row.dataset.profile ? [{ label: mine ? 'View my profile' : 'View profile', kind: 'btn-primary', onClick: (c) => { c(); location.hash = `#/user?id=${row.dataset.profile}`; } }] : []),
      ...(customer ? [{ label: 'View profile', kind: 'btn-primary', onClick: (c) => { c(); location.hash = `#/members?id=${customer}`; } }] : []),
      // the same details on paper
      { label: 'Print', onClick: () => {
        void showDocument({ title: heading, allowPdf: false, sections: [{ columns: ['Field', 'Value'], rows: [...pairs, ...extra] }] }, 'print');
      } },
    ],
  });
}

// A list that is shown a page at a time keeps a way to draw all of its rows (see paginate),
// so Export PDF and Print always carry the whole list, not just the page on the screen.
function wholeList(table) {
  for (let box = table.parentElement; box && box.id !== 'content'; box = box.parentElement)
    if (box.fullTable) return box.fullTable();
  return table;
}

async function listDocument(title, shown, action) {
  let table;
  try { table = await wholeList(shown); } catch (e) { toast(e.message, 'bad'); return; }
  const section = documentTable(table, { namedOnly: true });
  if (action === 'pdf' && (!section.columns.length || section.columns.length > 12 || section.rows.length + section.totals.length > 3000)) {
    toast('Export PDF supports up to 12 columns and 3,000 rows.', 'bad');
    return;
  }
  const details = `Report date: ${new Date().toLocaleString()} · ${app.user.full_name} · ${section.rows.length} rows`;
  const allowPdf = section.columns.length > 0 && section.columns.length <= 12 && section.rows.length + section.totals.length <= 3000;
  return showDocument({ title, details, sections: [section], allowPdf }, action);
}

// A list in a window of its own, with Export PDF and Print. Used for any list title that is clicked.
export async function listPopup(title, table) {
  let copy;
  try { copy = (await wholeList(table)).cloneNode(true); } catch (e) { toast(e.message, 'bad'); return; }
  $$('.actions', copy).forEach((c) => { c.textContent = ''; });
  const popup = openModal({
    title, size: 'xwide', body: html`<div class="table-wrap popup-list"></div>`,
    buttons: [
      { label: 'Close', onClick: (c) => c() },
      { label: 'Export PDF', onClick: () => listDocument(title, table, 'pdf') },
      { label: 'Print', kind: 'btn-primary', onClick: () => listDocument(title, table, 'print') },
    ],
  });
  $('.popup-list', popup.el).appendChild(copy);
}

// ---------------------------------------------------------------- Export PDF and Print on every list
function listTitle(table) {
  const card = table.closest('.card') || table.parentElement;
  const before = card.previousElementSibling;
  if (before && before.matches('h2.section-title')) return before.textContent.trim();
  const head = $('.card-head', card);
  if (head) return head.textContent.trim();
  const h1 = $('#content .page-head h1');
  const tab = $('#content .tabs .active');
  const parts = [h1 && h1.textContent.trim(), tab && tab.textContent.trim()].filter(Boolean);
  return [...new Set(parts)].join(' - ') || 'List';
}

// Puts a small "Export PDF / Print" bar above each list that has rows. Redone whenever the page changes.
function syncListTools() {
  const holds = (el) => el && (el.matches('table.list') || $('table.list tbody tr', el));
  $$('#content .list-tools').forEach((bar) => { if (!holds(bar.nextElementSibling)) bar.remove(); });
  $$('#content table.list').forEach((table) => {
    if (table.closest(noPopup) || !$('tbody tr', table)) return;
    const anchor = table.closest('.table-wrap') || table;
    if (anchor.previousElementSibling && anchor.previousElementSibling.matches('.list-tools')) return;
    const bar = document.createElement('div');
    bar.className = 'list-tools no-print';
    bar.innerHTML = '<button type="button" class="btn btn-sm" data-lt="pdf">Export PDF</button><button type="button" class="btn btn-sm" data-lt="print">Print</button>';
    anchor.before(bar);
  });
}
let syncQueued = false;
new MutationObserver(() => {
  if (syncQueued) return;
  syncQueued = true;
  requestAnimationFrame(() => { syncQueued = false; enhanceLists(); syncListTools(); });
}).observe(document.body, { childList: true, subtree: true });

document.addEventListener('click', async (e) => {
  const b = e.target.closest('.list-tools [data-lt]');
  if (!b) return;
  const table = b.parentElement.nextElementSibling && (b.parentElement.nextElementSibling.matches('table.list') ? b.parentElement.nextElementSibling : $('table.list', b.parentElement.nextElementSibling));
  if (!table) return;
  const title = listTitle(table);
  await listDocument(title, table, b.dataset.lt);
});
// Closes every popup and drawer, then opens a page (the "View full details" buttons and the Out of stock links).
export function leaveTo(hash) {
  $$('.overlay [data-close]').forEach((b) => b.click());
  location.hash = hash;
}

// "Out of stock" written anywhere (a label or a badge) leads to Inventory with that filter on.
// Runs before the other click handlers so a row or card around the text does not also open.
document.addEventListener('click', (e) => {
  const t = e.target.closest('.oos-text, .stock-out');
  if (!t || !/out of stock/i.test(t.textContent) || t.closest('.tile, #cart, .perm-table, .print-preview, #print-area')) return;
  if (!app.can('inventory.view')) return;
  e.stopPropagation();
  leaveTo('#/inventory?stock=out_of_stock');
}, true);

// the chart of a card, when its heading was clicked
function cardChart(target) {
  const head = target.closest('#content .card-head');
  const card = head && head.parentElement;
  return card ? $('.chart-svg, .donut-wrap, .hbar', card) : null;
}

// the list that belongs to a title
function tableFor(heading) {
  if (heading.matches('h2.section-title')) return heading.nextElementSibling && $('table.list', heading.nextElementSibling);
  if (heading.matches('.card-head')) return $('table.list', heading.parentElement);
  return $('#content table.list');
}

document.addEventListener('click', (e) => {
  if (e.target.closest('button, a, input, select, textarea, label')) return;
  // a chart part with its own details (dashboard) does not also enlarge the whole chart
  // (rows with data-product open the product drawer themselves, so they must not also open the row popup)
  if (e.target.closest('[data-open]:not([data-open=""]), [data-box], [data-product]')) return;
  // charts open large in the middle of the screen
  const chart = e.target.closest('#content .chart-svg, #content .donut-wrap, #content .hbar') || cardChart(e.target);
  if (chart && !chart.closest(noPopup)) {
    const holder = chart.matches('.hbar') ? chart.parentElement : chart;
    const head = holder.closest('.card') && $('.card-head', holder.closest('.card'));
    const title = (head ? head.firstChild.textContent : $('#content .page-head h1').textContent).trim();
    const popup = openModal({ title, size: 'xwide', body: html`<div class="popup-chart"></div>`, buttons: [{ label: 'Close', onClick: (c) => c() }] });
    $('.popup-chart', popup.el).appendChild(holder.cloneNode(true));
    return;
  }
  const heading = e.target.closest('#content .page-head h1, #content h2.section-title, #content .card-head');
  if (heading && !heading.closest(noPopup)) {
    const table = tableFor(heading);
    if (table) listPopup(heading.textContent.trim(), table);
    return;
  }
  const row = e.target.closest('#content table.list tbody tr');
  // rows marked "clickable" already open their own, richer details
  if (row && !row.classList.contains('clickable') && !row.closest(noPopup)) rowDetails(row);
});

// ---------------------------------------------------------------- pages for long lists
// Draws "rows" a page at a time inside "box": drawTable(pageRows) plus numbered buttons and arrows.
// The numbered buttons under a list.
export const pagerMarkup = (page, pages, perPage, total, alwaysShow = false) => {
  if (pages <= 1 && !alwaysShow) return '';
  // at most five numbers, kept around the current page
  const first = Math.max(1, Math.min(page - 2, pages - 4));
  const numbers = Array.from({ length: Math.min(5, pages) }, (_, i) => first + i);
  const button = (to, label, title, extra = '') => html`<button type="button" class="btn btn-sm ${extra}" data-page="${to}" title="${title}" ${to < 1 || to > pages ? 'disabled' : ''}>${label}</button>`;
  return html`<div class="pager">
        ${button(page - 1, '\u2039', 'Previous page')}
        ${numbers.map((n) => button(n, n, `Page ${n}`, n === page ? 'btn-primary' : ''))}
        ${button(page + 1, '\u203a', 'Next page')}
        <span class="muted">${(page - 1) * perPage + 1}-${Math.min(page * perPage, total)} of ${total}</span></div>`;
};

export function paginate(box, rows, drawTable, perPage = 10, alwaysShow = false) {
  const pages = Math.max(1, Math.ceil(rows.length / perPage));
  let page = 1;
  // every row, drawn off-screen, for Export PDF and Print
  box.fullTable = () => {
    const holder = document.createElement('div');
    mount(holder, drawTable(rows));
    return $('table', holder);
  };
  // sorts all the rows (not just this page): the rows are put in the order of the column's cells
  box.sortBy = (col, dir) => {
    const cells = $$('tbody tr', box.fullTable());
    if (cells.length !== rows.length) return;
    const order = sortedOrder(cells, col, dir);
    rows = order.map((i) => rows[i]);
    box.sortState = { col, dir };
    page = 1;
    draw();
  };
  const draw = () => {
    mount(box, html`${drawTable(rows.slice((page - 1) * perPage, page * perPage))}${pagerMarkup(page, pages, perPage, rows.length, alwaysShow)}`);
  };
  box.addEventListener('click', (e) => {
    const b = e.target.closest('[data-page]');
    if (!b) return;
    page = Number(b.dataset.page);
    draw();
  });
  draw();
}

// ---------------------------------------------------------------- sorting and pages for every list
// Any table.list can be sorted by pressing a column heading (a second press reverses it), and a list
// that is not already paged by paginate() shows 15 rows at a time.
const AUTO_PER_PAGE = 15;

// Ordinary navigation only downloads one page. Existing column sorts and documents
// need the complete filtered set, so fetch it on demand using the same summary API.
export function serverList(box, url, key, filters, drawTable, onPage) {
  let version = 0;
  let page = 1;
  let sorted = null;
  const tableOf = (rows) => {
    const holder = document.createElement('div');
    mount(holder, drawTable(rows));
    return $('table', holder);
  };
  const allRows = async (query) => (await get(url, query))[key];
  function show(rows, total, query) {
    onPage(rows, total);
    const pages = Math.ceil(total / AUTO_PER_PAGE);
    mount(box, html`${drawTable(rows)}${pagerMarkup(page, pages, AUTO_PER_PAGE, total)}`);
    const complete = async () => sorted || (total === rows.length ? rows : await allRows(query));
    box.fullTable = async () => tableOf(await complete());
    box.sortBy = async (col, dir) => {
      const current = ++version;
      try {
        const all = await complete();
        if (current !== version || !all.length) return;
        const order = sortedOrder($$('tbody tr', tableOf(all)), col, dir);
        sorted = order.map((i) => all[i]);
        box.sortState = { col, dir };
        page = 1;
        show(sorted.slice(0, AUTO_PER_PAGE), sorted.length, query);
      } catch (e) { if (current === version) toast(e.message, 'bad'); }
    };
  }
  async function fetchPage(target) {
    const current = ++version;
    const query = { ...filters };
    try {
      const result = await get(url, { ...query, page: target, page_size: AUTO_PER_PAGE });
      if (current !== version) return;
      sorted = null;
      box.sortState = null;
      page = result.page;
      show(result[key], result.total, query);
    } catch (e) { if (current === version) toast(e.message, 'bad'); }
  }
  box.addEventListener('click', (e) => {
    const button = e.target.closest('[data-page]');
    if (!button) return;
    const target = Number(button.dataset.page);
    if (!sorted) return fetchPage(target);
    ++version;
    page = target;
    show(sorted.slice((page - 1) * AUTO_PER_PAGE, page * AUTO_PER_PAGE), sorted.length, { ...filters });
  });
  // Form callbacks may supply a saved object. Always reload from the first page.
  return () => fetchPage(1);
}
const NUMBER = /^[^\d\-+.]{0,3}-?[\d,]*\.?\d+\s?%?$/;

function sortKey(td) {
  const text = (td.dataset.sort !== undefined ? td.dataset.sort : td.innerText || td.textContent || '').trim().replace(/\s+/g, ' ');
  if (NUMBER.test(text)) return { n: Number(text.replace(/[^\d.\-]/g, '')) };
  const when = /\b(19|20)\d\d\b/.test(text) ? Date.parse(text) : NaN;
  if (!Number.isNaN(when)) return { n: when };
  return { s: text.toLowerCase() };
}

// the order (as row positions) the rows get when sorted by one column
export function sortedOrder(trs, col, dir) {
  const keys = trs.map((tr) => sortKey(tr.cells[col] || document.createElement('td')));
  const sign = dir === 'descending' ? -1 : 1;
  return trs.map((_, i) => i).sort((a, b) => {
    const x = keys[a], y = keys[b];
    const diff = x.n !== undefined && y.n !== undefined ? x.n - y.n : String(x.s ?? x.n).localeCompare(String(y.s ?? y.n), undefined, { numeric: true });
    return sign * diff || a - b;
  });
}

function markHeads(table, state) {
  $$('thead th', table).forEach((th, i) => {
    if (!th.textContent.trim()) return;
    th.classList.add('sortable');
    th.setAttribute('aria-sort', state && state.col === i ? state.dir : 'none');
  });
}

// the paginate() box a table sits in, if any
const pagedBox = (table) => { for (let b = table.parentElement; b && b.id !== 'content'; b = b.parentElement) if (b.sortBy) return b; return null; };

function enhanceList(table) {
  if (table.dataset.enhanced || table.matches('.perm-table') || table.closest('#cart, #print-area, .print-preview')) return;
  const box = pagedBox(table);
  if (box) { table.dataset.enhanced = '1'; markHeads(table, box.sortState); return; }
  const body = table.tBodies[0];
  if (!body || !table.closest('#content') || table.closest(noPopup)) return;
  let rows = [...body.rows];
  // lists whose rows span columns (group headings, notes) are not plain lists; leave them alone
  if (!rows.length || rows.some((r) => r.cells.length < 2)) return;
  table.dataset.enhanced = '1';
  const original = rows.slice();
  const state = { col: -1, dir: 'none', page: 1 };
  const pager = document.createElement('div');
  pager.className = 'pager-host no-print';
  table.after(pager);
  const draw = () => {
    const pages = Math.max(1, Math.ceil(rows.length / AUTO_PER_PAGE));
    state.page = Math.min(state.page, pages);
    body.replaceChildren(...rows.slice((state.page - 1) * AUTO_PER_PAGE, state.page * AUTO_PER_PAGE));
    mount(pager, pagerMarkup(state.page, pages, AUTO_PER_PAGE, rows.length));
    markHeads(table, state.col < 0 ? null : state);
  };
  // Export PDF and Print carry every row, in the order on the screen
  table.parentElement.fullTable = () => {
    const copy = table.cloneNode(true);
    copy.tBodies[0].replaceChildren(...rows.map((r) => r.cloneNode(true)));
    return copy;
  };
  table.sortBy = (col, dir) => {
    state.col = col; state.dir = dir; state.page = 1;
    rows = sortedOrder(original, col, dir).map((i) => original[i]);
    draw();
  };
  pager.addEventListener('click', (e) => {
    const b = e.target.closest('[data-page]');
    if (b) { state.page = Number(b.dataset.page); draw(); }
  });
  if (rows.length > 1) draw(); else markHeads(table, null);
}

document.addEventListener('click', (e) => {
  const th = e.target.closest('th.sortable');
  if (!th) return;
  const table = th.closest('table');
  const col = [...th.parentElement.children].indexOf(th);
  const dir = th.getAttribute('aria-sort') === 'ascending' ? 'descending' : 'ascending';
  const box = pagedBox(table);
  if (box) box.sortBy(col, dir); else if (table.sortBy) table.sortBy(col, dir);
});

export function enhanceLists() { $$('table.list').forEach(enhanceList); }
