import { get, qs } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, money, num, dateOnly, dateTime, periodPreset, stockBadge } from '../util.js';
import { icon } from '../icons.js';
import { toast, printMarkup, downloadUrl, listPopup } from '../ui.js';
import { documentHeader } from '../documents.js';
import { moneyBars, hbars } from '../charts.js';

const PRESETS = [['30d', 'Last 30 days'], ['7d', 'Last 7 days'], ['month', 'This month'], ['90d', 'Last 90 days'], ['year', 'This year'], ['today', 'Today'], ['custom', 'Custom range']];
const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

function seriesLabel(group) {
  if (group === 'month') return (l) => `${MONTHS[+l.slice(5, 7) - 1]} ${l.slice(2, 4)}`;
  if (group === 'week') return (l) => `Wk ${+l.slice(5, 7)}/${+l.slice(8, 10)}`;
  return (l) => `${+l.slice(5, 7)}/${+l.slice(8, 10)}`;
}

const docHeader = (title, subtitle) =>
  documentHeader(title, `${subtitle} · Generated ${new Date().toLocaleString()} by ${app.user.full_name}`);

function salesDoc(d) {
  const label = seriesLabel(d.period.group);
  const t = d.totals;
  return html`
    <div class="report-doc">
      ${docHeader('Sales Report', `${dateOnly(d.period.from)} to ${dateOnly(d.period.to)} (grouped by ${d.period.group})`)}
            <table class="list" style="max-width:640px">
        <tbody>
          <tr><td>Total sales (completed transactions)</td><td class="num"><strong>${money(t.total)}</strong></td></tr>
          <tr><td>Number of transactions</td><td class="num">${num(t.transactions)}</td></tr>
          <tr><td>Units sold</td><td class="num">${num(t.items_sold)}</td></tr>
          <tr><td>Average transaction</td><td class="num">${money(t.average)}</td></tr>
        </tbody>
      </table>
      <h3 class="report-title" title="Click to open the list" style="margin:10px 0 4px">Sales by ${d.period.group}</h3>
      ${moneyBars(d.series.map((x) => ({ label: x.label, value: x.total, tip: `${money(x.total)} (${x.count} sales)` })), label)}
      <table class="list" style="margin-top:8px">
        <thead><tr><th>${d.period.group === 'month' ? 'Month' : d.period.group === 'week' ? 'Week starting' : 'Date'}</th><th class="num">Transactions</th><th class="num">Sales</th></tr></thead>
        <tbody>${d.series.filter((x) => x.count > 0).map((x) => html`<tr><td>${x.label}</td><td class="num">${num(x.count)}</td><td class="num">${money(x.total)}</td></tr>`)}</tbody>
        <tfoot><tr><td>Total</td><td class="num">${num(t.transactions)}</td><td class="num">${money(t.total)}</td></tr></tfoot>
      </table>
      <h3 class="report-title" title="Click to open the list" style="margin:14px 0 4px">Top-selling products</h3>
      <table class="list">
        <thead><tr><th>#</th><th>Product</th><th>Code</th><th class="num">Units sold</th><th class="num">Revenue</th></tr></thead>
        <tbody>${d.top_products.map((p, i) => html`<tr><td>${i + 1}</td><td>${p.name}</td><td class="mono">${p.sku}</td><td class="num">${num(p.quantity)}</td><td class="num">${money(p.revenue)}</td></tr>`)}</tbody>
      </table>
      <div class="report-columns">
        <div><h3 class="report-title" title="Click to open the list" style="margin:10px 0 4px">By payment method</h3>
          <table class="list"><thead><tr><th>Method</th><th class="num">Transactions</th><th class="num">Sales</th></tr></thead>
          <tbody>${d.by_payment.map((x) => html`<tr><td>${x.label}</td><td class="num">${num(x.count)}</td><td class="num">${money(x.total)}</td></tr>`)}</tbody></table></div>
        <div><h3 class="report-title" title="Click to open the list" style="margin:10px 0 4px">By staff</h3>
          <table class="list"><thead><tr><th>Staff</th><th class="num">Transactions</th><th class="num">Sales</th></tr></thead>
          <tbody>${d.by_staff.map((x) => html`<tr><td>${x.label}</td><td class="num">${num(x.count)}</td><td class="num">${money(x.total)}</td></tr>`)}</tbody></table></div>
      </div>
    </div>`;
}

// What is behind each summary figure of the inventory report: which products, and which columns explain the number.
const CODE = ['Code', (r) => r.sku], NAME = ['Product', (r) => r.name], CATEGORY = ['Category', (r) => r.category];
const QTY = ['Qty', (r) => `${num(r.quantity)} ${r.unit}`, true], MIN = ['Min.', (r) => num(r.min_stock), true];
const INVENTORY_DETAILS = {
  products: { title: 'Active products', columns: [CODE, NAME, CATEGORY, QTY, ['Status', (r) => stockBadge(r.stock_status)]] },
  units: { title: 'Total units in stock', keep: (r) => r.quantity > 0, columns: [CODE, NAME, CATEGORY, QTY] },
  low: { title: 'Low stock products', keep: (r) => r.stock_status === 'low_stock', columns: [CODE, NAME, CATEGORY, QTY, MIN] },
  out: { title: 'Out of stock products', keep: (r) => r.stock_status === 'out_of_stock', columns: [CODE, NAME, CATEGORY, QTY, MIN] },
  cost: { title: 'Stock value at cost', keep: (r) => r.quantity > 0, total: 'cost_value', columns: [CODE, NAME, QTY, ['Cost', (r) => money(r.purchase_price), true], ['Value at cost', (r) => money(r.cost_value), true]] },
  retail: { title: 'Stock value at retail price', keep: (r) => r.quantity > 0, total: 'retail_value', columns: [CODE, NAME, QTY, ['Price', (r) => money(r.selling_price), true], ['Value at retail', (r) => money(r.retail_value), true]] },
};

function openInventoryDetail(d, key) {
  const { title, keep, total, columns } = INVENTORY_DETAILS[key];
  const rows = keep ? d.rows.filter(keep) : d.rows;
  const cls = (right) => (right ? 'num' : '');
  const holder = document.createElement('div');
  mount(holder, html`<table class="list">
    <thead><tr>${columns.map(([label, , right]) => html`<th class="${cls(right)}">${label}</th>`)}</tr></thead>
    <tbody>${rows.length
      ? rows.map((r) => html`<tr>${columns.map(([, cell, right]) => html`<td class="${cls(right)}">${cell(r)}</td>`)}</tr>`)
      : html`<tr><td colspan="${columns.length}">No products.</td></tr>`}</tbody>
    ${total ? html`<tfoot><tr><td colspan="${columns.length - 1}">Total</td><td class="num">${money(d.totals[total])}</td></tr></tfoot>` : ''}
  </table>`);
  listPopup(title, holder.firstElementChild);
}

const summaryRow = (key, value) => html`<tr class="clickable" data-inv="${key}" title="Click to see the products"><td>${INVENTORY_DETAILS[key].title}</td><td class="num">${value}</td></tr>`;

function inventoryDoc(d) {
  const t = d.totals;
  return html`
    <div class="report-doc">
      ${docHeader('Inventory Report', `Stock position of all active products`)}
            <table class="list" style="max-width:640px">
        <tbody>
          ${summaryRow('products', num(t.products))}
          ${summaryRow('units', num(t.units))}
          ${summaryRow('low', num(t.low_stock))}
          ${summaryRow('out', num(t.out_of_stock))}
          ${summaryRow('cost', money(t.cost_value))}
          ${summaryRow('retail', html`<strong>${money(t.retail_value)}</strong>`)}
        </tbody>
      </table>
      <h3 class="report-title" title="Click to open the list" style="margin:14px 0 4px">By category</h3>
      <table class="list">
        <thead><tr><th>Category</th><th class="num">Products</th><th class="num">Units</th><th class="num">Value at cost</th><th class="num">Value at retail</th></tr></thead>
        <tbody>${d.categories.map((c) => html`<tr><td>${c.category}</td><td class="num">${num(c.products)}</td><td class="num">${num(c.units)}</td><td class="num">${money(c.cost_value)}</td><td class="num">${money(c.retail_value)}</td></tr>`)}</tbody>
      </table>
      <h3 class="report-title" title="Click to open the list" style="margin:14px 0 4px">All products</h3>
      <table class="list">
        <thead><tr><th>Code</th><th>Product</th><th>Category</th><th class="num">Qty</th><th class="num">Min.</th><th>Status</th><th class="num">Cost</th><th class="num">Price</th><th class="num">Value (retail)</th></tr></thead>
        <tbody>${d.rows.map((r) => html`<tr class="${r.stock_status === 'out_of_stock' ? 'oos-row' : ''}"><td class="mono">${r.sku}</td><td>${r.name}</td><td>${r.category}</td><td class="num">${num(r.quantity)} ${r.unit}</td><td class="num">${num(r.min_stock)}</td><td>${stockBadge(r.stock_status)}</td><td class="num">${money(r.purchase_price)}</td><td class="num">${money(r.selling_price)}</td><td class="num">${money(r.retail_value)}</td></tr>`)}</tbody>
        <tfoot><tr><td colspan="3">Total</td><td class="num">${num(t.units)}</td><td></td><td></td><td></td><td></td><td class="num">${money(t.retail_value)}</td></tr></tfoot>
      </table>
    </div>`;
}

export async function render(container) {
  let tab = 'sales';
  let [from, to] = periodPreset('30d');
  let group = 'day';
  let lastSales = null, lastInventory = null;

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('chart'))} Reports &amp; Analytics</h1>
      <div class="actions">
        <button class="btn" id="print" type="button">${raw(icon('print'))} Print report</button>
        ${app.can('reports.export') ? html`<span id="exports"></span>` : ''}
      </div>
    </div>
    <div class="tabs"><button type="button" data-tab="sales" class="active">Sales report</button><button type="button" data-tab="inventory">Inventory report</button></div>
    <div class="filters" id="sales-filters">
      <label><strong>Period:</strong></label>
      <select id="preset">${PRESETS.map(([v, l]) => html`<option value="${v}">${l}</option>`)}</select>
      <span id="custom" class="hidden"><input type="date" id="from"> to <input type="date" id="to"> <button class="btn btn-primary btn-sm" id="apply" type="button">Apply</button></span>
      <label>Group by <select id="group"><option value="day">Day</option><option value="week">Week</option><option value="month">Month</option></select></label>
    </div>
    <div class="card"><div class="card-body" id="doc"><div class="empty">Loading...</div></div></div>`);

  const doc = $('#doc', container);

  function drawExports() {
    const box = $('#exports', container);
    if (!box) return;
    mount(box, tab === 'sales'
      ? html`<button class="btn" data-exp="transactions" type="button">${raw(icon('download'))} Transactions CSV</button> <button class="btn" data-exp="sales-records" type="button">${raw(icon('download'))} Sales records CSV</button>`
      : html`<button class="btn" data-exp="inventory-report" type="button">${raw(icon('download'))} Inventory report CSV</button> <button class="btn" data-exp="inventory" type="button">${raw(icon('download'))} Product list CSV</button>`);
  }

  async function load() {
    try {
      if (tab === 'sales') {
        lastSales = await get('/api/reports/sales', { from, to, group });
        mount(doc, salesDoc(lastSales));
      } else {
        lastInventory = await get('/api/reports/inventory');
        mount(doc, inventoryDoc(lastInventory));
      }
    } catch (e) {
      mount(doc, html`<div class="notice bad">${e.message}</div>`);
    }
  }

  $$('.tabs button', container).forEach((b) => b.addEventListener('click', () => {
    tab = b.dataset.tab;
    $$('.tabs button', container).forEach((x) => x.classList.toggle('active', x === b));
    $('#sales-filters', container).classList.toggle('hidden', tab !== 'sales');
    drawExports();
    load();
  }));

  const preset = $('#preset', container), custom = $('#custom', container);
  preset.addEventListener('change', () => {
    custom.classList.toggle('hidden', preset.value !== 'custom');
    if (preset.value !== 'custom') { [from, to] = periodPreset(preset.value); load(); }
  });
  $('#apply', container).addEventListener('click', () => {
    const f = $('#from', container).value, t = $('#to', container).value;
    if (!f || !t || f > t) { toast('Please choose a valid date range.', 'bad'); return; }
    from = f; to = t; load();
  });
  $('#group', container).addEventListener('change', (e) => { group = e.target.value; load(); });

  $('#print', container).addEventListener('click', () => {
    if (tab === 'sales' && lastSales) printMarkup(html`<div class="administrative-print">${salesDoc(lastSales)}</div>`);
    else if (tab === 'inventory' && lastInventory) printMarkup(html`<div class="administrative-print">${inventoryDoc(lastInventory)}</div>`);
  });

  doc.addEventListener('click', (e) => {
    const row = e.target.closest('tr[data-inv]');
    if (row && lastInventory) openInventoryDetail(lastInventory, row.dataset.inv);
  });

  // a section title of the report opens its list in a window, with Export PDF and Print
  container.addEventListener('click', (e) => {
    const title = e.target.closest('#doc h3');
    if (!title) return;
    let table = null;
    for (let n = title.nextElementSibling; n && n.tagName !== 'H3' && !table; n = n.nextElementSibling) table = n.matches('table.list') ? n : n.querySelector('table.list');
    if (!table) table = title.parentElement.querySelector('table.list');  // titles inside a grid cell
    if (table) listPopup(title.textContent.trim(), table);
  });

  container.addEventListener('click', (e) => {
    const b = e.target.closest('[data-exp]');
    if (!b) return;
    const needsRange = b.dataset.exp === 'transactions' || b.dataset.exp === 'sales-records';
    downloadUrl(`/api/export/${b.dataset.exp}` + (needsRange ? qs({ from, to }) : ''));
  });

  drawExports();
  await load();
}
