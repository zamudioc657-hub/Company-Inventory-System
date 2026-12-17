// Daily sales report: what was sold, collected and still unpaid on one date.
import { get, qs } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, money, num, dateTime, isoToday } from '../util.js';
import { icon } from '../icons.js';
import { toast, downloadUrl, showDocument } from '../ui.js';

export async function render(container) {
  let date = isoToday();

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('receipt'))} Daily Sales Report</h1>
      <div class="actions">${app.can('reports.daily') ? html`
        <button class="btn btn-primary" type="button" data-file="pdf">${raw(icon('download'))} Download PDF</button>
        <button class="btn" type="button" data-file="print">${raw(icon('print'))} Print</button>
        <button class="btn" type="button" data-file="csv">${raw(icon('download'))} Download CSV</button>` : ''}</div>
    </div>
    <div class="filters"><label>Date <input type="date" id="d-date" value="${date}"></label></div>
    <div id="d-body"></div>`);

  const section = (title, table) => html`<h2 class="section-title">${title}</h2><div class="card flush"><div class="card-body table-wrap">${table}</div></div>`;
  const empty = html`<div class="empty">Nothing on this date.</div>`;

  async function load() {
    const r = await get('/api/reports/daily', { date });
    const s = r.summary;
    mount($('#d-body', container), html`
      <div class="card"><div class="card-body"><dl class="kv">
        <dt>Completed transactions</dt><dd><strong>${num(s.completed)}</strong></dd>
        <dt>Total sales</dt><dd><strong>${money(s.total_sales)}</strong></dd>
        <dt>Money collected</dt><dd>${money(s.collected)}</dd>
        <dt>Still unpaid</dt><dd>${money(s.unpaid)}</dd>
        <dt>Voided</dt><dd>${num(s.voided)} (${money(s.voided_total)})</dd>
      </dl></div></div>
      ${section('Collected by payment method', r.methods.length ? html`<table class="list"><thead><tr><th>Method</th><th class="num">Amount</th></tr></thead>
        <tbody>${r.methods.map((m) => html`<tr><td>${m.method}</td><td class="num">${money(m.amount)}</td></tr>`)}</tbody></table>` : empty)}
      ${section('Items sold and services', r.items.length ? html`<table class="list"><thead><tr><th>Kind</th><th>Name</th><th class="num">Quantity</th><th class="num">Amount</th></tr></thead>
        <tbody>${r.items.map((i) => html`<tr><td>${i.kind}</td><td>${i.name}</td><td class="num">${num(i.quantity)}</td><td class="num">${money(i.amount)}</td></tr>`)}</tbody></table>` : empty)}
      ${section('Transaction breakdown', r.transactions.length ? html`<table class="list"><thead><tr><th>Date and time</th><th>Transaction</th><th>Customer</th><th>Staff</th><th>Payment</th><th>Status</th><th class="num">Total</th><th class="num">Paid</th></tr></thead>
        <tbody>${r.transactions.map((t) => html`<tr class="${t.status === 'voided' ? 'dim' : ''}"><td class="nowrap">${dateTime(t.created_at)}</td><td class="mono">${t.transaction_no}</td><td>${t.member_name || '-'}</td><td>${t.staff}</td><td>${t.payment_method}</td>
          <td>${t.status === 'voided' ? 'voided' : t.payment_status}</td><td class="num">${money(t.total)}</td><td class="num">${money(t.amount_paid)}</td></tr>`)}</tbody></table>` : empty)}`);
  }

  const reload = () => load().catch((e) => toast(e.message, 'bad'));
  $('#d-date', container).addEventListener('change', (e) => { if (e.target.value) { date = e.target.value; reload(); } });
  async function exportDaily(action, reportDate) {
    const { summary: s, methods, items, transactions } = await get('/api/reports/daily', { date: reportDate });
    return showDocument({
      title: 'Daily Sales Report',
      pdfPermissions: ['reports.daily'],
      details: `Report date: ${reportDate}`,
      sections: [
        { title: 'Summary', rows: [
          ['Completed transactions', num(s.completed)], ['Total sales', money(s.total_sales)],
          ['Money collected', money(s.collected)], ['Still unpaid', money(s.unpaid)],
          ['Voided', `${num(s.voided)} (${money(s.voided_total)})`],
        ] },
        { title: 'Collected by payment method', columns: ['Method', 'Amount'], numeric: [false, true],
          rows: methods.length ? methods.map((m) => [m.method, money(m.amount)]) : [['None', '']] },
        { title: 'Items sold and services', columns: ['Kind', 'Name', 'Quantity', 'Amount'], numeric: [false, false, true, true],
          rows: items.map((i) => [i.kind, i.name, num(i.quantity), money(i.amount)]) },
        { title: 'Transactions', columns: ['Time', 'Transaction', 'Customer', 'Payment', 'Status', 'Total', 'Paid'],
          numeric: [false, false, false, false, false, true, true],
          rows: transactions.length ? transactions.map((t) => [
            dateTime(t.created_at), t.transaction_no, t.member_name || '-', t.payment_method,
            t.status === 'voided' ? 'Voided' : t.payment_status, money(t.total), money(t.amount_paid),
          ]) : [['No transactions on this date.']] },
      ],
    }, action);
  }
  container.querySelectorAll('[data-file]').forEach((b) => b.addEventListener('click', async () => {
    const action = b.dataset.file;
    if (action === 'csv') { downloadUrl(`/api/export/daily-csv${qs({ date })}`); return; }
    b.disabled = true;
    try { await exportDaily(action, date); } catch (e) { toast(e.message, 'bad'); }
    finally { b.disabled = false; }
  }));
  await load();
}
