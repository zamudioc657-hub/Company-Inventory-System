import { get, post, qs } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, money, num, dateTime, periodPreset, debounce } from '../util.js';
import { icon } from '../icons.js';
import { openModal, formModal, toast, downloadUrl, showDocument } from '../ui.js';
import { openReceiptById } from '../receipt.js';

export const statusBadge = (s) => (s === 'voided' ? html`<span class="badge bad">Voided</span>` : html`<span class="badge ok">Completed</span>`);

const PAY_BADGE = { paid: ['ok', 'Paid'], partial: ['low', 'Partially paid'], unpaid: ['out', 'Unpaid'], refunded: ['muted', 'Refunded'] };
const payBadge = (s) => html`<span class="badge ${PAY_BADGE[s][0]}">${PAY_BADGE[s][1]}</span>`;

export async function render(container, query) {
  const viewAll = app.can('sales.view_all');
  const [from0, to0] = periodPreset('30d');
  const filters = { from: from0, to: to0, search: '', status: '' };
  let sales = [];

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('history'))} ${viewAll ? 'Sales History' : 'My Transactions'}</h1>
      <span class="sub" id="h-count"></span>
      <div class="actions">
        <button class="btn btn-primary" id="exp-pdf" type="button">${raw(icon('download'))} Download PDF</button>
        <button class="btn" id="history-print" type="button">${raw(icon('print'))} Print</button>
        ${app.can('reports.export') ? html`
          <button class="btn" id="exp-txn" type="button">${raw(icon('download'))} Export transactions (CSV)</button>
          <button class="btn" id="exp-rec" type="button">${raw(icon('download'))} Export sales records (CSV)</button>` : ''}
      </div>
    </div>
    <div class="filters">
      <div class="searchbox grow">${raw(icon('search'))}<input type="text" id="h-search" placeholder="Search by transaction ID, receipt no., product or staff..."></div>
      <label>From <input type="date" id="h-from" value="${filters.from}"></label>
      <label>To <input type="date" id="h-to" value="${filters.to}"></label>
      <select id="h-status"><option value="">All statuses</option><option value="completed">Completed</option><option value="voided">Voided</option></select>
    </div>
    <div class="card flush"><div class="card-body table-wrap" id="h-table"></div></div>`);

  async function load() {
    const data = await get('/api/sales', filters);
    sales = data.sales;
    const valid = sales.filter((s) => s.status === 'completed');
    const sum = valid.reduce((a, s) => a + Math.round(s.total * 100), 0);
    $('#h-count', container).textContent = `${num(data.count)} transactions - ${money(sum / 100)} completed sales`;
    mount($('#h-table', container), sales.length ? html`
      <table class="list">
        <thead><tr><th>Transaction ID</th><th>Date and time</th>${viewAll ? html`<th>Staff</th>` : ''}<th class="num">Units</th><th>Payment</th><th class="num">Total</th><th>Paid status</th><th>Status</th><th></th></tr></thead>
        <tbody>${sales.map((s) => html`
          <tr class="clickable ${s.status === 'voided' ? 'dim' : ''}" data-id="${s.id}">
            <td class="mono">${s.transaction_no}</td>
            <td class="nowrap">${dateTime(s.created_at)}</td>
            ${viewAll ? html`<td>${s.staff}</td>` : ''}
            <td class="num">${num(s.item_count)}</td>
            <td>${s.payment_method}</td>
            <td class="num"><strong>${money(s.total)}</strong></td>
            <td>${payBadge(s.payment_status)}</td>
            <td>${statusBadge(s.status)}</td>
            <td class="actions"><button class="btn btn-sm" data-act="view" type="button">${raw(icon('eye'))} Details</button></td>
          </tr>`)}</tbody>
      </table>` : html`<div class="empty">No transactions found for these filters.</div>`);
  }

  async function details(id) {
    let sale;
    try { sale = (await get(`/api/sales/${id}`)).sale; } catch (e) { toast(e.message, 'bad'); return; }
    const modal = openModal({
      title: `Transaction ${sale.transaction_no}`,
      size: 'drawer',
      body: html`
        <dl class="kv">
          <dt>Transaction ID</dt><dd class="mono">${sale.transaction_no}</dd>
          <dt>Receipt number</dt><dd class="mono">${sale.receipt_no}</dd>
          <dt>Date and time</dt><dd>${dateTime(sale.created_at)}</dd>
          <dt>Staff</dt><dd>${sale.staff}</dd>
          <dt>Payment method</dt><dd>${sale.payment_method}</dd>
          <dt>Status</dt><dd>${statusBadge(sale.status)}</dd>
          <dt>Payment status</dt><dd>${payBadge(sale.payment_status)}${sale.balance > 0 ? ` Balance ${money(sale.balance)}` : ''}</dd>
          ${sale.member_name ? html`<dt>Member</dt><dd>${sale.member_name} (${sale.member_no})</dd>` : ''}
          ${sale.notes ? html`<dt>Notes</dt><dd>${sale.notes}</dd>` : ''}
          ${sale.status === 'voided' ? html`<dt>Voided</dt><dd>${dateTime(sale.voided_at)} by ${sale.voided_by}<br><span class="muted">Reason: ${sale.void_reason}</span></dd>` : ''}
        </dl>
        <table class="list" style="margin-top:14px">
          <thead><tr><th>Product</th><th>Code</th><th class="num">Qty</th><th class="num">Unit price</th><th class="num">Subtotal</th></tr></thead>
          <tbody>${sale.items.map((i) => html`<tr><td>${i.name}</td><td class="mono">${i.sku}</td><td class="num">${i.quantity}</td><td class="num">${money(i.unit_price)}</td><td class="num">${money(i.subtotal)}</td></tr>`)}${(sale.extras || []).map((x) => html`<tr><td>${x.name}</td><td class="mono">-</td><td class="num">${x.quantity}</td><td class="num">${money(x.unit_price)}</td><td class="num">${money(x.subtotal)}</td></tr>`)}</tbody>
          <tfoot>
            <tr><td colspan="4">Total amount</td><td class="num">${money(sale.total)}</td></tr>
            <tr><td colspan="4">Amount received</td><td class="num">${money(sale.amount_received)}</td></tr>
            <tr><td colspan="4">Change</td><td class="num">${money(sale.change)}</td></tr>
          </tfoot>
        </table>
        ${sale.payments.length ? html`<h3 style="margin:14px 0 6px">Payments</h3>
          <table class="list"><thead><tr><th>Date and time</th><th>Type</th><th>Method</th><th>Staff</th><th class="num">Amount</th></tr></thead>
          <tbody>${sale.payments.map((p) => html`<tr><td>${dateTime(p.created_at)}</td><td>${p.kind === 'refund' ? 'Refund' : 'Payment'}</td><td>${p.method}</td><td>${p.staff}</td><td class="num">${money(p.amount)}</td></tr>`)}</tbody></table>` : ''}`,
      buttons: [
        { label: 'Close', onClick: (c) => c() },
        ...(app.can('sales.create') && sale.balance > 0 ? [{ label: 'Record payment', kind: 'btn-success', onClick: (c) => { c(); recordPayment(sale); } }] : []),
        ...(app.can('sales.void') && sale.status === 'completed' ? [{ label: 'Void transaction', kind: 'btn-danger', onClick: (c) => { c(); voidSale(sale); } }] : []),
        ...(app.can('receipts.print') ? [{ label: 'View / print receipt', kind: 'btn-primary', onClick: () => openReceiptById(sale.id) }] : []),
      ],
    });
  }

  function recordPayment(sale) {
    formModal({
      title: `Payment for ${sale.transaction_no}`,
      size: 'narrow',
      submitLabel: 'Record payment',
      body: html`
        <div class="notice">Balance: <strong>${money(sale.balance)}</strong></div>
        <div class="field"><label>Payment method</label><select name="payment_method">${['Cash', 'Card', 'E-Wallet', 'Online Banking', 'Other'].map((m) => html`<option>${m}</option>`)}</select></div>
        <div class="field"><label>Amount <span class="req">*</span></label><input type="number" name="amount" min="0.01" max="${sale.balance}" step="0.01" value="${sale.balance}" required></div>`,
      onSubmit: async (v) => {
        await post(`/api/sales/${sale.id}/payments`, v);
        toast('Payment recorded.', 'ok');
        await load();
      },
    });
  }

  function voidSale(sale) {
    formModal({
      title: `Void ${sale.transaction_no}`,
      size: 'narrow',
      submitLabel: 'Void transaction',
      body: html`
        <div class="notice warn">Voiding cancels this sale of <strong>${money(sale.total)}</strong> and puts the ${num(sale.items.reduce((a, i) => a + i.quantity, 0))} unit(s) back into stock. This cannot be undone.</div>
        <div class="field"><label>Reason <span class="req">*</span></label><input type="text" name="reason" maxlength="255" required placeholder="e.g. Customer returned the items"></div>`,
      onSubmit: async (v) => {
        await post(`/api/sales/${sale.id}/void`, { reason: v.reason });
        toast('Transaction voided and stock returned.', 'ok');
        await load();
      },
    });
  }

  $('#h-table', container).addEventListener('click', (e) => {
    const row = e.target.closest('tr[data-id]');
    if (row) details(Number(row.dataset.id));
  });
  const reload = () => load().catch((e) => toast(e.message, 'bad'));
  $('#h-search', container).addEventListener('input', debounce((e) => { filters.search = e.target.value.trim(); reload(); }));
  $('#h-from', container).addEventListener('change', (e) => { filters.from = e.target.value; reload(); });
  $('#h-to', container).addEventListener('change', (e) => { filters.to = e.target.value; reload(); });
  $('#h-status', container).addEventListener('change', (e) => { filters.status = e.target.value; reload(); });

  const range = () => {
    if (!filters.from || !filters.to || filters.from > filters.to) { toast('Choose a valid date range first.', 'bad'); return null; }
    return qs({ from: filters.from, to: filters.to });
  };
  async function exportHistory(e, action) {
    const button = e.currentTarget;
    button.disabled = true;
    const selected = { ...filters };
    try {
      const { sales: records } = await get('/api/sales', selected);
      const completed = records.filter((sale) => sale.status === 'completed');
      const total = completed.reduce((cents, sale) => cents + Math.round(sale.total * 100), 0);
      await showDocument({
        title: viewAll ? 'Sales History' : 'My Transactions',
        pdfPermissions: viewAll ? ['sales.view_all'] : ['sales.view_own', 'sales.view_all'],
        details: `Filter: ${selected.from || 'start'} to ${selected.to || 'today'}${selected.status ? ` · Status: ${selected.status}` : ''}${selected.search ? ` · Search: ${selected.search}` : ''}`,
        sections: [{
          columns: ['Date and time', 'Transaction', 'Customer', 'Payment', 'Status', 'Total'],
          numeric: [false, false, false, false, false, true],
          rows: records.map((sale) => [dateTime(sale.created_at), sale.transaction_no, sale.member_name || '-',
            sale.payment_method, sale.status === 'voided' ? 'Voided' : sale.payment_status, money(sale.total)]),
        }, {
          title: 'Summary',
          rows: [['Transactions listed', num(records.length)], ['Completed', num(completed.length)],
            ['Completed total', money(total / 100)]],
        }],
      }, action);
    } catch (err) { toast(err.message, 'bad'); }
    finally { button.disabled = false; }
  }
  $('#exp-pdf', container).addEventListener('click', (e) => exportHistory(e, 'pdf'));
  $('#history-print', container).addEventListener('click', (e) => exportHistory(e, 'print'));
  const t = $('#exp-txn', container), r = $('#exp-rec', container);
  if (t) t.addEventListener('click', () => { const q = range(); if (q) downloadUrl('/api/export/transactions' + q); });
  if (r) r.addEventListener('click', () => { const q = range(); if (q) downloadUrl('/api/export/sales-records' + q); });

  await load();
  if (query && query.open) await details(Number(query.open));
}
