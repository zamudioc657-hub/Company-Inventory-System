import { get } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, money, num, dateTime, periodPreset, debounce } from '../util.js';
import { icon } from '../icons.js';
import { toast, printMarkup } from '../ui.js';
import { openReceiptById, receiptMarkup } from '../receipt.js';
import { statusBadge } from './history.js';

export async function render(container) {
  const [from0, to0] = periodPreset('30d');
  const filters = { from: from0, to: to0, search: '' };
  let list = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('receipt'))} Receipts</h1>
      <span class="sub" id="r-count"></span>
    </div>
    <div class="filters">
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="r-search" placeholder="Search by receipt number, transaction ID or product..."></div>
      <label>From <input type="date" id="r-from" value="${filters.from}"></label>
      <label>To <input type="date" id="r-to" value="${filters.to}"></label>
    </div>
    <div class="card flush"><div class="card-body table-wrap" id="r-table"></div></div>`);

  async function load() {
    const data = await get('/api/receipts', filters);
    list = data.sales;
    $('#r-count', container).textContent = `${num(data.count)} receipts`;
    mount($('#r-table', container), list.length ? html`
      <table class="list">
        <thead><tr><th>Receipt no.</th><th>Transaction ID</th><th>Date and time</th><th>Cashier</th><th>Payment</th><th class="num">Total</th><th>Status</th><th></th></tr></thead>
        <tbody>${list.map((s) => html`
          <tr class="clickable" data-id="${s.id}">
            <td class="mono"><strong>${s.receipt_no}</strong></td><td class="mono">${s.transaction_no}</td>
            <td class="nowrap">${dateTime(s.created_at)}</td><td>${s.staff}</td><td>${s.payment_method}</td>
            <td class="num">${money(s.total)}</td><td>${statusBadge(s.status)}</td>
            <td class="actions">
              <button class="btn btn-sm" data-act="view" type="button">${raw(icon('eye'))} View</button>
              <button class="btn btn-sm btn-primary" data-act="print" type="button">${raw(icon('print'))} Print</button>
            </td>
          </tr>`)}</tbody>
      </table>` : html`<div class="empty">No receipts found.</div>`);
  }

  $('#r-table', container).addEventListener('click', async (e) => {
    const row = e.target.closest('tr[data-id]');
    if (!row) return;
    const id = Number(row.dataset.id);
    const act = e.target.closest('[data-act]');
    if (act && act.dataset.act === 'print') {
      try {
        const data = await get(`/api/receipts/${id}`);
        printMarkup(receiptMarkup(data.sale, data.company));
      } catch (err) { toast(err.message, 'bad'); }
    } else {
      openReceiptById(id);
    }
  });

  const reload = () => load().catch((e) => toast(e.message, 'bad'));
  $('#r-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); reload(); }));
  $('#r-from', container).addEventListener('change', (e) => { filters.from = e.target.value; reload(); });
  $('#r-to', container).addEventListener('change', (e) => { filters.to = e.target.value; reload(); });
  await load();
}
