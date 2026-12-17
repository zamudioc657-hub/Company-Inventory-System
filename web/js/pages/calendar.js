// Sales calendar: every day of a month with its sales. Click a day, one of the figures, this month (to date)
// or the previous month to see the sales behind the number. Every popup can be exported to PDF or printed.
import { get } from '../api.js';
import { html, raw, mount, $, $$, money, num, dateTime, dateOnly } from '../util.js';
import { icon } from '../icons.js';
import { toast, openModal, showDocument } from '../ui.js';

const MONTHS = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];
const WEEKDAYS = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'];

const monthName = (ym) => `${MONTHS[Number(ym.slice(5, 7)) - 1]} ${ym.slice(0, 4)}`;
const shiftMonth = (ym, by) => {
  const n = Number(ym.slice(0, 4)) * 12 + Number(ym.slice(5, 7)) - 1 + by;
  return `${Math.floor(n / 12)}-${String((n % 12) + 1).padStart(2, '0')}`;
};

export async function render(container) {
  let month = '';  // "YYYY-MM"; empty until the first answer says which month is running
  let data = null;
  const fail = (e) => toast(e.message, 'bad');

  mount(container, html`
    <div class="page-head"><h1>${raw(icon('calendar'))} Sales Calendar</h1><span class="sub">Completed sales only, the same figures as the dashboard</span></div>
    <div class="cal-bar">
      <button class="btn" type="button" data-nav="-1" title="Previous month">&lsaquo;</button>
      <button class="btn cal-title" type="button" id="cal-title" title="View this month's sales"></button>
      <button class="btn" type="button" data-nav="1" title="Next month">&rsaquo;</button>
      <button class="btn" type="button" id="cal-today">Today</button>
      <span class="grow"></span>
      <button class="btn btn-primary" type="button" id="cal-mtd">This month (to date)</button>
      <button class="btn" type="button" id="cal-prev">Previous month</button>
      <button class="btn" type="button" id="cal-pdf">${raw(icon('download'))} Export PDF</button>
      <button class="btn" type="button" id="cal-print">${raw(icon('print'))} Print</button>
    </div>
    <div class="stats" id="cal-stats"></div>
    <div class="card"><div class="card-body" id="cal-grid"></div></div>`);

  async function load(target) {
    data = await get('/api/calendar', target ? { month: target } : {});
    month = data.month.month;
    draw();
  }

  function draw() {
    $('#cal-title', container).textContent = monthName(month);
    const m = data.month;
    const box = (key, iconName, value, label) => html`<div class="stat" data-stat="${key}" role="button" tabindex="0" title="View details"><div class="ico">${raw(icon(iconName))}</div><div><div class="val">${value}</div><div class="lbl">${label}</div></div></div>`;
    mount($('#cal-stats', container), html`
      ${box('total', 'money', money(m.total), `Total sales in ${monthName(month)}`)}
      ${box('count', 'receipt', num(m.count), 'Transactions')}
      ${box('average', 'chart', money(m.average), 'Average per transaction')}`);

    const byDate = new Map(data.days.map((d) => [d.date, d]));
    const best = Math.max(...data.days.map((d) => d.total), 1);
    const first = new Date(Number(month.slice(0, 4)), Number(month.slice(5, 7)) - 1, 1);
    const lead = (first.getDay() + 6) % 7;  // Monday first
    const length = new Date(first.getFullYear(), first.getMonth() + 1, 0).getDate();
    const cells = [...Array(lead).fill(null), ...Array.from({ length }, (_, i) => `${month}-${String(i + 1).padStart(2, '0')}`)];
    mount($('#cal-grid', container), html`<div class="cal">
      ${WEEKDAYS.map((w) => html`<div class="cal-head">${w}</div>`)}
      ${cells.map((date) => {
        if (!date) return html`<div class="cal-cell empty"></div>`;
        const d = byDate.get(date);
        // the bar under the figures is as long as the day's share of the best day
        return html`<button type="button" class="cal-cell ${date === data.today ? 'today' : ''} ${date > data.today ? 'future' : ''} ${d ? 'has-sales' : ''}" data-day="${date}" style="--lv:${d ? Math.max(8, Math.round((d.total / best) * 100)) : 0}%">
          <span class="cal-num">${Number(date.slice(8))}</span>
          ${d ? html`<span class="cal-total">${money(d.total)}</span><span class="cal-count">${num(d.count)} sale${d.count === 1 ? '' : 's'}</span>` : ''}
        </button>`;
      })}
    </div>`);
  }

  // ---------------------------------------------------------------- popups
  // a period that has not started yet cannot have sales; a past one with none really had no sales
  const noSales = (from) => html`<div class="empty">${from > data.today ? 'No sales in this period yet.' : 'No recorded sales in this period.'}</div>`;
  const salesTable = (list, from) => (list.length ? html`<table class="list">
    <thead><tr><th>Time</th><th>Transaction</th><th>Customer</th><th>Staff</th><th>Payment</th><th class="num">Total</th><th class="no-print"></th></tr></thead>
    <tbody>${list.map((s) => html`<tr><td class="nowrap">${dateTime(s.created_at)}</td><td class="mono">${s.transaction_no}</td><td>${s.member_name || '-'}</td>
      <td>${s.staff}</td><td>${s.payment_method}</td><td class="num">${money(s.total)}</td><td class="no-print"><a class="btn btn-sm" href="#/history?open=${s.id}">Details</a></td></tr>`)}</tbody>
  </table>` : noSales(from));

  // day by day: sales, transactions and the average of each day
  const dayTable = (days, from) => (days.length ? html`<table class="list">
    <thead><tr><th>Date</th><th class="num">Transactions</th><th class="num">Total sales</th><th class="num">Average</th></tr></thead>
    <tbody>${days.map((d) => html`<tr><td>${dateOnly(d.date)}</td><td class="num">${num(d.count)}</td><td class="num">${money(d.total)}</td><td class="num">${money(d.count ? d.total / d.count : 0)}</td></tr>`)}</tbody>
  </table>` : noSales(from));

  // sections: 'days' (day-by-day table) and/or 'sales' (every transaction)
  async function showPeriod(title, from, to, totals, sections = ['sales'], days = []) {
    try {
      const list = (await get('/api/sales', { from, to, status: 'completed' })).sales;
      const summary = html`<dl class="kv">
          <dt>Period</dt><dd>${dateOnly(from)}${from === to ? '' : ` - ${dateOnly(to)}`}</dd>
          <dt>Total sales</dt><dd><strong>${money(totals.total)}</strong></dd>
          <dt>Transactions</dt><dd>${num(totals.count)}${list.length >= 1000 ? ' (the list shows the latest 1,000)' : ''}</dd>
          <dt>Average</dt><dd>${money(totals.average)}</dd></dl>`;
      const body = html`${summary}
        ${sections.includes('days') ? html`<h3 class="section-title">Day by day</h3><div class="popup-list">${dayTable(days, from)}</div>` : ''}
        ${sections.includes('sales') ? html`<h3 class="section-title">Transactions</h3><div class="popup-list">${salesTable(list, from)}</div>` : ''}`;
      const report = {
        title: `Sales Calendar - ${title}`,
        pdfPermissions: ['calendar.view'],
        details: `${dateOnly(from)}${from === to ? '' : ` to ${dateOnly(to)}`} · Completed sales only`,
        sections: [
          { title: 'Summary', rows: [
            ['Total sales', money(totals.total)], ['Transactions', num(totals.count)],
            ['Average', money(totals.average)],
            ...(list.length >= 1000 ? [['Record limit', 'The list shows the latest 1,000 transactions.']] : []),
          ] },
          ...(sections.includes('days') ? [{
            title: 'Day by day', columns: ['Date', 'Transactions', 'Total sales', 'Average'],
            numeric: [false, true, true, true],
            rows: days.map((day) => [dateOnly(day.date), num(day.count), money(day.total), money(day.count ? day.total / day.count : 0)]),
          }] : []),
          { title: 'Transactions', columns: ['Time', 'Transaction', 'Customer', 'Staff', 'Payment', 'Total'],
            numeric: [false, false, false, false, false, true],
            rows: list.length ? list.map((sale) => [dateTime(sale.created_at), sale.transaction_no, sale.member_name || '-',
              sale.staff, sale.payment_method, money(sale.total)]) : [[from > data.today ? 'No sales in this period yet.' : 'No recorded sales in this period.']] },
        ],
      };
      const modal = openModal({
        title,
        size: 'xwide',
        body: html`<div id="period-body">${body}</div>`,
        buttons: [
          { label: 'Close', onClick: (close) => close() },
          { label: 'Export PDF', onClick: () => showDocument(report, 'pdf') },
          { label: 'Print', kind: 'btn-primary', onClick: () => showDocument(report, 'print') },
        ],
      });
      modal.el.addEventListener('click', (e) => { if (e.target.closest('a[href]')) modal.close(); });
    } catch (e) { fail(e); }
  }

  async function showDay(date) {
    const sales = (await get('/api/sales', { from: date, to: date, status: 'completed' })).sales;
    const cents = sales.reduce((a, s) => a + Math.round(s.total * 100), 0);
    const average = sales.length ? cents / sales.length / 100 : 0;
    await showPeriod(dateOnly(date), date, date, { total: cents / 100, count: sales.length, average });
  }

  // the three figures at the top, each opening the records behind it
  function showStat(key) {
    const m = data.month;
    if (key === 'total') showPeriod(`Total sales - ${monthName(month)}`, m.from, m.to, m, ['days', 'sales'], data.days);
    else if (key === 'count') showPeriod(`Transactions - ${monthName(month)}`, m.from, m.to, m, ['sales']);
    else showPeriod(`Average per transaction - ${monthName(month)}`, m.from, m.to, m, ['days'], data.days);
  }

  $$('[data-nav]', container).forEach((b) => b.addEventListener('click', () => load(shiftMonth(month, Number(b.dataset.nav))).catch(fail)));
  $('#cal-today', container).addEventListener('click', () => load('').catch(fail));
  $('#cal-grid', container).addEventListener('click', (e) => {
    const day = e.target.closest('[data-day]');
    if (day) showDay(day.dataset.day).catch(fail);
  });
  $('#cal-stats', container).addEventListener('click', (e) => {
    const stat = e.target.closest('[data-stat]');
    if (stat) showStat(stat.dataset.stat);
  });
  $('#cal-stats', container).addEventListener('keydown', (e) => {
    const stat = e.target.closest('[data-stat]');
    if (stat && e.key === 'Enter') showStat(stat.dataset.stat);
  });
  // the calendar itself, not the records behind it
  function monthDocument(action) {
    if (!data) return;
    const totals = data.month;
    const first = new Date(Number(month.slice(0, 4)), Number(month.slice(5, 7)) - 1, 1);
    const lead = (first.getDay() + 6) % 7;
    const length = new Date(first.getFullYear(), first.getMonth() + 1, 0).getDate();
    const byDate = new Map(data.days.map((d) => [d.date, d]));
    const weeks = [];
    for (let start = 1 - lead; start <= length; start += 7) {
      weeks.push(WEEKDAYS.map((_, i) => {
        const day = start + i;
        if (day < 1 || day > length) return '';
        const record = byDate.get(`${month}-${String(day).padStart(2, '0')}`);
        return record ? `${day}\n${money(record.total)}\n${num(record.count)} sale${record.count === 1 ? '' : 's'}` : String(day);
      }));
    }
    return showDocument({
      title: `Sales Calendar - ${monthName(month)}`,
      pdfPermissions: ['calendar.view'],
      details: 'Completed sales only',
      sections: [
        { title: 'Summary', rows: [['Total sales', money(totals.total)], ['Transactions', num(totals.count)],
          ['Average per transaction', money(totals.average)]] },
        { columns: WEEKDAYS, rows: weeks },
      ],
    }, action);
  }
  $('#cal-pdf', container).addEventListener('click', () => monthDocument('pdf'));
  $('#cal-print', container).addEventListener('click', () => monthDocument('print'));
  // the month name: month to date when it is the running month, otherwise the whole month
  $('#cal-title', container).addEventListener('click', () => {
    const t = data.month.month === data.today.slice(0, 7) && data.to_date ? data.to_date : data.month;
    showPeriod(t === data.to_date ? `${monthName(month)} (to date)` : monthName(month), t.from, t.to, t);
  });
  $('#cal-mtd', container).addEventListener('click', async () => {
    try {
      const current = await get('/api/calendar', {});
      const t = current.to_date;
      await showPeriod(`${monthName(current.month.month)} (to date)`, t.from, t.to, t);
    } catch (e) { fail(e); }
  });
  $('#cal-prev', container).addEventListener('click', async () => {
    try {
      const current = await get('/api/calendar', {});
      const p = current.previous;
      await showPeriod(`${monthName(p.month)} (whole month)`, p.from, p.to, p);
    } catch (e) { fail(e); }
  });

  await load('');
}
