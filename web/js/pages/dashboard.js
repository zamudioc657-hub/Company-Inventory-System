import { get } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, $$, money, num, dateOnly, periodPreset, isoToday, dateTime, stockBadge } from '../util.js';
import { icon } from '../icons.js';
import { toast, openModal, printMarkup, paginate, leaveTo } from '../ui.js';
import { documentHeader } from '../documents.js';
import { chartPopup } from '../chartpopup.js';
import { showProductDetails } from './inventory.js';
import { statusBadge } from './history.js';
import { hbars, lineChart, heatGrid, splitBar, tipBars, pie, shareColumns } from '../charts.js';

const PRESETS = [
  ['7d', 'Last 7 days'], ['30d', 'Last 30 days'], ['month', 'This month'],
  ['90d', 'Last 90 days'], ['year', 'This year'], ['today', 'Today'], ['custom', 'Custom range'],
];

const shortDay = (iso) => `${+iso.slice(5, 7)}/${+iso.slice(8, 10)}`;
const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
const monthLabel = (ym) => `${MONTHS[+ym.slice(5, 7) - 1]} ${ym.slice(2, 4)}`;

function stat(key, iconName, value, label, tone = '') {
  return html`<div class="stat ${tone}" data-box="${key}" role="button" tabindex="0" title="View details"><div class="ico">${raw(icon(iconName))}</div><div><div class="val">${value}</div><div class="lbl">${label}</div></div></div>`;
}

export async function render(container) {
  let [from, to] = periodPreset('30d');
  let preset = '30d';

  mount(container, html`
    <div class="page-head">
      <h1>${raw(icon('dashboard'))} Dashboard</h1>
      <span class="sub">Welcome, ${app.user.full_name}</span>
    </div>
    <div class="filters" id="dash-filters" style="${app.can('reports.view') ? '' : 'display:none'}">
      <label for="preset"><strong>Period:</strong></label>
      <select id="preset">${PRESETS.map(([v, l]) => html`<option value="${v}" ${v === preset ? 'selected' : ''}>${l}</option>`)}</select>
      <span id="custom" class="hidden"><input type="date" id="from"> to <input type="date" id="to"> <button class="btn btn-primary btn-sm" id="apply" type="button">Apply</button></span>
      <span class="muted" id="range-text"></span>
    </div>
    <div id="dash-body"><div class="empty">Loading...</div></div>`);

  const body = $('#dash-body', container);
  const presetSel = $('#preset', container);
  const custom = $('#custom', container);

  async function load() {
    $('#range-text', container).textContent = `${dateOnly(from)} - ${dateOnly(to)}`;
    $('#from', container).value = from;
    $('#to', container).value = to;
    let d;
    try {
      d = await get('/api/dashboard', { from, to });
    } catch (e) {
      mount(body, html`<div class="notice bad">${e.message}</div>`);
      return;
    }
    draw(d, await productIndex());
  }

  // pictures and stock for the product table; staff without inventory access just get plain rows
  async function productIndex() {
    if (!app.can('inventory.view')) return new Map();
    try { return new Map((await get('/api/products', { status: 'active' })).products.map((p) => [p.name.toLowerCase(), p])); } catch (e) { return new Map(); }
  }

  const shortDate = (iso) => `${MONTHS[+iso.slice(5, 7) - 1]} ${+iso.slice(8, 10)}`;
  const dayTip = (x) => `${shortDate(x.label)}|${money(x.total)}|${x.count} sale${x.count === 1 ? '' : 's'}`;

  let currentProducts = new Map();
  let view = null;           // what the popups redraw: the data, the sales series and their labels
  let rangeKey = 'daily';    // Daily, Weekly or Monthly on the Total sales card
  function draw(d, products) {
    currentProducts = products;
    rangeKey = 'daily';
    const inv = d.inventory;
    const s = d.sales;
    const c = d.charts;
    const healthy = Math.max(inv.total_products - inv.low_stock - inv.out_of_stock, 0);
    const series = s ? {
      daily: c.daily.map((x) => ({ label: x.label, value: x.total, tip: dayTip(x), open: `day:${x.label}` })),
      weekly: c.weekly.map((x) => ({ label: x.label, value: x.total, tip: `Week of ${shortDate(x.label)}|${money(x.total)}|${x.count} sales`, open: `week:${x.label}` })),
      monthly: c.monthly.map((x) => ({ label: x.label, value: x.total, tip: `${monthLabel(x.label)}|${money(x.total)}|${x.count} sales`, open: `month:${x.label}` })),
    } : null;
    const labels = { daily: shortDay, weekly: (l) => `Wk ${shortDay(l)}`, monthly: monthLabel };
    const sold = s ? c.top_products.slice(0, 8) : [];
    view = { d, series, labels };

    mount(body, html`
      <div class="section-title">Overview</div>
      <div class="stats overview">
        ${stat('products', 'box', num(inv.total_products), 'Total Products')}
        ${stat('instock', 'layers', num(inv.items_in_stock), 'Total Inventory Items (in stock)')}
        ${stat('units', 'list', num(inv.total_units), 'Total Stock Quantity')}
        ${stat('low', 'alert', num(inv.low_stock), 'Low Stock Products', inv.low_stock ? 'warn' : '')}
        ${stat('out', 'alert', num(inv.out_of_stock), 'Out of Stock Products', inv.out_of_stock ? 'bad' : '')}
        ${s ? html`
          ${stat('period', 'money', money(s.total), 'Total Sales (selected period)', 'ok')}
          ${stat('today', 'money', money(s.today), `Today's Sales (${s.today_transactions} sales)`, 'ok')}
          ${stat('month', 'money', money(s.month), `Monthly Sales (${s.month_transactions} sales)`, 'ok')}
          ${stat('count', 'receipt', num(s.transactions), `Number of Transactions (avg ${money(s.average)})`)}` : ''}
      </div>
      <div class="hero">
        ${s ? html`<div class="hero-card dark" data-box="trend" title="View the chart and sales behind this"><div class="hero-top"><span>Total sales</span><span class="hero-sub">${num(s.transactions)} transactions</span></div>
          <div class="hero-val">${money(s.total)}</div><div class="hero-sub">${money(s.average)} per transaction</div><div id="h-line" class="hero-chart"></div></div>` : ''}
        <div class="hero-card gold" data-box="health" title="View the chart and stock behind this"><div class="hero-top"><span>Stock health</span><span class="hero-sub">${num(inv.total_products)} products</span></div>
          <div class="hero-val">${num(inv.total_units)}</div><div class="hero-sub">units on the shelves</div>
          <div id="h-split" class="hero-chart"></div></div>
        ${s ? html`<div class="hero-card grey" data-box="activity" title="View the chart and sales behind this"><div class="hero-top"><span>Sales activity</span><span class="hero-sub">last 12 weeks</span></div>
          <div class="hero-val">${money(s.month)}</div><div class="hero-sub">this month, ${s.month_transactions} sales</div><div id="h-heat" class="hero-chart"></div></div>` : ''}
      </div>
      <div class="main-grid">
        ${s ? html`<div class="card"><div class="card-head">Total sales
            <span class="grow"></span><div class="seg" id="range-seg">${['daily', 'weekly', 'monthly'].map((k, i) => html`<button type="button" class="${i === 0 ? 'active' : ''}" data-range="${k}">${k[0].toUpperCase() + k.slice(1)}</button>`)}</div></div>
          <div class="card-body" id="c-sales"></div></div>` : ''}
        <div class="side-stack">
          <div class="card" data-box="cats" title="View the chart and products behind this"><div class="card-head">Top categories <span class="muted">(units in stock)</span></div><div class="card-body" id="c-cat"></div></div>
          ${s ? html`<div class="card"><div class="card-head">Top products <span class="muted">(units sold)</span></div><div class="card-body" id="c-share"></div></div>` : ''}
        </div>
      </div>
      ${s ? html`<div class="card flush"><div class="card-head">Product sales <span class="muted">(best sellers in the period)</span></div>
        <div class="card-body table-wrap">${sold.length ? html`<table class="list"><thead><tr><th>Item</th><th class="num">Stock</th><th class="num">Price</th><th class="num">Units sold</th><th class="num">Revenue</th></tr></thead>
          <tbody>${sold.map((t) => {
            const p = products.get(t.name.toLowerCase());
            return html`<tr ${p ? html`data-product="${p.id}" class="prod-row ${p.quantity <= 0 ? 'oos-row' : ''}"` : ''}><td><span class="prod-cell">${p && p.image ? html`<img class="thumb" src="${p.image}" alt="">` : html`<span class="thumb ph">${raw(icon('box'))}</span>`}${t.name}</span></td>
              <td class="num ${p && p.quantity <= 0 ? 'oos-text' : ''}">${p ? (p.quantity <= 0 ? 'Out of stock' : num(p.quantity)) : '-'}</td><td class="num">${p ? money(p.selling_price) : '-'}</td><td class="num">${num(t.quantity)}</td><td class="num">${money(t.revenue)}</td></tr>`;
          })}</tbody></table>` : html`<div class="empty">No sales in this period.</div>`}</div></div>` : ''}
      <div class="card"><div class="card-head">Low Stock Products <span class="muted">(bar = on hand, line = minimum)</span></div><div class="card-body" id="c-low"></div></div>
      <div class="export-row"><button class="btn btn-primary" type="button" id="dash-export">${raw(icon('download'))} Export statistics</button></div>`);

    if (s) {
      mount($('#h-line', body), lineChart(series.daily.map((x) => ({ value: x.value, tip: x.tip, open: x.open }))));
      mount($('#h-heat', body), heatGrid(c.daily.slice(-84).map((x) => ({ date: x.label, value: x.total, tip: dayTip(x), open: `day:${x.label}` }))));
      const drawSales = (key) => mount($('#c-sales', body), tipBars(series[key], labels[key]));
      drawSales('daily');
      $('#range-seg', body).addEventListener('click', (e) => {
        const b = e.target.closest('[data-range]');
        if (!b) return;
        $$('#range-seg button', body).forEach((x) => x.classList.toggle('active', x === b));
        rangeKey = b.dataset.range;
        drawSales(rangeKey);
      });
      mount($('#c-share', body), shareColumns(sold.slice(0, 6).map((t) => ({ name: t.name.length > 12 ? `${t.name.slice(0, 11)}\u2026` : t.name, value: t.quantity, tip: `${t.name}|${num(t.quantity)} sold|${money(t.revenue)}`, open: `prod:${t.name}` }))));
    }
    mount($('#h-split', body), splitBar([
      { label: 'In stock', value: healthy, tone: 'a', open: 'tab:in' }, { label: 'Low', value: inv.low_stock, tone: 'b', open: 'tab:low' }, { label: 'Out', value: inv.out_of_stock, tone: 'c', open: 'tab:out' },
    ].filter((p) => p.value > 0)));
    mount($('#c-cat', body), pie(c.categories.map((x) => ({ label: x.label, value: x.units, open: `cat:${x.label}` })), 'units'));
    mount($('#c-low', body), hbars(
      c.low_stock.map((l) => ({
        name: l.name,
        open: `item:${l.id}`,
        value: l.quantity,
        mark: l.min_stock,
        tone: l.quantity <= 0 ? 'bad' : 'warn',
        text: l.quantity <= 0 ? html`<span class="oos-text">Out of stock</span>` : `${l.quantity} / min ${l.min_stock}`,
      })),
    ));
    if (!c.low_stock.length) mount($('#c-low', body), html`<div class="empty">Every product is above its minimum level.</div>`);
    $('#dash-export', body).addEventListener('click', () => {
      const page = document.createElement('div');
      page.className = 'administrative-print';
      mount(page, documentHeader('Statistics', `${dateOnly(from)} - ${dateOnly(to)}`));
      const copy = body.cloneNode(true);
      copy.querySelectorAll('.export-row, #range-seg').forEach((e) => e.remove());
      page.append(copy);
      printMarkup(page, 'Print preview. Check the statistics, then press Print to send them to the printer.');
    });
  }
  // each box opens the records behind its number, in a popup in the middle of the screen
  const BOXES = {
    products: { title: 'Total Products', products: {} },
    instock: { title: 'Items in stock', products: {}, keep: (p) => p.quantity > 0 },
    units: { title: 'Total Stock Quantity', products: { sort: 'quantity', dir: 'desc' } },
    low: { title: 'Low Stock Products', products: { stock: 'low_stock' } },
    out: { title: 'Out of Stock Products', products: { stock: 'out_of_stock' } },
    period: { title: 'Sales in the selected period', sales: () => ({ from, to }) },
    today: { title: "Today's Sales", sales: () => ({ from: isoToday(), to: isoToday() }) },
    month: { title: 'Sales this month', sales: () => ({ from: `${isoToday().slice(0, 7)}-01`, to: isoToday() }) },
    count: { title: 'Transactions in the selected period', sales: () => ({ from, to }) },
  };

  // every row of these lists opens its details in the drawer on the right (see wireRows)
  const productRows = (list) => html`<table class="list"><thead><tr><th>Product</th><th>Code</th><th>Category</th><th class="num">In stock</th><th class="num">Minimum</th><th class="num">Price</th></tr></thead>
    <tbody>${list.map((p) => html`<tr data-product="${p.id}" class="prod-row ${p.quantity <= 0 ? 'oos-row' : ''}"><td>${p.name}</td><td class="mono">${p.sku}</td><td>${p.category}</td><td class="num ${p.quantity <= 0 ? 'oos-text' : ''}">${p.quantity <= 0 ? 'Out of stock' : `${num(p.quantity)} ${p.unit}`}</td><td class="num">${num(p.min_stock)}</td><td class="num">${money(p.selling_price)}</td></tr>`)}</tbody></table>`;
  const saleRows = (list) => html`<table class="list"><thead><tr><th>Date and time</th><th>Transaction</th><th>Customer</th><th>Staff</th><th>Payment</th><th class="num">Total</th></tr></thead>
    <tbody>${list.map((x) => html`<tr data-sale="${x.id}" class="prod-row"><td class="nowrap">${dateTime(x.created_at)}</td><td class="mono">${x.transaction_no}</td><td>${x.member_name || '-'}</td><td>${x.staff}</td><td>${x.payment_method}</td><td class="num">${money(x.total)}</td></tr>`)}</tbody></table>`;

  async function saleDrawer(id) {
    let sale;
    try { sale = (await get(`/api/sales/${id}`)).sale; } catch (e) { toast(e.message, 'bad'); return; }
    openModal({
      title: `Transaction ${sale.transaction_no}`,
      size: 'drawer',
      body: html`<dl class="kv">
          <dt>Date and time</dt><dd>${dateTime(sale.created_at)}</dd>
          <dt>Customer</dt><dd>${sale.member_name ? `${sale.member_name} (${sale.member_no})` : '-'}</dd>
          <dt>Staff</dt><dd>${sale.staff}</dd>
          <dt>Payment method</dt><dd>${sale.payment_method}</dd>
          <dt>Status</dt><dd>${statusBadge(sale.status)}</dd>
          <dt>Total</dt><dd><strong>${money(sale.total)}</strong></dd>
        </dl>
        <table class="list" style="margin-top:14px"><thead><tr><th>Item</th><th class="num">Qty</th><th class="num">Subtotal</th></tr></thead>
          <tbody>${[...sale.items, ...(sale.extras || [])].map((i) => html`<tr><td>${i.name}</td><td class="num">${i.quantity}</td><td class="num">${money(i.subtotal)}</td></tr>`)}</tbody></table>`,
      buttons: app.canAny('sales.view_all', 'sales.view_own')
        ? [{ label: 'View full details', kind: 'btn-primary', onClick: () => leaveTo(`#/history?open=${sale.id}`) }] : [],
    });
  }

  // a row pressed in a popup opens its drawer on the right, with a way to the full record
  function wireRows(popup) {
    popup.el.addEventListener('click', (e) => {
      const product = e.target.closest('[data-product]');
      if (product) { showProductDetails(Number(product.dataset.product), { link: true }); return; }
      const sale = e.target.closest('[data-sale]');
      if (sale) saleDrawer(Number(sale.dataset.sale));
    });
    return popup;
  }

  // a chart part says what it stands for in data-open: "day:2026-12-05", "week:...", "month:2026-12",
  // "cat:Name", "prod:Name", "item:id" or "box:key"
  const dayAfter = (iso, n) => { const d = new Date(`${iso}T00:00:00`); d.setDate(d.getDate() + n); return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`; };
  // ---- chart popups: the chart on top, the list below with sub-tabs (see chartpopup.js) ----
  const PAGE_SIZE = 12;
  const STOCK_OF = { 'tab:in': 'in_stock', 'tab:low': 'low_stock', 'tab:out': 'out_of_stock' };
  const SEVERITY = { out_of_stock: 0, low_stock: 1, in_stock: 2 };
  const bySeverity = (a, b) => SEVERITY[a.stock_status] - SEVERITY[b.stock_status] || a.name.localeCompare(b.name);

  // the products list shared by the stock and category popups
  const stockList = (rows, box) => paginate(box, rows, (page) => (page.length ? html`<table class="list"><thead><tr><th>Product</th><th>Code</th><th>Category</th><th class="num">In stock</th><th class="num">Min.</th><th class="num">Price</th><th>Status</th></tr></thead>
    <tbody>${page.map((p) => html`<tr data-product="${p.id}" class="prod-row ${p.quantity <= 0 ? 'oos-row' : ''}"><td>${p.name}</td><td class="mono">${p.sku}</td><td>${p.category}</td>
      <td class="num ${p.quantity <= 0 ? 'oos-text' : ''}">${p.quantity <= 0 ? 'Out of stock' : `${num(p.quantity)} ${p.unit}`}</td><td class="num">${num(p.min_stock)}</td><td class="num">${money(p.selling_price)}</td><td>${stockBadge(p.stock_status)}</td></tr>`)}</tbody></table>`
    : html`<div class="empty">Nothing here.</div>`), PAGE_SIZE);

  function categoryPopup(active = 'all') {
    const all = [...currentProducts.values()].sort(bySeverity);
    if (!all.length) { toast('Category details need access to Inventory.', 'bad'); return; }
    const cats = view.d.charts.categories;
    const rowsOf = (key) => (key === 'all' ? all : all.filter((p) => `cat:${p.category}` === key));
    wireRows(chartPopup({
      title: 'Top categories',
      tone: 'plain',
      head: html`<div class="hero-top"><span>Top categories</span><span class="hero-sub">units in stock</span></div>`,
      drawChart: () => pie(cats.map((x) => ({ label: x.label, value: x.units, open: `cat:${x.label}` })), 'units'),
      tabs: [{ key: 'all', label: `All (${num(all.length)})` }, ...cats.map((x) => ({ key: `cat:${x.label}`, label: `${x.label} (${num(rowsOf(`cat:${x.label}`).length)})` }))],
      active,
      listFor: (key, box) => stockList(rowsOf(key), box),
    }));
  }

  function stockPopup(active = 'all') {
    const all = [...currentProducts.values()].sort(bySeverity);
    if (!all.length) { toast('Stock details need access to Inventory.', 'bad'); return; }
    const rowsOf = (key) => (key === 'all' ? all : all.filter((p) => p.stock_status === STOCK_OF[key]));
    const label = (text, key) => `${text} (${num(rowsOf(key).length)})`;
    wireRows(chartPopup({
      title: 'Stock health',
      tone: 'gold',
      head: html`<div class="hero-top"><span>Stock health</span><span class="hero-sub">${num(all.length)} products</span></div>`,
      drawChart: () => splitBar([
        { label: 'In stock', value: rowsOf('tab:in').length, tone: 'a', open: 'tab:in' },
        { label: 'Low', value: rowsOf('tab:low').length, tone: 'b', open: 'tab:low' },
        { label: 'Out', value: rowsOf('tab:out').length, tone: 'c', open: 'tab:out' },
      ].filter((p) => p.value > 0)),
      tabs: [{ key: 'all', label: label('All', 'all') }, { key: 'tab:in', label: label('In stock', 'tab:in') },
        { key: 'tab:low', label: label('Low stock', 'tab:low') }, { key: 'tab:out', label: label('Out of stock', 'tab:out') }],
      active,
      listFor: (key, box) => stockList(rowsOf(key), box),
    }));
  }

  // the dates a pressed part of a sales chart stands for
  function partRange(spec) {
    const at = spec.indexOf(':');
    const kind = spec.slice(0, at), value = spec.slice(at + 1);
    if (kind === 'day') return { label: shortDate(value), from: value, to: value };
    if (kind === 'week') return { label: `Week of ${shortDate(value)}`, from: value, to: dayAfter(value, 6) };
    if (kind === 'month') return { label: monthLabel(value), from: `${value}-01`, to: `${value}-${new Date(+value.slice(0, 4), +value.slice(5, 7), 0).getDate()}` };
    return null;
  }

  // kind: "line" (Total sales card), "heat" (Sales activity card) or "bars" (the Daily/Weekly/Monthly chart)
  function salesPopup(kind, active = 'all') {
    if (!view || !view.series) return;
    const { d, series, labels } = view;
    const days = d.charts.daily.slice(-84);
    const base = kind === 'heat' ? { from: days[0].label, to: days[days.length - 1].label } : { from, to };
    const cache = new Map();
    const fetchRange = (r) => {
      const key = `${r.from}|${r.to}`;
      if (!cache.has(key)) cache.set(key, get('/api/sales', { from: r.from, to: r.to, status: 'completed' }).then((x) => x.sales));
      return cache.get(key);
    };
    const titles = { line: 'Total sales', heat: 'Sales activity', bars: 'Total sales' };
    wireRows(chartPopup({
      title: titles[kind],
      tone: { line: 'dark', heat: 'grey', bars: 'plain' }[kind],
      head: html`<div class="hero-top"><span>${titles[kind]}</span><span class="hero-sub">${kind === 'heat' ? 'last 12 weeks' : `${dateOnly(from)} - ${dateOnly(to)}`}</span></div>
        ${kind === 'line' ? html`<div class="hero-val">${money(d.sales.total)}</div>` : ''}`,
      drawChart: () => (kind === 'line' ? lineChart(series.daily.map((x) => ({ value: x.value, tip: x.tip, open: x.open })))
        : kind === 'heat' ? heatGrid(days.map((x) => ({ date: x.label, value: x.total, tip: dayTip(x), open: `day:${x.label}` })))
          : tipBars(series[rangeKey], labels[rangeKey])),
      tabs: [{ key: 'all', label: 'All' }],
      active,
      labelOf: (key) => (partRange(key) || {}).label,
      listFor: async (key, box) => {
        box.innerHTML = '<div class="empty">Loading...</div>';
        try {
          const rows = await fetchRange(key === 'all' ? base : partRange(key));
          if (!box.isConnected) return;  // another tab was picked meanwhile
          box.replaceChildren();
          paginate(box, rows, (page) => (page.length ? saleRows(page) : html`<div class="empty">No sales in this range.</div>`), PAGE_SIZE);
        } catch (e) { toast(e.message, 'bad'); }
      },
    }));
  }

  // what each box or card opens: the popups with a chart, or the plain list
  const BOX_POPUPS = {
    trend: () => salesPopup('line'), activity: () => salesPopup('heat'), health: () => stockPopup('all'),
    products: () => stockPopup('all'), units: () => stockPopup('all'), low: () => stockPopup('tab:low'), out: () => stockPopup('tab:out'),
    cats: () => categoryPopup('all'),
  };
  const openBoxKey = (key) => (BOX_POPUPS[key] ? BOX_POPUPS[key]() : openBox(key));

  function openPart(spec, part) {
    const at = spec.indexOf(':');
    const kind = spec.slice(0, at), value = spec.slice(at + 1);
    if (kind === 'tab') return stockPopup(spec);
    if (kind === 'day' || kind === 'week' || kind === 'month') {
      const chart = part && part.closest('#h-line') ? 'line' : part && part.closest('#h-heat') ? 'heat' : 'bars';
      return salesPopup(chart, spec);
    }
    if (kind === 'box') return openBox(value);
    if (kind === 'item') return showProductDetails(Number(value), { link: true });
    if (kind === 'prod') {
      const p = currentProducts.get(value.toLowerCase());
      if (p) return showProductDetails(p.id, { link: true });
      return toast('Product details are not available for your role.', 'bad');
    }
    if (kind === 'cat') return categoryPopup(spec);
  }

  async function openBox(which) {
    const box = typeof which === 'string' ? BOXES[which] : which;
    try {
      let list;
      if (box.products) list = (await get('/api/products', { status: 'active', ...box.products })).products.filter(box.keep || (() => true));
      else list = (await get('/api/sales', { ...box.sales(), status: 'completed' })).sales;
      const popup = wireRows(openModal({
        title: `${box.title} (${num(list.length)}${!box.products && list.length === 1000 ? ', latest 1000' : ''})`,
        size: 'xwide',
        body: list.length ? html`<div class="popup-list"></div>` : html`<div class="empty">Nothing to show.</div>`,
        buttons: [{ label: 'Close', onClick: (close) => close() }],
        onOpen: (el) => el.classList.add('middle'),
      }));
      const holder = $('.popup-list', popup.el);
      if (holder) {
        const page = document.createElement('div');  // paginate() listens on the box it is given
        holder.append(page);
        paginate(page, list, box.products ? productRows : saleRows, PAGE_SIZE);
      }
    } catch (e) { toast(e.message, 'bad'); }
  }
  body.addEventListener('click', (e) => {
    const row = e.target.closest('[data-product]');
    if (row) { showProductDetails(Number(row.dataset.product), { link: true }); return; }
    const part = e.target.closest('[data-open]');
    if (part && part.dataset.open) { openPart(part.dataset.open, part); return; }
    const b = e.target.closest('[data-box]');
    if (b) openBoxKey(b.dataset.box);
  });
  body.addEventListener('keydown', (e) => {
    const b = e.target.closest('[data-box]');
    if (b && e.key === 'Enter') openBoxKey(b.dataset.box);
  });

  presetSel.addEventListener('change', () => {
    preset = presetSel.value;
    custom.classList.toggle('hidden', preset !== 'custom');
    if (preset !== 'custom') { [from, to] = periodPreset(preset); load(); }
  });
  $('#apply', container).addEventListener('click', () => {
    const f = $('#from', container).value, t = $('#to', container).value;
    if (!f || !t || f > t) { toast('Please choose a valid date range.', 'bad'); return; }
    from = f; to = t; load();
  });

  await load();
}
